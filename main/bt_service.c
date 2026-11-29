#include "bt_service.h"
#include "app_settings.h"
#include "battery_service.h"
#include "bt_proto.h"
#include "character_pack.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "net_service.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "pet_core.h"
#include "pet_storage.h"
#include "profile_store.h"
#include "rtc_clock.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "totp_store.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static const char *TAG = "bt_svc";

#define BT_RESP_MAX 240U

/* Service UUID: 72656c69-7175-6172-7900-000100000001 */
static const ble_uuid128_t UUID_SVC_RELIQ =
    BLE_UUID128_INIT(0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x79,
                     0x72, 0x61, 0x75, 0x71, 0x69, 0x6c, 0x65, 0x72);

/* Char INFO: 72656c69-7175-6172-7900-000100000002 (READ) */
static const ble_uuid128_t UUID_CHR_INFO =
    BLE_UUID128_INIT(0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x79,
                     0x72, 0x61, 0x75, 0x71, 0x69, 0x6c, 0x65, 0x72);

/* Char CHALLENGE: 72656c69-7175-6172-7900-000100000003 (READ) */
static const ble_uuid128_t UUID_CHR_CHALLENGE =
    BLE_UUID128_INIT(0x03, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x79,
                     0x72, 0x61, 0x75, 0x71, 0x69, 0x6c, 0x65, 0x72);

/* Char CMD: 72656c69-7175-6172-7900-000100000004 (WRITE / WRITE_NO_RSP) */
static const ble_uuid128_t UUID_CHR_CMD =
    BLE_UUID128_INIT(0x04, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x79,
                     0x72, 0x61, 0x75, 0x71, 0x69, 0x6c, 0x65, 0x72);

/* Char RESP: 72656c69-7175-6172-7900-000100000005 (READ / NOTIFY) */
static const ble_uuid128_t UUID_CHR_RESP =
    BLE_UUID128_INIT(0x05, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x79,
                     0x72, 0x61, 0x75, 0x71, 0x69, 0x6c, 0x65, 0x72);

static SemaphoreHandle_t s_lock = NULL;
static bool s_stack_inited = false;
static bool s_synced = false;
static bool s_want_enabled = false;
static uint8_t s_own_addr_type = 0U;

static uint8_t s_factory_mac[6];
static char s_dev_name[20] = "Reliq-0000";
static char s_sn[16] = "AR-000000000000";

static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_resp_val_handle = 0U;
static bt_conn_state_t s_state = BT_STATE_OFF;
static uint16_t s_cmd_count = 0U;

static uint8_t s_nonce[BT_PROTO_NONCE_LEN];
static bool s_nonce_valid = false;
static bool s_authed = false;

static uint8_t s_resp[BT_RESP_MAX];
static size_t s_resp_len = 0U;

static int bt_gap_event(struct ble_gap_event *event, void *arg);
static void start_advertising_internal(void);

static void lock_bt(void) {
    if (s_lock) (void)xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock_bt(void) {
    if (s_lock) (void)xSemaphoreGive(s_lock);
}

static void send_resp(uint16_t conn_handle, uint8_t opcode, uint8_t status,
                      const uint8_t *payload, size_t payload_len) {
    if (payload_len + 2U > BT_RESP_MAX) {
        payload_len = BT_RESP_MAX - 2U;
    }
    s_resp[0] = opcode;
    s_resp[1] = status;
    if (payload && payload_len > 0U) {
        memcpy(s_resp + 2U, payload, payload_len);
    }
    s_resp_len = 2U + payload_len;

    if (conn_handle != BLE_HS_CONN_HANDLE_NONE && s_resp_val_handle != 0U) {
        struct os_mbuf *om = ble_hs_mbuf_from_flat(s_resp, s_resp_len);
        if (om) {
            (void)ble_gatts_notify_custom(conn_handle, s_resp_val_handle, om);
        }
    }
}

static void build_profile_resp_buf(uint8_t *out, size_t max_out, size_t *out_len) {
    user_profile_t up;
    profile_store_copy(&up);
    bt_profile_cmd_t resp = {
        .flags = 0U,
        .mood_id = up.mood_id,
        .home3_style = up.home3_style,
        .show_contact = up.show_contact,
    };
    snprintf(resp.name, sizeof(resp.name), "%s", up.name);
    snprintf(resp.title, sizeof(resp.title), "%s", up.title);
    snprintf(resp.contact, sizeof(resp.contact), "%s", up.contact);
    snprintf(resp.mood_note, sizeof(resp.mood_note), "%s", up.mood_note);
    snprintf(resp.char_id, sizeof(resp.char_id), "%s", character_active()->id);
    *out_len = bt_proto_build_profile_resp(&resp, out, max_out);
}

static void handle_cmd_write(uint16_t conn_handle, const uint8_t *buf, size_t len) {
    if (!buf || len < 1U) {
        send_resp(conn_handle, 0x00U, BT_STATUS_ERR_LEN, NULL, 0U);
        return;
    }

    const uint8_t opcode = buf[0];
    const uint8_t *payload = buf + 1U;
    const size_t plen = len - 1U;

    lock_bt();
    s_cmd_count++;
    unlock_bt();

    if (opcode == BT_CMD_AUTH) {
        if (!s_nonce_valid || plen != BT_PROTO_AUTH_TAG_LEN) {
            s_authed = false;
            send_resp(conn_handle, opcode, BT_STATUS_ERR_LEN, NULL, 0U);
            return;
        }
        uint8_t expected[BT_PROTO_AUTH_TAG_LEN];
        bt_compute_auth_tag(s_sn, s_nonce, expected);
        const bool ok = bt_ct_equal(payload, expected, BT_PROTO_AUTH_TAG_LEN);
        s_nonce_valid = false; /* Single-use challenge */
        if (!ok) {
            s_authed = false;
            ESP_LOGW(TAG, "BLE auth rejected");
            send_resp(conn_handle, opcode, BT_STATUS_ERR_AUTH, NULL, 0U);
            return;
        }
        s_authed = true;
        lock_bt();
        if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
            s_state = BT_STATE_AUTHED;
        }
        unlock_bt();
        const uint8_t ok_pl[1] = { BT_PROTO_VERSION };
        ESP_LOGI(TAG, "BLE client authenticated via SN HMAC");
        send_resp(conn_handle, opcode, BT_STATUS_OK, ok_pl, sizeof(ok_pl));
        return;
    }

    if (!s_authed) {
        send_resp(conn_handle, opcode, BT_STATUS_ERR_AUTH, NULL, 0U);
        return;
    }

    switch ((bt_cmd_opcode_t)opcode) {
    case BT_CMD_SET_WIFI: {
        bt_wifi_cmd_t cmd;
        if (!bt_proto_parse_wifi(payload, plen, &cmd)) {
            send_resp(conn_handle, opcode, BT_STATUS_ERR_LEN, NULL, 0U);
            return;
        }
        const bool connect_now = (cmd.flags & BT_WIFI_FLAG_CONNECT_NOW) != 0U;
        const bool enable_wifi = (cmd.flags & BT_WIFI_FLAG_ENABLE_WIFI) != 0U;
        if (!net_service_set_credentials(cmd.ssid, cmd.pass, connect_now, enable_wifi)) {
            send_resp(conn_handle, opcode, BT_STATUS_ERR_ARG, NULL, 0U);
            return;
        }
        send_resp(conn_handle, opcode, BT_STATUS_OK, NULL, 0U);
        return;
    }

    case BT_CMD_GET_STATUS: {
        net_status_t net = {0};
        net_service_get_status(&net);
        battery_snapshot_t bat = {0};
        battery_service_get(&bat);
        const app_settings_t *cfg = app_settings_get();
        const pet_state_t *pet = pet_storage_state();
        const time_t now = time(NULL);

        bt_status_info_t st = {0};
        st.wifi_state = (uint8_t)net.wifi_state;
        st.rssi = net.rssi;
        memcpy(st.ipv4, net.ipv4, sizeof(st.ipv4));
        st.ntp_synced = rtc_clock_is_ntp_synced() ? 1U : 0U;
        st.tz_offset_h = cfg->tz_offset_h;
        st.dst_enabled = cfg->dst_enabled;
        st.bat_soc = (bat.state == BATTERY_STATE_READY && bat.soc >= 0 && bat.soc <= 100)
                         ? (uint8_t)bat.soc : 0xFFU;
        st.bat_mv = (bat.state == BATTERY_STATE_READY && bat.mv > 0) ? (uint16_t)bat.mv : 0U;
        st.free_heap_kb = (uint16_t)(esp_get_free_heap_size() / 1024U);
        st.totp_count = (uint8_t)totp_store_count();
        st.pet_trust = pet ? pet->trust : 0U;
        st.pet_mood = pet ? pet->mood : 0U;
        st.unix_sec = (now > 0) ? (uint64_t)now : 0ULL;
        snprintf(st.ssid, sizeof(st.ssid), "%s", net.ssid);

        uint8_t status_buf[80];
        const size_t slen = bt_proto_build_status(&st, status_buf, sizeof(status_buf));
        send_resp(conn_handle, opcode, BT_STATUS_OK, status_buf, slen);
        return;
    }

    case BT_CMD_SYNC_TIME: {
        bt_sync_time_cmd_t cmd;
        if (!bt_proto_parse_sync_time(payload, plen, &cmd)) {
            send_resp(conn_handle, opcode, BT_STATUS_ERR_LEN, NULL, 0U);
            return;
        }
        if (cmd.flags & BT_TIME_FLAG_SET_TZ) {
            app_settings_set_tz_offset(cmd.tz_offset_h);
            app_settings_set_dst_enabled(cmd.dst_enabled != 0U);
            app_settings_save();
            rtc_clock_apply_tz();
        }
        if (cmd.flags & BT_TIME_FLAG_SET_EPOCH) {
            rtc_clock_set_epoch(cmd.unix_sec, false);
        }
        if (cmd.flags & BT_TIME_FLAG_TRIGGER_NTP) {
            (void)net_service_sync_ntp_now();
        }
        send_resp(conn_handle, opcode, BT_STATUS_OK, NULL, 0U);
        return;
    }

    case BT_CMD_TOTP_UPSERT: {
        bt_totp_cmd_t cmd;
        if (!bt_proto_parse_totp_upsert(payload, plen, &cmd)) {
            send_resp(conn_handle, opcode, BT_STATUS_ERR_ARG, NULL, 0U);
            return;
        }
        totp_account_t acct = {0};
        snprintf(acct.issuer, sizeof(acct.issuer), "%s", cmd.issuer);
        snprintf(acct.account, sizeof(acct.account), "%s", cmd.account);
        memcpy(acct.secret, cmd.secret, cmd.secret_len);
        acct.secret_len = cmd.secret_len;
        acct.digits = cmd.digits;
        acct.step_sec = cmd.step_sec;
        if (!totp_store_upsert(&acct)) {
            send_resp(conn_handle, opcode, BT_STATUS_ERR_FULL, NULL, 0U);
            return;
        }
        const uint8_t cnt[1] = { (uint8_t)totp_store_count() };
        send_resp(conn_handle, opcode, BT_STATUS_OK, cnt, sizeof(cnt));
        return;
    }

    case BT_CMD_TOTP_LIST: {
        uint8_t out[BT_RESP_MAX - 2U];
        const size_t cnt = totp_store_count();
        size_t pos = 0U;
        out[pos++] = (uint8_t)cnt;
        for (size_t i = 0U; i < cnt; i++) {
            totp_account_t acct = {0};
            if (!totp_store_get(i, &acct)) continue;
            const size_t ilen = strlen(acct.issuer);
            const size_t alen = strlen(acct.account);
            if (pos + 2U + ilen + alen > sizeof(out)) break;
            out[pos++] = (uint8_t)ilen;
            memcpy(out + pos, acct.issuer, ilen);
            pos += ilen;
            out[pos++] = (uint8_t)alen;
            memcpy(out + pos, acct.account, alen);
            pos += alen;
        }
        send_resp(conn_handle, opcode, BT_STATUS_OK, out, pos);
        return;
    }

    case BT_CMD_TOTP_DELETE: {
        if (plen != 1U) {
            send_resp(conn_handle, opcode, BT_STATUS_ERR_LEN, NULL, 0U);
            return;
        }
        if (payload[0] == 0xFFU) {
            totp_store_clear_all();
        } else if (!totp_store_delete(payload[0])) {
            send_resp(conn_handle, opcode, BT_STATUS_ERR_NOT_FOUND, NULL, 0U);
            return;
        }
        const uint8_t cnt[1] = { (uint8_t)totp_store_count() };
        send_resp(conn_handle, opcode, BT_STATUS_OK, cnt, sizeof(cnt));
        return;
    }

    case BT_CMD_PET_PING: {
        const uint8_t flags = (plen >= 1U) ? payload[0] : 0U;
        pet_state_t *pet = pet_storage_state();
        if (pet && (flags & BT_PET_FLAG_GREET_PAT) != 0U) {
            const time_t now = time(NULL);
            (void)pet_core_perform_action(pet, PET_ACT_PAT, (int64_t)now);
            pet_storage_save();
        }
        const uint8_t pl[7] = {
            character_active()->numeric_id,
            pet ? pet->hunger : 0U,
            pet ? pet->thirst : 0U,
            pet ? pet->mood : 0U,
            pet ? pet->energy : 0U,
            pet ? pet->trust : 0U,
            pet ? pet->sleeping : 0U,
        };
        send_resp(conn_handle, opcode, BT_STATUS_OK, pl, sizeof(pl));
        return;
    }

    case BT_CMD_WIFI_CLEAR:
        net_service_clear_credentials();
        send_resp(conn_handle, opcode, BT_STATUS_OK, NULL, 0U);
        return;

    case BT_CMD_GET_PROFILE: {
        uint8_t pbuf[160];
        size_t p_out_len = 0U;
        build_profile_resp_buf(pbuf, sizeof(pbuf), &p_out_len);
        send_resp(conn_handle, opcode, BT_STATUS_OK, pbuf, p_out_len);
        return;
    }

    case BT_CMD_SET_PROFILE: {
        bt_profile_cmd_t cmd;
        if (!bt_proto_parse_profile_set(payload, plen, &cmd)) {
            send_resp(conn_handle, opcode, BT_STATUS_ERR_LEN, NULL, 0U);
            return;
        }
        user_profile_t up = {
            .mood_id = cmd.mood_id,
            .home3_style = cmd.home3_style,
            .show_contact = cmd.show_contact,
        };
        snprintf(up.name, sizeof(up.name), "%s", cmd.name);
        snprintf(up.title, sizeof(up.title), "%s", cmd.title);
        snprintf(up.contact, sizeof(up.contact), "%s", cmd.contact);
        snprintf(up.mood_note, sizeof(up.mood_note), "%s", cmd.mood_note);
        profile_store_apply_fields(cmd.flags, &up);
        profile_store_save();

        uint8_t pbuf[160];
        size_t p_out_len = 0U;
        build_profile_resp_buf(pbuf, sizeof(pbuf), &p_out_len);
        send_resp(conn_handle, opcode, BT_STATUS_OK, pbuf, p_out_len);
        return;
    }

    default:
        send_resp(conn_handle, opcode, BT_STATUS_ERR_UNKNOWN_CMD, NULL, 0U);
        return;
    }
}

static int gatt_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg) {
    (void)attr_handle;
    const uintptr_t cid = (uintptr_t)arg;

    if (cid == 2U && ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        const esp_app_desc_t *desc = esp_app_get_description();
        char info[96];
        const int n = snprintf(info, sizeof(info),
                               "{\"fw\":\"%s\",\"name\":\"%s\",\"proto\":%u,\"pet\":1}",
                               desc ? desc->version : "?", s_dev_name, BT_PROTO_VERSION);
        const int rc = os_mbuf_append(ctxt->om, info, (uint16_t)n);
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    if (cid == 3U && ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        esp_fill_random(s_nonce, sizeof(s_nonce));
        s_nonce_valid = true;
        const int rc = os_mbuf_append(ctxt->om, s_nonce, sizeof(s_nonce));
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    if (cid == 4U && ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        const uint16_t om_len = OS_MBUF_PKTLEN(ctxt->om);
        uint8_t buf[256];
        if (om_len == 0U || om_len > sizeof(buf)) {
            send_resp(conn_handle, 0x00U, BT_STATUS_ERR_LEN, NULL, 0U);
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        uint16_t out_len = 0U;
        if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf), &out_len) != 0) {
            return BLE_ATT_ERR_UNLIKELY;
        }
        handle_cmd_write(conn_handle, buf, out_len);
        return 0;
    }

    if (cid == 5U && ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        if (s_resp_len == 0U) return 0;
        const int rc = os_mbuf_append(ctxt->om, s_resp, (uint16_t)s_resp_len);
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &UUID_SVC_RELIQ.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &UUID_CHR_INFO.u,
                .access_cb = gatt_access_cb,
                .arg = (void *)2,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = &UUID_CHR_CHALLENGE.u,
                .access_cb = gatt_access_cb,
                .arg = (void *)3,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = &UUID_CHR_CMD.u,
                .access_cb = gatt_access_cb,
                .arg = (void *)4,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = &UUID_CHR_RESP.u,
                .access_cb = gatt_access_cb,
                .arg = (void *)5,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_resp_val_handle,
            },
            { 0 },
        },
    },
    { 0 },
};

static void set_adv_data(void) {
    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t *)s_dev_name;
    fields.name_len = (uint8_t)strlen(s_dev_name);
    fields.name_is_complete = 1;

    const pet_state_t *pet = pet_storage_state();
    uint8_t beacon[10];
    const size_t blen = bt_proto_build_pet_beacon(
        character_active()->numeric_id,
        pet ? pet->mood : 0U, pet ? pet->trust : 0U, s_factory_mac, beacon);
    fields.mfg_data = beacon;
    fields.mfg_data_len = (uint8_t)blen;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGW(TAG, "ble_gap_adv_set_fields failed: rc=%d", rc);
    }

    struct ble_hs_adv_fields rsp_fields;
    memset(&rsp_fields, 0, sizeof(rsp_fields));
    rsp_fields.uuids128 = &UUID_SVC_RELIQ;
    rsp_fields.num_uuids128 = 1;
    rsp_fields.uuids128_is_complete = 1;
    rsp_fields.tx_pwr_lvl_is_present = 1;
    rsp_fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;

    rc = ble_gap_adv_rsp_set_fields(&rsp_fields);
    if (rc != 0) {
        ESP_LOGW(TAG, "ble_gap_adv_rsp_set_fields failed: rc=%d", rc);
    }
}

static void start_advertising_internal(void) {
    if (!s_synced || !s_want_enabled) return;
    if (ble_gap_adv_active()) return;

    set_adv_data();

    struct ble_gap_adv_params adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    const int rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                                     &adv_params, bt_gap_event, NULL);
    if (rc == 0) {
        lock_bt();
        if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
            s_state = BT_STATE_ADVERTISING;
        }
        unlock_bt();
        ESP_LOGI(TAG, "BLE advertising as %s", s_dev_name);
    } else {
        ESP_LOGW(TAG, "ble_gap_adv_start failed: rc=%d", rc);
    }
}

static int bt_gap_event(struct ble_gap_event *event, void *arg) {
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn_handle = event->connect.conn_handle;
            s_authed = false;
            s_nonce_valid = false;
            lock_bt();
            s_state = BT_STATE_CONNECTED;
            unlock_bt();
            ESP_LOGI(TAG, "BLE peer connected (handle=%u)", (unsigned)s_conn_handle);
        } else {
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            start_advertising_internal();
        }
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "BLE peer disconnected (reason=%d)", event->disconnect.reason);
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_authed = false;
        s_nonce_valid = false;
        lock_bt();
        s_state = s_want_enabled ? BT_STATE_ADVERTISING : BT_STATE_OFF;
        unlock_bt();
        if (s_want_enabled) {
            start_advertising_internal();
        }
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        if (s_want_enabled && s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
            start_advertising_internal();
        }
        return 0;

    default:
        return 0;
    }
}

static void on_ble_reset(int reason) {
    ESP_LOGW(TAG, "NimBLE reset (reason=%d)", reason);
}

static void on_ble_sync(void) {
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_util_ensure_addr failed: rc=%d", rc);
        return;
    }
    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_id_infer_auto failed: rc=%d", rc);
        return;
    }
    s_synced = true;
    if (s_want_enabled) {
        start_advertising_internal();
    }
}

static void ble_host_task(void *param) {
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static bool start_nimble_stack(void) {
    if (s_stack_inited) return true;

    const esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init failed: %s", esp_err_to_name(err));
        return false;
    }

    ble_hs_cfg.reset_cb = on_ble_reset;
    ble_hs_cfg.sync_cb = on_ble_sync;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    (void)ble_svc_gap_device_name_set(s_dev_name);

    int rc = ble_gatts_count_cfg(s_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_count_cfg failed: rc=%d", rc);
        return false;
    }
    rc = ble_gatts_add_svcs(s_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_add_svcs failed: rc=%d", rc);
        return false;
    }

    nimble_port_freertos_init(ble_host_task);
    s_stack_inited = true;
    return true;
}

void bt_service_init(void) {
    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
    }
    (void)esp_read_mac(s_factory_mac, ESP_MAC_EFUSE_FACTORY);
    snprintf(s_dev_name, sizeof(s_dev_name), "Reliq-%02X%02X",
             s_factory_mac[4], s_factory_mac[5]);
    bt_format_sn(s_factory_mac, s_sn);

    const bool enable = (app_settings_get()->bt_enabled != 0U);
    s_want_enabled = enable;
    s_state = BT_STATE_OFF;
    ESP_LOGI(TAG, "Initialized (%s, bt_en=%d)", s_dev_name, (int)enable);
    if (enable) {
        bt_service_set_enabled(true);
    }
}

void bt_service_set_enabled(bool enabled) {
    app_settings_set_bt_enabled(enabled);
    s_want_enabled = enabled;

    if (!enabled) {
        if (s_synced) {
            (void)ble_gap_adv_stop();
            if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
                (void)ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
            }
        }
        if (s_stack_inited) {
            const int rc = nimble_port_stop();
            if (rc == 0) {
                vTaskDelay(pdMS_TO_TICKS(10));
                const esp_err_t derr = nimble_port_deinit();
                if (derr != ESP_OK) {
                    ESP_LOGW(TAG, "nimble_port_deinit failed: %s", esp_err_to_name(derr));
                }
            } else {
                ESP_LOGW(TAG, "nimble_port_stop failed: rc=%d", rc);
            }
            s_stack_inited = false;
            s_synced = false;
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_resp_val_handle = 0U;
        }
        s_authed = false;
        s_nonce_valid = false;
        lock_bt();
        s_state = BT_STATE_OFF;
        unlock_bt();
        ESP_LOGI(TAG, "BLE disabled & deinitialized (free_heap=%lu B)",
                 (unsigned long)esp_get_free_heap_size());
        return;
    }

    if (!start_nimble_stack()) {
        lock_bt();
        s_state = BT_STATE_OFF;
        unlock_bt();
        return;
    }
    if (s_synced) {
        start_advertising_internal();
    }
}

void bt_service_get_status(bt_status_t *out) {
    if (!out) return;
    lock_bt();
    out->state = s_state;
    out->cmd_count = s_cmd_count;
    snprintf(out->dev_name, sizeof(out->dev_name), "%s", s_dev_name);
    snprintf(out->sn, sizeof(out->sn), "%s", s_sn);
    unlock_bt();
}

void bt_service_refresh_beacon(void) {
    if (s_synced && s_want_enabled && s_conn_handle == BLE_HS_CONN_HANDLE_NONE &&
        ble_gap_adv_active()) {
        set_adv_data();
    }
}
