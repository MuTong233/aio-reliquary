#!/usr/bin/env python3
"""Unit tests for host/reliquary_bt.py BLE protocol, URI parsing, profiles & CLI."""

from __future__ import annotations

import stat
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "host"))

import reliquary_bt as rb  # noqa: E402


def test_auth_tag_vector() -> None:
    assert rb.normalize_sn("ar-4c11ae325104") == "AR-4C11AE325104"
    assert rb.normalize_sn("4c:11:ae:32:51:04") == "AR-4C11AE325104"
    try:
        rb.normalize_sn("NOT-HEX")
        raise AssertionError("Expected ValueError for invalid SN")
    except ValueError:
        pass

    nonce = bytes((i * 17 + 3) & 0xFF for i in range(16))
    tag = rb.compute_auth_tag("AR-4C11AE325104", nonce)
    assert len(tag) == 32
    pkt = rb.encode_auth_cmd("AR-4C11AE325104", nonce)
    assert pkt[0] == rb.CMD_AUTH and pkt[1:] == tag


def test_wifi_and_time_framing() -> None:
    wpkt = rb.encode_wifi_cmd("MyWiFi", "pass1234", True, True)
    assert wpkt == b"\x02\x06MyWiFi\x08pass1234\x03"

    tpkt = rb.encode_sync_time_cmd(
        1795800000, tz_offset_h=-5, dst_enabled=True, set_epoch=True, set_tz=True, trigger_ntp=True
    )
    assert len(tpkt) == 12
    assert tpkt[0] == rb.CMD_SYNC_TIME
    assert int.from_bytes(tpkt[1:9], "little", signed=True) == 1795800000
    assert int.from_bytes(tpkt[9:10], "little", signed=True) == -5
    assert tpkt[10] == 1 and tpkt[11] == 0x07


def test_totp_base32_otpauth_and_status() -> None:
    # RFC 4648 "12345678901234567890" -> GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ
    raw = rb.decode_base32_secret("gezd gnbv-gy3tqojqgezdgnbvgy3tqojq")
    assert raw == b"12345678901234567890"

    upkt = rb.encode_totp_upsert_cmd("GitHub", "u@x", "JBSWY3DPEHPK3PXP")
    assert upkt[0] == rb.CMD_TOTP_UPSERT
    assert rb.decode_base32_secret("JBSWY3DPEHPK3PXP") == b"Hello!\xde\xad\xbe\xef"

    parsed = rb.parse_otpauth_uri(
        "otpauth://totp/Cloudflare:ops%40reliquary.dev?secret=jbswy3dpehpk3pxp&issuer=Cloudflare&digits=8&period=60"
    )
    assert parsed == {
        "issuer": "Cloudflare",
        "account": "ops@reliquary.dev",
        "secret": "JBSWY3DPEHPK3PXP",
        "digits": 8,
        "step": 60,
    }
    for bad_uri in ["https://example.com", "otpauth://hotp/a:b?secret=JBSWY3DPEHPK3PXP", "otpauth://totp/a:b"]:
        try:
            rb.parse_otpauth_uri(bad_uri)
            raise AssertionError(f"Expected ValueError for {bad_uri}")
        except ValueError:
            pass

    # Build a synthetic status response matching C layout
    import struct

    st_pl = struct.pack(
        "<BBbBBBBBbBBHHBBBQB",
        1, 3, -52, 192, 168, 1, 88, 1, 8, 0, 94, 4120, 128, 4, 41, 100, 1795800000, 6
    ) + b"LabNet"
    dec = rb.decode_status_payload(st_pl)
    assert dec["wifi_state"] == "CONNECTED"
    assert dec["ip"] == "192.168.1.88"
    assert dec["tz_offset_h"] == 8
    assert dec["ssid"] == "LabNet"
    assert dec["bat_mv"] == 4120

    beacon = rb.parse_pet_beacon(b"\xff\xffRQ\x01\x01\x63\x29\x51\x04")
    assert beacon == {"proto": 1, "pet_id": 1, "mood": 99, "trust": 41, "tag": "5104"}


def test_profile_store_and_parser() -> None:
    with tempfile.TemporaryDirectory() as td:
        p = Path(td) / "profiles.json"
        store = rb.ProfileStore(p)
        store.remember("Reliq-5104", "AA:BB:CC:DD:EE:FF", "4c11ae325104")
        assert store.get_sn("Reliq-5104") == "AR-4C11AE325104"
        assert store.get_sn(address="AA:BB:CC:DD:EE:FF") == "AR-4C11AE325104"
        mode = stat.S_IMODE(p.stat().st_mode)
        assert mode == 0o600
        raw_txt = p.read_text(encoding="utf-8")
        assert "password" not in raw_txt and "secret" not in raw_txt
        assert store.forget("Reliq-5104") is True
        assert store.get_sn("Reliq-5104") is None

    ap = rb.build_parser()
    no_args = ap.parse_args([])
    assert no_args.cmd is None
    w_args = ap.parse_args(["--json", "wifi", "--ssid", "Lab", "--wait"])
    assert w_args.json is True and w_args.cmd == "wifi" and w_args.wait is True
    t_args = ap.parse_args(["totp-add", "--uri", "otpauth://totp/Test:a?secret=JBSWY3DPEHPK3PXP"])
    assert t_args.cmd == "totp-add" and t_args.uri.startswith("otpauth://")
    pg_args = ap.parse_args(["--json", "profile", "get"])
    assert pg_args.cmd == "profile" and pg_args.action == "get" and pg_args.json is True
    ps_args = ap.parse_args(["profile", "set", "--name", "Amiya", "--mood", "2", "--style", "1", "--show-contact", "1"])
    assert ps_args.cmd == "profile" and ps_args.action == "set" and ps_args.mood == 2 and ps_args.style == 1

    spkt = rb.encode_set_profile_cmd(name="Doctor", title="RI", contact="@doc", mood_id=3, mood_note="Brewing", home3_style=1, show_contact=False)
    assert spkt[0] == rb.CMD_SET_PROFILE and spkt[2] == 3 and spkt[3] == 1 and spkt[4] == 0
    mock_resp = (
        bytes([1, 3, 1, 0])
        + bytes([6]) + b"Doctor"
        + bytes([2]) + b"RI"
        + bytes([4]) + b"@doc"
        + bytes([7]) + b"Brewing"
        + bytes([15]) + b"char_391_rosmon"
    )
    prof = rb.decode_profile_payload(mock_resp)
    assert prof["name"] == "Doctor" and prof["mood_name"] == "Creative" and prof["character_id"] == "char_391_rosmon"


if __name__ == "__main__":
    test_auth_tag_vector()
    test_wifi_and_time_framing()
    test_totp_base32_otpauth_and_status()
    test_profile_store_and_parser()
    print("test_host_bt: PASS")
