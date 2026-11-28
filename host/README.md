# aio-reliquary Host Companion Tools

Provision Wi-Fi credentials, synchronize RTC + timezone/DST + NTP, manage TOTP 2FA accounts in `user_nvs`, and interact with Rosmontis over BLE 5.0 using the device's hardware Serial Number (`AR-XXXXXXXXXXXX`, shown in **Settings → About** and **Settings → Network**) for HMAC-SHA256 authentication.

## 1. Enable Bluetooth on the Board

On your `aio-reliquary` device, open **Settings → Network → Bluetooth** and switch it **On**. Note the device name (`Reliq-XXXX`) and Serial Number (`AR-XXXXXXXXXXXX`).

## 2. Option A — Python Interactive & Scriptable CLI (`reliquary_bt.py`)

```bash
python3 -m pip install -r host/requirements.txt

# Zero-arg interactive dashboard (auto-scan, SN profile cache, guided menu):
python3 host/reliquary_bt.py
```

Or run single commands directly (remembered SN profiles & `RELIQUARY_SN` allow omitting `--sn` after first login):

```bash
# Discover nearby Reliquary units & Pet-to-Pet advertising beacons
python3 host/reliquary_bt.py scan

# Interactive hidden password prompt + wait for Wi-Fi IP assignment
python3 host/reliquary_bt.py --sn AR-4C11AE325104 wifi --ssid "MyWiFi" --wait

# Calibrate clock + host timezone (e.g. UTC+8) + trigger NTP sync
python3 host/reliquary_bt.py time --utc-offset 8 --ntp

# Import standard otpauth://totp/... URI or manual Base32 secret into user_nvs
python3 host/reliquary_bt.py totp-add --uri "otpauth://totp/GitHub:user?secret=JBSWY3DPEHPK3PXP"
python3 host/reliquary_bt.py totp-list

# Script-friendly JSON output, Pet greeting, and cached SN profile management
python3 host/reliquary_bt.py --json status
python3 host/reliquary_bt.py pet
python3 host/reliquary_bt.py profile show
```

## 3. Option B — Zero-Install Web Bluetooth GUI (`reliquary_web_bt.html`)

Open `host/reliquary_web_bt.html` in Chrome or Edge (`chrome://flags/#enable-experimental-web-platform-features` if on Linux desktop) to provision Wi-Fi, calibrate clock/timezone/NTP, and manage TOTP secrets interactively.

## BLE GATT Protocol Summary

- **Service UUID**: `72656c69-7175-6172-7900-000100000001`
  - `INFO` (`...0002`, READ): public JSON (`fw`, `name`, `proto`, `pet`) — no SN exposed.
  - `CHALLENGE` (`...0003`, READ): fresh 16-byte single-use CSPRNG nonce.
  - `CMD` (`...0004`, WRITE): command packet (`[opcode, payload...]`). Must send `0x01` (`HMAC-SHA256(key=SN, msg="RELIQ-AUTH-V1" || nonce)`) first.
  - `RESP` (`...0005`, READ | NOTIFY): `[opcode, status, payload...]`.
- **Pet-to-Pet Advertising Beacon** (Manufacturer Specific Data, company ID `0xFFFF`):
  `['R','Q', proto_ver, pet_id, mood, trust, mac4, mac5]` for future proximity play between two identical hardware units.
