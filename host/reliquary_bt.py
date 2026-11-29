#!/usr/bin/env python3
"""Companion BLE client, interactive CLI, & protocol library for aio-reliquary."""

from __future__ import annotations

import argparse
import asyncio
import base64
import datetime as _dt
import getpass
import hashlib
import hmac
import json
import os
import re
import struct
import sys
import time
import urllib.parse
from contextlib import contextmanager
from pathlib import Path
from typing import Any, Iterator

try:
    from rich import box
    from rich.console import Console
    from rich.panel import Panel
    from rich.prompt import Confirm, Prompt
    from rich.table import Table

    _HAS_RICH = True
except ImportError:
    _HAS_RICH = False

SVC_UUID = "72656c69-7175-6172-7900-000100000001"
CHR_INFO_UUID = "72656c69-7175-6172-7900-000100000002"
CHR_CHALLENGE_UUID = "72656c69-7175-6172-7900-000100000003"
CHR_CMD_UUID = "72656c69-7175-6172-7900-000100000004"
CHR_RESP_UUID = "72656c69-7175-6172-7900-000100000005"

PROTO_VERSION = 1

CMD_AUTH = 0x01
CMD_SET_WIFI = 0x02
CMD_GET_STATUS = 0x03
CMD_SYNC_TIME = 0x04
CMD_TOTP_UPSERT = 0x05
CMD_TOTP_LIST = 0x06
CMD_TOTP_DELETE = 0x07
CMD_PET_PING = 0x08
CMD_WIFI_CLEAR = 0x09
CMD_GET_PROFILE = 0x0A
CMD_SET_PROFILE = 0x0B

PROF_FLAG_NAME = 1 << 0
PROF_FLAG_TITLE = 1 << 1
PROF_FLAG_CONTACT = 1 << 2
PROF_FLAG_MOOD = 1 << 3
PROF_FLAG_NOTE = 1 << 4
PROF_FLAG_STYLE = 1 << 5
PROF_FLAG_SHOW_CONTACT = 1 << 6

MOOD_NAMES = [
    "Focused",
    "Chill",
    "Happy",
    "Creative",
    "Gaming",
    "Break",
    "Sleepy",
    "Busy",
]

HOME3_STYLES = [
    "Split",
    "Card",
    "Pet",
]

STATUS_NAMES = {
    0x00: "OK",
    0x01: "ERR_AUTH",
    0x02: "ERR_LEN",
    0x03: "ERR_ARG",
    0x04: "ERR_FULL",
    0x05: "ERR_NOT_FOUND",
    0x06: "ERR_UNKNOWN_CMD",
}

WIFI_STATES = {
    0: "OFF",
    1: "IDLE",
    2: "CONNECTING",
    3: "CONNECTED",
    4: "FAILED",
}

SN_HEX_RE = re.compile(r"^[0-9A-F]{12}$")


# ---------------------------------------------------------------------------
# Pure protocol & validation helpers (stdlib only)
# ---------------------------------------------------------------------------


def normalize_sn(raw: str) -> str:
    """Normalize SN/MAC input to canonical 'AR-XXXXXXXXXXXX' format."""
    cleaned = raw.strip().upper().replace(":", "").replace(" ", "")
    if cleaned.startswith("AR-"):
        hex_part = cleaned[3:]
    elif cleaned.startswith("AR") and len(cleaned) == 14:
        hex_part = cleaned[2:]
    else:
        hex_part = cleaned.replace("-", "")
    if not SN_HEX_RE.match(hex_part):
        raise ValueError(
            f"Invalid SN '{raw}'. Expected format AR-XXXXXXXXXXXX (12 hex characters, see Settings -> About)."
        )
    return f"AR-{hex_part}"


def compute_auth_tag(sn: str, nonce: bytes) -> bytes:
    if len(nonce) != 16:
        raise ValueError(f"Expected 16-byte nonce, got {len(nonce)}")
    return hmac.new(sn.strip().encode("utf-8"), b"RELIQ-AUTH-V1" + nonce, hashlib.sha256).digest()


def encode_auth_cmd(sn: str, nonce: bytes) -> bytes:
    return bytes([CMD_AUTH]) + compute_auth_tag(sn, nonce)


def encode_wifi_cmd(
    ssid: str, password: str = "", connect_now: bool = True, enable_wifi: bool = True
) -> bytes:
    sb = ssid.encode("utf-8")
    pb = password.encode("utf-8")
    if not (1 <= len(sb) <= 32):
        raise ValueError("SSID must be 1..32 UTF-8 bytes")
    if len(pb) > 64:
        raise ValueError("Password must be <= 64 UTF-8 bytes")
    flags = (0x01 if connect_now else 0) | (0x02 if enable_wifi else 0)
    return bytes([CMD_SET_WIFI, len(sb)]) + sb + bytes([len(pb)]) + pb + bytes([flags])


def encode_sync_time_cmd(
    unix_sec: int,
    tz_offset_h: int = 0,
    dst_enabled: bool = False,
    set_epoch: bool = True,
    set_tz: bool = True,
    trigger_ntp: bool = False,
) -> bytes:
    if not (-12 <= tz_offset_h <= 14):
        raise ValueError("tz_offset_h must be in -12..+14")
    flags = (0x01 if set_epoch else 0) | (0x02 if set_tz else 0) | (0x04 if trigger_ntp else 0)
    return bytes([CMD_SYNC_TIME]) + struct.pack(
        "<qbBB", unix_sec, tz_offset_h, 1 if dst_enabled else 0, flags
    )


def decode_base32_secret(secret_b32: str) -> bytes:
    cleaned = "".join(ch for ch in secret_b32.strip().upper() if ch not in {" ", "\t", "-", "="})
    if not cleaned:
        raise ValueError("Base32 TOTP secret cannot be empty")
    pad = (-len(cleaned)) % 8
    raw = base64.b32decode(cleaned + ("=" * pad), casefold=True)
    if not (1 <= len(raw) <= 40):
        raise ValueError(f"Decoded TOTP secret must be 1..40 bytes, got {len(raw)}")
    return raw


def parse_otpauth_uri(uri: str) -> dict[str, Any]:
    """Parse otpauth://totp/[Issuer:]Account?secret=...&issuer=...&digits=6&period=30."""
    parsed = urllib.parse.urlparse(uri.strip())
    if parsed.scheme.lower() != "otpauth" or parsed.netloc.lower() != "totp":
        raise ValueError("Expected an 'otpauth://totp/...' URI")

    raw_label = urllib.parse.unquote(parsed.path.lstrip("/"))
    label_issuer = ""
    account = raw_label
    if ":" in raw_label:
        label_issuer, account = (s.strip() for s in raw_label.split(":", 1))
    else:
        account = raw_label.strip()

    qs = urllib.parse.parse_qs(parsed.query, keep_blank_values=False)
    secret_list = qs.get("secret", [])
    if not secret_list:
        raise ValueError("otpauth URI is missing required 'secret' parameter")
    secret_clean = "".join(ch for ch in secret_list[0].strip().upper() if ch not in {" ", "-"})
    _ = decode_base32_secret(secret_clean)

    issuer = (qs.get("issuer", [label_issuer])[0] or label_issuer or "Account").strip()
    if not account:
        account = "user"
    digits = int(qs.get("digits", ["6"])[0])
    step = int(qs.get("period", ["30"])[0])
    if not (4 <= digits <= 8):
        raise ValueError(f"Unsupported TOTP digits={digits} (expected 4..8)")
    if not (5 <= step <= 300):
        raise ValueError(f"Unsupported TOTP period={step} (expected 5..300)")

    return {
        "issuer": issuer,
        "account": account,
        "secret": secret_clean,
        "digits": digits,
        "step": step,
    }


def encode_totp_upsert_cmd(
    issuer: str,
    account: str,
    secret_b32: str,
    digits: int = 6,
    step_sec: int = 30,
) -> bytes:
    ib = issuer.encode("utf-8")[:23]
    ab = account.encode("utf-8")[:31]
    sb = decode_base32_secret(secret_b32)
    return (
        bytes([CMD_TOTP_UPSERT, len(ib)])
        + ib
        + bytes([len(ab)])
        + ab
        + bytes([len(sb)])
        + sb
        + struct.pack("<BH", digits, step_sec)
    )


def encode_totp_delete_cmd(index: int) -> bytes:
    return bytes([CMD_TOTP_DELETE, index & 0xFF])


def encode_pet_ping_cmd(greet_pat: bool = True) -> bytes:
    return bytes([CMD_PET_PING, 0x01 if greet_pat else 0x00])


def encode_set_profile_cmd(
    *,
    name: str | None = None,
    title: str | None = None,
    contact: str | None = None,
    mood_id: int | None = None,
    mood_note: str | None = None,
    home3_style: int | None = None,
    show_contact: bool | None = None,
) -> bytes:
    flags = 0
    nb = b""
    tb = b""
    cb = b""
    noteb = b""
    if name is not None:
        flags |= PROF_FLAG_NAME
        nb = name.encode("utf-8")[:23]
    if title is not None:
        flags |= PROF_FLAG_TITLE
        tb = title.encode("utf-8")[:23]
    if contact is not None:
        flags |= PROF_FLAG_CONTACT
        cb = contact.encode("utf-8")[:31]
    if mood_id is not None:
        if not (0 <= mood_id < len(MOOD_NAMES)):
            raise ValueError(f"mood_id must be 0..{len(MOOD_NAMES) - 1}")
        flags |= PROF_FLAG_MOOD
    if mood_note is not None:
        flags |= PROF_FLAG_NOTE
        noteb = mood_note.encode("utf-8")[:31]
    if home3_style is not None:
        if not (0 <= home3_style < len(HOME3_STYLES)):
            raise ValueError(f"home3_style must be 0..{len(HOME3_STYLES) - 1}")
        flags |= PROF_FLAG_STYLE
    if show_contact is not None:
        flags |= PROF_FLAG_SHOW_CONTACT

    return (
        bytes(
            [
                CMD_SET_PROFILE,
                flags,
                mood_id or 0,
                home3_style or 0,
                1 if show_contact else 0,
                len(nb),
            ]
        )
        + nb
        + bytes([len(tb)])
        + tb
        + bytes([len(cb)])
        + cb
        + bytes([len(noteb)])
        + noteb
    )


def _read_len_utf8(pl: bytes, pos: int) -> tuple[str, int]:
    if pos >= len(pl):
        raise ValueError("Truncated string length in profile payload")
    slen = pl[pos]
    pos += 1
    if pos + slen > len(pl):
        raise ValueError("Truncated string body in profile payload")
    return pl[pos : pos + slen].decode("utf-8", "replace"), pos + slen


def decode_profile_payload(pl: bytes) -> dict[str, Any]:
    if len(pl) < 9:
        raise ValueError(f"Profile payload too short: {len(pl)}")
    proto_ver, mood_id, home3_style, show_contact = pl[0], pl[1], pl[2], bool(pl[3])
    pos = 4
    name, pos = _read_len_utf8(pl, pos)
    title, pos = _read_len_utf8(pl, pos)
    contact, pos = _read_len_utf8(pl, pos)
    mood_note, pos = _read_len_utf8(pl, pos)
    char_id, pos = _read_len_utf8(pl, pos)
    mood_name = MOOD_NAMES[mood_id] if mood_id < len(MOOD_NAMES) else f"#{mood_id}"
    style_name = HOME3_STYLES[home3_style] if home3_style < len(HOME3_STYLES) else f"#{home3_style}"
    return {
        "proto": proto_ver,
        "name": name,
        "title": title,
        "contact": contact,
        "mood_id": mood_id,
        "mood_name": mood_name,
        "mood_note": mood_note,
        "home3_style": home3_style,
        "home3_style_name": style_name,
        "show_contact": show_contact,
        "character_id": char_id,
    }


def decode_status_payload(pl: bytes) -> dict[str, Any]:
    if len(pl) < 27:
        raise ValueError(f"Status payload too short: {len(pl)}")
    (
        proto_ver,
        wifi_st,
        rssi,
        ip0,
        ip1,
        ip2,
        ip3,
        ntp_synced,
        tz_h,
        dst_en,
        bat_soc,
        bat_mv,
        heap_kb,
        totp_cnt,
        pet_trust,
        pet_mood,
        unix_sec,
        ssid_len,
    ) = struct.unpack("<BBbBBBBBbBBHHBBBQB", pl[:27])
    ssid = pl[27 : 27 + ssid_len].decode("utf-8", "replace")
    return {
        "proto": proto_ver,
        "wifi_state": WIFI_STATES.get(wifi_st, str(wifi_st)),
        "rssi": rssi,
        "ip": f"{ip0}.{ip1}.{ip2}.{ip3}",
        "ntp_synced": bool(ntp_synced),
        "tz_offset_h": tz_h,
        "dst_enabled": bool(dst_en),
        "bat_soc": None if bat_soc == 0xFF else bat_soc,
        "bat_mv": bat_mv,
        "free_heap_kb": heap_kb,
        "totp_count": totp_cnt,
        "pet_trust": pet_trust,
        "pet_mood": pet_mood,
        "unix_sec": unix_sec,
        "ssid": ssid,
    }


def decode_totp_list_payload(pl: bytes) -> list[tuple[str, str]]:
    if not pl:
        return []
    cnt = pl[0]
    pos = 1
    out: list[tuple[str, str]] = []
    for _ in range(cnt):
        if pos >= len(pl):
            break
        ilen = pl[pos]
        pos += 1
        issuer = pl[pos : pos + ilen].decode("utf-8", "replace")
        pos += ilen
        if pos >= len(pl):
            break
        alen = pl[pos]
        pos += 1
        acct = pl[pos : pos + alen].decode("utf-8", "replace")
        pos += alen
        out.append((issuer, acct))
    return out


def parse_pet_beacon(payload_without_company_id: bytes) -> dict[str, Any] | None:
    if len(payload_without_company_id) == 10 and payload_without_company_id[:2] == b"\xff\xff":
        payload_without_company_id = payload_without_company_id[2:]
    if len(payload_without_company_id) < 8 or payload_without_company_id[:2] != b"RQ":
        return None
    _, _, ver, pet_id, mood, trust, mac4, mac5 = struct.unpack("<BBBBBBBB", payload_without_company_id[:8])
    return {
        "proto": ver,
        "pet_id": pet_id,
        "mood": mood,
        "trust": trust,
        "tag": f"{mac4:02X}{mac5:02X}",
    }


# ---------------------------------------------------------------------------
# Device profile cache (stores name/address/SN only; never stores passwords/TOTP)
# ---------------------------------------------------------------------------


class ProfileStore:
    def __init__(self, path: Path | None = None) -> None:
        if path is not None:
            self.path = path
        else:
            env_path = os.environ.get("RELIQUARY_PROFILE_PATH")
            self.path = Path(env_path) if env_path else (Path.home() / ".config/aio-reliquary/profiles.json")

    def load(self) -> dict[str, Any]:
        if not self.path.is_file():
            return {"last_device": None, "devices": {}}
        try:
            data = json.loads(self.path.read_text(encoding="utf-8"))
            if not isinstance(data, dict):
                return {"last_device": None, "devices": {}}
            devices = data.get("devices")
            if not isinstance(devices, dict):
                devices = {}
            return {"last_device": data.get("last_device"), "devices": devices}
        except (OSError, json.JSONDecodeError):
            return {"last_device": None, "devices": {}}

    def save(self, data: dict[str, Any]) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
        try:
            os.chmod(self.path, 0o600)
        except OSError:
            pass

    def get_sn(self, name: str | None = None, address: str | None = None) -> str | None:
        data = self.load()
        devices = data["devices"]
        if name and name in devices and devices[name].get("sn"):
            return str(devices[name]["sn"])
        if address:
            for entry in devices.values():
                if entry.get("address") == address and entry.get("sn"):
                    return str(entry["sn"])
        last = data.get("last_device")
        if not name and not address and last and last in devices:
            sn = devices[last].get("sn")
            return str(sn) if sn else None
        return None

    def remember(self, name: str, address: str, sn: str) -> None:
        data = self.load()
        norm_sn = normalize_sn(sn)
        key = name or address
        data["last_device"] = key
        data["devices"][key] = {"name": name, "address": address, "sn": norm_sn}
        self.save(data)

    def forget(self, target: str | None = None) -> bool:
        data = self.load()
        if target is None:
            if self.path.is_file():
                self.path.unlink()
            return True
        removed = data["devices"].pop(target, None) is not None
        if data.get("last_device") == target:
            data["last_device"] = next(iter(data["devices"]), None)
        self.save(data)
        return removed


# ---------------------------------------------------------------------------
# Terminal UI helpers (Rich with stdlib fallback)
# ---------------------------------------------------------------------------


def format_bar(val: int, max_val: int, width: int = 12) -> str:
    clamped = max(0, min(max_val, val))
    filled = int(round((clamped / max_val) * width)) if max_val > 0 else 0
    return f"[{'#' * filled}{'-' * (width - filled)}] {val}/{max_val}"


class CliUI:
    def __init__(self, json_mode: bool = False) -> None:
        self.json_mode = json_mode
        self.console = Console() if (_HAS_RICH and not json_mode) else None
        self.err_console = Console(stderr=True) if _HAS_RICH else None

    @contextmanager
    def spinner(self, text: str) -> Iterator[None]:
        if self.console and sys.stdout.isatty():
            with self.console.status(f"[cyan]{text}[/cyan]"):
                yield
        else:
            if not self.json_mode:
                print(f"... {text}")
            yield

    def info(self, msg: str) -> None:
        if self.json_mode:
            return
        if self.console:
            self.console.print(f"[cyan]i[/cyan] {msg}")
        else:
            print(f"[i] {msg}")

    def success(self, msg: str) -> None:
        if self.json_mode:
            return
        if self.console:
            self.console.print(f"[green]✓[/green] {msg}")
        else:
            print(f"[OK] {msg}")

    def warn(self, msg: str) -> None:
        if self.err_console:
            self.err_console.print(f"[yellow]![/yellow] {msg}")
        else:
            print(f"[WARN] {msg}", file=sys.stderr)

    def error(self, msg: str) -> None:
        if self.err_console:
            self.err_console.print(f"[bold red]✗ {msg}[/bold red]")
        else:
            print(f"ERROR: {msg}", file=sys.stderr)

    def ask(self, label: str, default: str | None = None, secret: bool = False) -> str:
        if secret:
            prompt_txt = f"{label}: "
            return getpass.getpass(prompt_txt)
        if self.console:
            if default is not None:
                return Prompt.ask(label, default=default, console=self.console)
            return Prompt.ask(label, console=self.console)
        suffix = f" [{default}]" if default is not None else ""
        val = input(f"{label}{suffix}: ").strip()
        return val if val else (default or "")

    def confirm(self, label: str, default: bool = False) -> bool:
        if self.console:
            return Confirm.ask(label, default=default, console=self.console)
        tag = "Y/n" if default else "y/N"
        ans = input(f"{label} [{tag}]: ").strip().lower()
        if not ans:
            return default
        return ans in {"y", "yes"}

    def show_scan(self, entries: list[dict[str, Any]]) -> None:
        if self.json_mode:
            print(json.dumps(entries, indent=2))
            return
        if not entries:
            self.warn("No aio-reliquary devices detected. Enable Settings -> Network -> Bluetooth on the board.")
            return
        if self.console:
            tbl = Table(title="Nearby aio-reliquary Devices", box=box.ROUNDED, border_style="cyan")
            tbl.add_column("#", style="bold cyan", justify="right")
            tbl.add_column("Name", style="bold white")
            tbl.add_column("Address", style="dim")
            tbl.add_column("RSSI", justify="right")
            tbl.add_column("Pet Beacon", style="magenta")
            for idx, e in enumerate(entries, 1):
                b = e.get("beacon")
                bstr = f"Rosmontis Mood:{b['mood']} Trust:{b['trust']}" if b else "--"
                tbl.add_row(str(idx), e["name"], e["address"], f"{e['rssi']} dBm", bstr)
            self.console.print(tbl)
        else:
            for idx, e in enumerate(entries, 1):
                b = e.get("beacon")
                bstr = f"Mood={b['mood']} Trust={b['trust']}" if b else "--"
                print(f"[{idx}] {e['name']}  {e['address']}  rssi={e['rssi']}  beacon={bstr}")

    def show_status(self, st: dict[str, Any], info: dict[str, Any] | None = None) -> None:
        if self.json_mode:
            out = dict(st)
            if info:
                out["info"] = info
            print(json.dumps(out, indent=2))
            return
        tz = st["tz_offset_h"]
        tz_str = f"UTC{tz:+d}" + (" +1h DST" if st["dst_enabled"] else "")
        dt_str = "--"
        if st["unix_sec"] > 0:
            eff = _dt.timezone(_dt.timedelta(hours=tz + (1 if st["dst_enabled"] else 0)))
            dt_str = _dt.datetime.fromtimestamp(st["unix_sec"], tz=eff).strftime("%Y-%m-%d %H:%M:%S")
        bat_str = f"{'--' if st['bat_soc'] is None else st['bat_soc']}% ({st['bat_mv']} mV)"
        wifi_str = f"{st['wifi_state']}"
        if st["ssid"]:
            wifi_str += f" · {st['ssid']}"
        if st["wifi_state"] == "CONNECTED":
            wifi_str += f" · {st['ip']} ({st['rssi']} dBm)"

        title = f"{info.get('name', 'aio-reliquary')} (FW v{info.get('fw', '?')})" if info else "Device Status"
        if self.console:
            grid = Table.grid(padding=(0, 2))
            grid.add_column(style="bold cyan", no_wrap=True)
            grid.add_column(style="white")
            grid.add_row("Wi-Fi", wifi_str)
            grid.add_row("Clock", f"{dt_str}  [{tz_str}]  NTP: {'Synced' if st['ntp_synced'] else 'Not synced'}")
            grid.add_row("Power & RAM", f"Battery {bat_str}  ·  Free Heap {st['free_heap_kb']} KB")
            grid.add_row("2FA Vault", f"{st['totp_count']}/8 accounts")
            grid.add_row("Rosmontis", f"Mood {format_bar(st['pet_mood'], 100)}  ·  Trust {format_bar(st['pet_trust'], 200)}")
            self.console.print(Panel(grid, title=f"[bold cyan]{title}[/bold cyan]", border_style="cyan", box=box.ROUNDED))
        else:
            print(f"=== {title} ===")
            print(f"  Wi-Fi      : {wifi_str}")
            print(f"  Clock      : {dt_str} [{tz_str}] NTP={st['ntp_synced']}")
            print(f"  Power/RAM  : {bat_str} | Heap {st['free_heap_kb']} KB")
            print(f"  2FA Vault  : {st['totp_count']}/8 accounts")
            print(f"  Rosmontis  : Mood {format_bar(st['pet_mood'], 100)} | Trust {format_bar(st['pet_trust'], 200)}")

    def show_totp_list(self, items: list[tuple[str, str]]) -> None:
        if self.json_mode:
            print(json.dumps([{"index": i, "issuer": iss, "account": acc} for i, (iss, acc) in enumerate(items)], indent=2))
            return
        if not items:
            self.warn("TOTP vault is empty.")
            return
        if self.console:
            tbl = Table(title="TOTP 2FA Vault (user_nvs)", box=box.ROUNDED, border_style="magenta")
            tbl.add_column("Slot", style="bold magenta", justify="right")
            tbl.add_column("Issuer", style="bold white")
            tbl.add_column("Account", style="cyan")
            for idx, (issuer, acct) in enumerate(items):
                tbl.add_row(str(idx), issuer, acct)
            self.console.print(tbl)
        else:
            for idx, (issuer, acct) in enumerate(items):
                print(f"[{idx}] {issuer} ({acct})")

    def show_pet(self, pl: bytes) -> None:
        if len(pl) < 7:
            raise RuntimeError("Malformed pet response")
        pet_id, h, w, m, e, t, slp = pl[:7]
        if self.json_mode:
            print(
                json.dumps(
                    {
                        "pet_id": pet_id,
                        "hunger": h,
                        "water": w,
                        "mood": m,
                        "energy": e,
                        "trust": t,
                        "sleeping": bool(slp),
                    },
                    indent=2,
                )
            )
            return
        if self.console:
            grid = Table.grid(padding=(0, 2))
            grid.add_column(style="bold magenta")
            grid.add_column(style="white")
            grid.add_row("State", "Sleeping (zzZ)" if slp else "Awake")
            grid.add_row("Hunger", format_bar(h, 100))
            grid.add_row("Water", format_bar(w, 100))
            grid.add_row("Mood", format_bar(m, 100))
            grid.add_row("Energy", format_bar(e, 100))
            grid.add_row("Trust", format_bar(t, 200))
            self.console.print(Panel(grid, title="[bold magenta]Rosmontis (#1)[/bold magenta]", border_style="magenta", box=box.ROUNDED))
        else:
            print(f"Pet #{pet_id} ({'Sleeping' if slp else 'Awake'}): H={h} W={w} M={m} E={e} T={t}")

    def show_user_profile(self, prof: dict[str, Any]) -> None:
        if self.json_mode:
            print(json.dumps(prof, indent=2))
            return
        if self.console:
            grid = Table.grid(padding=(0, 2))
            grid.add_column(style="bold cyan")
            grid.add_column(style="white")
            grid.add_row("Name", prof["name"])
            grid.add_row("Title", prof["title"] or "--")
            grid.add_row("Contact", prof["contact"] or "--")
            grid.add_row("Mood", f"{prof['mood_id']} · {prof['mood_name']}")
            grid.add_row("Mood Note", prof["mood_note"] or "(default tagline)")
            grid.add_row("Home3 Layout", f"{prof['home3_style_name']} (show {'Contact' if prof['show_contact'] else 'Note'})")
            grid.add_row("Character", prof["character_id"] or "--")
            self.console.print(Panel(grid, title="[bold cyan]Personal Card & Mood[/bold cyan]", border_style="cyan", box=box.ROUNDED))
        else:
            print(
                f"Name={prof['name']} | Title={prof['title']} | Contact={prof['contact']} | "
                f"Mood={prof['mood_name']} ({prof['mood_id']}) | Style={prof['home3_style_name']} | "
                f"Char={prof['character_id']}"
            )


# ---------------------------------------------------------------------------
# Async BLE Transport
# ---------------------------------------------------------------------------


class ReliquaryBleClient:
    def __init__(self, device_filter: str | None = None, address: str | None = None) -> None:
        self.device_filter = device_filter
        self.address = address

    @staticmethod
    def _require_bleak() -> tuple[Any, Any]:
        try:
            from bleak import BleakClient, BleakScanner  # type: ignore
        except ImportError as exc:
            raise RuntimeError(
                "Missing 'bleak'. Install host dependencies with:\n"
                "  python3 -m pip install -r host/requirements.txt"
            ) from exc
        return BleakClient, BleakScanner

    async def discover_devices(self, timeout: float = 4.5) -> list[dict[str, Any]]:
        _, BleakScanner = self._require_bleak()
        discovered = await BleakScanner.discover(timeout=timeout, return_adv=True)
        entries: list[dict[str, Any]] = []
        for dev, adv in discovered.values():
            name = dev.name or adv.local_name or ""
            svcs = [s.lower() for s in (adv.service_uuids or [])]
            mfg = adv.manufacturer_data.get(0xFFFF)
            beacon = parse_pet_beacon(bytes(mfg)) if mfg else None
            if SVC_UUID in svcs or name.startswith("Reliq-") or beacon:
                entries.append(
                    {
                        "device": dev,
                        "name": name or dev.address,
                        "address": dev.address,
                        "rssi": adv.rssi,
                        "beacon": beacon,
                    }
                )
        entries.sort(key=lambda e: e["rssi"], reverse=True)
        return entries

    async def find_target(self, timeout: float = 5.0) -> Any:
        _, BleakScanner = self._require_bleak()
        if self.address:
            dev = await BleakScanner.find_device_by_address(self.address, timeout=timeout)
            if dev:
                return dev
            raise RuntimeError(f"BLE device address '{self.address}' not found")

        entries = await self.discover_devices(timeout=timeout)
        if self.device_filter:
            for e in entries:
                if self.device_filter.lower() in e["name"].lower():
                    return e["device"]
            raise RuntimeError(f"No Reliquary device matching '{self.device_filter}' found")
        if entries:
            return entries[0]["device"]
        raise RuntimeError(
            "No aio-reliquary BLE device found. Turn On Settings -> Network -> Bluetooth on the board."
        )

    async def read_info(self, client: Any) -> dict[str, Any]:
        raw = bytes(await client.read_gatt_char(CHR_INFO_UUID))
        return json.loads(raw.decode("utf-8"))

    async def send_command(self, client: Any, packet: bytes) -> bytes:
        evt = asyncio.Event()
        holder: list[bytes] = []

        def on_notify(_char: Any, data: bytearray) -> None:
            holder.append(bytes(data))
            evt.set()

        await client.start_notify(CHR_RESP_UUID, on_notify)
        try:
            await client.write_gatt_char(CHR_CMD_UUID, packet, response=True)
            await asyncio.wait_for(evt.wait(), timeout=5.0)
        finally:
            await client.stop_notify(CHR_RESP_UUID)

        resp = holder[0] if holder else bytes(await client.read_gatt_char(CHR_RESP_UUID))
        if len(resp) < 2:
            raise RuntimeError(f"Malformed BLE response: {resp!r}")
        opcode, status = resp[0], resp[1]
        if status != 0x00:
            raise RuntimeError(
                f"Device returned {STATUS_NAMES.get(status, hex(status))} for cmd 0x{opcode:02x}"
            )
        return resp[2:]

    async def authenticate(self, client: Any, sn: str) -> str:
        norm_sn = normalize_sn(sn)
        nonce = bytes(await client.read_gatt_char(CHR_CHALLENGE_UUID))
        await self.send_command(client, encode_auth_cmd(norm_sn, nonce))
        return norm_sn


# ---------------------------------------------------------------------------
# Helpers for resolving SN & waiting on Wi-Fi
# ---------------------------------------------------------------------------


def resolve_sn_sync(
    explicit_sn: str | None,
    profiles: ProfileStore,
    dev_name: str | None,
    dev_addr: str | None,
    ui: CliUI,
) -> str:
    if explicit_sn:
        return normalize_sn(explicit_sn)
    env_sn = os.environ.get("RELIQUARY_SN")
    if env_sn:
        return normalize_sn(env_sn)
    cached = profiles.get_sn(dev_name, dev_addr)
    if cached:
        ui.info(f"Using saved SN {cached} for {dev_name or dev_addr or 'device'}")
        return cached
    if sys.stdin.isatty() and not ui.json_mode:
        entered = ui.ask("Hardware SN (from Settings -> About, e.g. AR-4C11AE325104)")
        return normalize_sn(entered)
    raise RuntimeError(
        "Missing hardware SN. Pass --sn AR-XXXXXXXXXXXX, set RELIQUARY_SN, or run interactively."
    )


async def wait_wifi_connected(
    cli: ReliquaryBleClient, client: Any, ui: CliUI, timeout_sec: float = 12.0
) -> dict[str, Any]:
    deadline = time.monotonic() + timeout_sec
    last_st: dict[str, Any] = {}
    with ui.spinner("Waiting for Wi-Fi association..."):
        while time.monotonic() < deadline:
            await asyncio.sleep(1.5)
            pl = await cli.send_command(client, bytes([CMD_GET_STATUS]))
            last_st = decode_status_payload(pl)
            if last_st["wifi_state"] in {"CONNECTED", "FAILED", "OFF"}:
                break
    return last_st


# ---------------------------------------------------------------------------
# Interactive Session
# ---------------------------------------------------------------------------


async def run_interactive(
    cli: ReliquaryBleClient, profiles: ProfileStore, args: argparse.Namespace, ui: CliUI
) -> None:
    BleakClient, _ = ReliquaryBleClient._require_bleak()

    while True:
        with ui.spinner("Scanning for nearby aio-reliquary boards..."):
            entries = await cli.discover_devices(timeout=4.5)
        public_rows = [
            {k: v for k, v in e.items() if k != "device"} for e in entries
        ]
        ui.show_scan(public_rows)

        if not entries:
            if not ui.confirm("Rescan for devices?", default=True):
                return
            continue

        chosen: dict[str, Any]
        if cli.address:
            matches = [e for e in entries if e["address"].lower() == cli.address.lower()]
            chosen = matches[0] if matches else entries[0]
        elif cli.device_filter:
            matches = [e for e in entries if cli.device_filter.lower() in e["name"].lower()]
            chosen = matches[0] if matches else entries[0]
        elif len(entries) == 1:
            chosen = entries[0]
            ui.info(f"Auto-selected {chosen['name']} ({chosen['address']})")
        else:
            pick = ui.ask(f"Select device [1-{len(entries)}] (or 'r' rescan / 'q' quit)", default="1").lower()
            if pick == "q":
                return
            if pick == "r":
                continue
            idx = int(pick) - 1
            if not (0 <= idx < len(entries)):
                ui.warn("Selection out of range.")
                continue
            chosen = entries[idx]

        switch_requested = False
        with ui.spinner(f"Connecting to {chosen['name']}..."):
            client = BleakClient(chosen["device"])
            await client.__aenter__()

        try:
            info = await cli.read_info(client)
            dev_name = info.get("name", chosen["name"])

            authed_sn: str | None = None
            candidate_sn = args.sn or os.environ.get("RELIQUARY_SN") or profiles.get_sn(dev_name, chosen["address"])
            for attempt in range(3):
                if not candidate_sn or attempt > 0:
                    candidate_sn = ui.ask(f"Enter SN for {dev_name} (Settings -> About)")
                try:
                    authed_sn = await cli.authenticate(client, candidate_sn)
                    break
                except (RuntimeError, ValueError) as exc:
                    ui.error(str(exc))
                    candidate_sn = None
            if not authed_sn:
                ui.error("Authentication failed after 3 attempts.")
                return

            if profiles.get_sn(dev_name, chosen["address"]) != authed_sn:
                if ui.confirm(f"Save SN {authed_sn} for {dev_name} locally?", default=True):
                    profiles.remember(dev_name, chosen["address"], authed_sn)
                    ui.success(f"Saved profile to {profiles.path}")

            while True:
                st = decode_status_payload(await cli.send_command(client, bytes([CMD_GET_STATUS])))
                ui.show_status(st, info)

                menu_txt = (
                    "  [1] Refresh Status          [6] Rosmontis Pet & Pat\n"
                    "  [2] Configure Wi-Fi         [7] Scan Nearby Pet Beacons\n"
                    "  [3] Clear Wi-Fi Creds       [8] Personal Card & Mood\n"
                    "  [4] Calibrate Clock & TZ    [9] Forget SN / Switch Device\n"
                    "  [5] Manage TOTP 2FA Vault   [0] Disconnect & Exit"
                )
                print("\n" + menu_txt)
                choice = ui.ask("Choose action", default="1").strip()

                if choice == "0" or choice.lower() == "q":
                    return
                elif choice == "1":
                    continue
                elif choice == "2":
                    ssid = ui.ask("Wi-Fi SSID", default=st["ssid"] or None)
                    pw = ui.ask("Wi-Fi Password (blank for open network)", secret=True)
                    await cli.send_command(client, encode_wifi_cmd(ssid, pw, True, True))
                    ui.success(f"Credentials sent for '{ssid}'.")
                    after = await wait_wifi_connected(cli, client, ui)
                    if after.get("wifi_state") == "CONNECTED":
                        ui.success(f"Connected! IP={after['ip']} RSSI={after['rssi']} dBm")
                    else:
                        ui.warn(f"Current Wi-Fi state: {after.get('wifi_state', '?')} (may still be associating)")
                elif choice == "3":
                    if ui.confirm("Erase saved Wi-Fi SSID & password on device?", default=False):
                        await cli.send_command(client, bytes([CMD_WIFI_CLEAR]))
                        ui.success("Wi-Fi credentials cleared.")
                elif choice == "4":
                    default_tz = int(round(time.localtime().tm_gmtoff / 3600.0))
                    tz_in = int(ui.ask("UTC Offset (-12..+14)", default=str(default_tz)))
                    dst = ui.confirm("Enable +1h Daylight Saving (DST)?", default=bool(st["dst_enabled"]))
                    do_ntp = ui.confirm("Trigger NTP sync (requires Wi-Fi)?", default=(st["wifi_state"] == "CONNECTED"))
                    pkt = encode_sync_time_cmd(
                        int(time.time()), tz_offset_h=tz_in, dst_enabled=dst,
                        set_epoch=True, set_tz=True, trigger_ntp=do_ntp,
                    )
                    await cli.send_command(client, pkt)
                    ui.success(f"Calibrated clock & timezone (UTC{tz_in:+d}, DST={dst}).")
                elif choice == "5":
                    pl = await cli.send_command(client, bytes([CMD_TOTP_LIST]))
                    items = decode_totp_list_payload(pl)
                    ui.show_totp_list(items)
                    sub_act = ui.ask("Vault: [a]dd manual, [u]ri otpauth://, [d]elete slot, [c]lear all, [Enter] back", default="")
                    sub_act = sub_act.strip().lower()
                    if sub_act == "u":
                        uri = ui.ask("Paste otpauth://totp/... URI")
                        parsed = parse_otpauth_uri(uri)
                        pkt = encode_totp_upsert_cmd(
                            parsed["issuer"], parsed["account"], parsed["secret"],
                            parsed["digits"], parsed["step"],
                        )
                        rpl = await cli.send_command(client, pkt)
                        ui.success(f"Saved '{parsed['issuer']}' (vault count={rpl[0] if rpl else '?'}).")
                    elif sub_act == "a":
                        iss = ui.ask("Issuer (e.g. GitHub)")
                        acc = ui.ask("Account (e.g. user@example.com)")
                        sec = ui.ask("Base32 Secret", secret=True)
                        digits = int(ui.ask("Digits", default="6"))
                        rpl = await cli.send_command(client, encode_totp_upsert_cmd(iss, acc, sec, digits, 30))
                        ui.success(f"Saved '{iss}' (vault count={rpl[0] if rpl else '?'}).")
                    elif sub_act == "d":
                        idx_d = int(ui.ask("Slot index to delete"))
                        rpl = await cli.send_command(client, encode_totp_delete_cmd(idx_d))
                        ui.success(f"Deleted slot {idx_d} (vault count={rpl[0] if rpl else '?'}).")
                    elif sub_act == "c":
                        if ui.confirm("Delete ALL stored 2FA secrets on device?", default=False):
                            await cli.send_command(client, encode_totp_delete_cmd(0xFF))
                            ui.success("Cleared all TOTP secrets.")
                elif choice == "6":
                    pat = ui.confirm("Pat Rosmontis when pinging?", default=True)
                    pl = await cli.send_command(client, encode_pet_ping_cmd(pat))
                    ui.show_pet(pl)
                elif choice == "7":
                    with ui.spinner("Scanning nearby Pet Beacons..."):
                        near = await cli.discover_devices(timeout=3.5)
                    ui.show_scan([{k: v for k, v in e.items() if k != "device"} for e in near])
                elif choice == "8":
                    cur = decode_profile_payload(await cli.send_command(client, bytes([CMD_GET_PROFILE])))
                    ui.show_user_profile(cur)
                    if ui.confirm("Edit Personal Card or Mood on device?", default=False):
                        new_name = ui.ask("Owner Name", default=cur["name"])
                        new_title = ui.ask("Title / Org", default=cur["title"])
                        new_contact = ui.ask("Contact / Handle", default=cur["contact"])
                        mood_idx = int(ui.ask(f"Mood (0..{len(MOOD_NAMES) - 1}: {', '.join(f'{i}={n}' for i, n in enumerate(MOOD_NAMES))})", default=str(cur["mood_id"])))
                        new_note = ui.ask("Custom Mood Note (blank for preset tagline)", default=cur["mood_note"])
                        style_idx = int(ui.ask("Home3 Layout (0=Split, 1=Card, 2=Pet)", default=str(cur["home3_style"])))
                        show_c = ui.confirm("Show Contact instead of Mood Note on Home3?", default=bool(cur["show_contact"]))
                        pkt = encode_set_profile_cmd(
                            name=new_name,
                            title=new_title,
                            contact=new_contact,
                            mood_id=mood_idx,
                            mood_note=new_note,
                            home3_style=style_idx,
                            show_contact=show_c,
                        )
                        updated = decode_profile_payload(await cli.send_command(client, pkt))
                        ui.show_user_profile(updated)
                        ui.success("Saved personal card & mood to user_nvs.")
                elif choice == "9":
                    if ui.confirm(f"Forget saved SN for {dev_name}?", default=False):
                        profiles.forget(dev_name)
                    switch_requested = True
                    break
        finally:
            await client.__aexit__(None, None, None)

        if not switch_requested:
            break


# ---------------------------------------------------------------------------
# Scriptable CLI Subcommands
# ---------------------------------------------------------------------------


async def run_cli(args: argparse.Namespace) -> None:
    ui = CliUI(json_mode=args.json)
    profiles = ProfileStore()
    device_filter = args.device or os.environ.get("RELIQUARY_DEVICE")
    cli = ReliquaryBleClient(device_filter=device_filter, address=args.addr)

    if args.cmd == "profile" and args.action in {"show", "forget"}:
        if args.action == "show":
            data = profiles.load()
            if args.json:
                print(json.dumps(data, indent=2))
            else:
                ui.info(f"Profile file: {profiles.path}")
                for k, v in data["devices"].items():
                    mark = "*" if k == data.get("last_device") else " "
                    print(f" {mark} {k:14s}  sn={v.get('sn')}  addr={v.get('address')}")
                if not data["devices"]:
                    ui.warn("No saved device profiles yet.")
        elif args.action == "forget":
            profiles.forget(args.target)
            ui.success("Cleared saved profile(s).")
        return

    if args.cmd is None or args.cmd in {"interactive", "ui"}:
        await run_interactive(cli, profiles, args, ui)
        return

    if args.cmd == "scan":
        with ui.spinner("Scanning for aio-reliquary BLE devices..."):
            entries = await cli.discover_devices(timeout=5.0)
        ui.show_scan([{k: v for k, v in e.items() if k != "device"} for e in entries])
        return

    if args.sn and args.cmd != "info":
        args.sn = normalize_sn(args.sn)
    if args.cmd == "totp-add" and args.uri:
        _ = parse_otpauth_uri(args.uri)

    BleakClient, _ = ReliquaryBleClient._require_bleak()
    with ui.spinner("Searching for target board..."):
        dev = await cli.find_target()

    async with BleakClient(dev) as client:
        info = await cli.read_info(client)
        if args.cmd == "info":
            if ui.json_mode:
                print(json.dumps(info, indent=2))
            else:
                ui.success(f"Connected to {info.get('name', '?')} (FW v{info.get('fw', '?')}, proto {info.get('proto', '?')})")
            return

        dev_name = info.get("name", dev.name)
        sn = resolve_sn_sync(args.sn, profiles, dev_name, dev.address, ui)
        await cli.authenticate(client, sn)
        profiles.remember(dev_name or dev.address, dev.address, sn)

        if args.cmd == "status":
            pl = await cli.send_command(client, bytes([CMD_GET_STATUS]))
            ui.show_status(decode_status_payload(pl), info)
        elif args.cmd == "wifi":
            ssid = args.ssid or ui.ask("Wi-Fi SSID")
            password = args.password
            if password is None:
                password = ui.ask("Wi-Fi Password (blank for open)", secret=True) if sys.stdin.isatty() else ""
            pkt = encode_wifi_cmd(ssid, password, not args.no_connect, True)
            await cli.send_command(client, pkt)
            ui.success(f"Wi-Fi credentials sent for SSID '{ssid}'.")
            if args.wait and not args.no_connect:
                st = await wait_wifi_connected(cli, client, ui)
                ui.show_status(st, info)
        elif args.cmd == "wifi-clear":
            await cli.send_command(client, bytes([CMD_WIFI_CLEAR]))
            ui.success("Cleared saved Wi-Fi credentials on device.")
        elif args.cmd == "time":
            tz = args.utc_offset
            if tz is None:
                tz = int(round(time.localtime().tm_gmtoff / 3600.0))
            pkt = encode_sync_time_cmd(
                int(time.time()),
                tz_offset_h=tz,
                dst_enabled=args.dst,
                set_epoch=True,
                set_tz=True,
                trigger_ntp=args.ntp,
            )
            await cli.send_command(client, pkt)
            ui.success(f"Synced epoch & timezone (UTC{tz:+d}, DST={args.dst}, ntp={args.ntp}).")
        elif args.cmd == "totp-add":
            if args.uri:
                parsed = parse_otpauth_uri(args.uri)
                issuer, account, secret = parsed["issuer"], parsed["account"], parsed["secret"]
                digits, step = parsed["digits"], parsed["step"]
            else:
                issuer = args.issuer or ui.ask("Issuer (e.g. GitHub)")
                account = args.account or ui.ask("Account (e.g. user@example.com)")
                secret = args.secret or ui.ask("Base32 Secret", secret=True)
                digits, step = args.digits, args.step
            pkt = encode_totp_upsert_cmd(issuer, account, secret, digits, step)
            pl = await cli.send_command(client, pkt)
            cnt = pl[0] if pl else "?"
            ui.success(f"Saved TOTP account '{issuer}' (vault count={cnt}).")
        elif args.cmd == "totp-list":
            pl = await cli.send_command(client, bytes([CMD_TOTP_LIST]))
            ui.show_totp_list(decode_totp_list_payload(pl))
        elif args.cmd == "totp-del":
            pl = await cli.send_command(client, encode_totp_delete_cmd(args.index))
            cnt = pl[0] if pl else "?"
            ui.success(f"Deleted TOTP index {args.index} (vault count={cnt}).")
        elif args.cmd == "pet":
            pl = await cli.send_command(client, encode_pet_ping_cmd(not args.no_pat))
            ui.show_pet(pl)
        elif args.cmd == "profile":
            if args.action == "get":
                pl = await cli.send_command(client, bytes([CMD_GET_PROFILE]))
                ui.show_user_profile(decode_profile_payload(pl))
            elif args.action == "set":
                show_c: bool | None = None
                if args.show_contact is not None:
                    show_c = bool(args.show_contact)
                pkt = encode_set_profile_cmd(
                    name=args.name,
                    title=args.title,
                    contact=args.contact,
                    mood_id=args.mood,
                    mood_note=args.note,
                    home3_style=args.style,
                    show_contact=show_c,
                )
                pl = await cli.send_command(client, pkt)
                ui.show_user_profile(decode_profile_payload(pl))


def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(
        description="aio-reliquary BLE Companion CLI (run with no subcommand for interactive dashboard)",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=(
            "examples:\n"
            "  python3 host/reliquary_bt.py                     # Launch interactive dashboard\n"
            "  python3 host/reliquary_bt.py scan                # Discover nearby Reliq-* units\n"
            "  python3 host/reliquary_bt.py wifi --wait         # Prompt SSID/password & wait IP\n"
            "  python3 host/reliquary_bt.py time --ntp          # Sync local time + TZ + NTP\n"
            "  python3 host/reliquary_bt.py totp-add --uri 'otpauth://totp/...'\n"
        ),
    )
    ap.add_argument("--sn", help="Hardware Serial Number (e.g. AR-4C11AE325104; or set RELIQUARY_SN)")
    ap.add_argument("--device", help="BLE name filter (e.g. Reliq-5104; or set RELIQUARY_DEVICE)")
    ap.add_argument("--addr", help="BLE MAC/UUID address")
    ap.add_argument("--json", action="store_true", help="Emit machine-readable JSON output")
    ap.add_argument("--debug", action="store_true", help="Show full tracebacks on errors")

    sub = ap.add_subparsers(dest="cmd", required=False)
    sub.add_parser("interactive", aliases=["ui"], help="Interactive guided dashboard (default)")
    sub.add_parser("scan", help="Scan for nearby aio-reliquary devices & Pet Beacons")
    sub.add_parser("info", help="Read public device JSON info (no SN needed)")
    sub.add_parser("status", help="Show device Wi-Fi, clock/NTP, battery, heap & pet status")

    w = sub.add_parser("wifi", help="Provision Wi-Fi SSID & password over BLE")
    w.add_argument("--ssid", help="Wi-Fi SSID (prompts interactively if omitted)")
    w.add_argument("--password", default=None, help="Wi-Fi password (prompts hidden if omitted on TTY)")
    w.add_argument("--no-connect", action="store_true")
    w.add_argument("--wait", action="store_true", help="Poll device until Wi-Fi connects or fails")

    sub.add_parser("wifi-clear", help="Erase saved Wi-Fi credentials")

    tm = sub.add_parser("time", help="Calibrate RTC epoch, UTC+/- timezone, and optional NTP")
    tm.add_argument("--utc-offset", type=int, default=None, help="Whole hour offset (-12..+14)")
    tm.add_argument("--dst", action="store_true", help="Enable +1h Daylight Saving")
    tm.add_argument("--ntp", action="store_true", help="Also trigger SNTP sync if Wi-Fi online")

    ta = sub.add_parser("totp-add", help="Store a 2FA secret via otpauth:// URI or Base32 fields")
    ta.add_argument("--uri", help="Standard otpauth://totp/... URI")
    ta.add_argument("--issuer")
    ta.add_argument("--account")
    ta.add_argument("--secret", help="RFC 4648 Base32 secret")
    ta.add_argument("--digits", type=int, default=6)
    ta.add_argument("--step", type=int, default=30)

    sub.add_parser("totp-list", help="List TOTP issuers/accounts stored in user_nvs")

    td = sub.add_parser("totp-del", help="Delete TOTP slot index (255 clears all)")
    td.add_argument("index", type=int)

    pt = sub.add_parser("pet", help="Ping / greet Rosmontis over BLE")
    pt.add_argument("--no-pat", action="store_true")

    pr = sub.add_parser("profile", help="Manage local SN cache or get/set device personal info & mood")
    pr.add_argument("action", choices=["show", "forget", "get", "set"])
    pr.add_argument("target", nargs="?", default=None, help="Optional device name to forget (for 'forget')")
    pr.add_argument("--name", help="Owner display name (for 'set')")
    pr.add_argument("--title", help="Owner title / affiliation (for 'set')")
    pr.add_argument("--contact", help="Contact / handle (for 'set')")
    pr.add_argument("--mood", type=int, help=f"Mood ID 0..{len(MOOD_NAMES) - 1} (for 'set')")
    pr.add_argument("--note", help="Custom mood note (for 'set')")
    pr.add_argument("--style", type=int, help="Home Page 3 style: 0=Split, 1=Card, 2=Pet (for 'set')")
    pr.add_argument("--show-contact", type=int, choices=[0, 1], help="Show contact (1) or mood note (0) on Home3")
    return ap


def main() -> None:
    args = build_parser().parse_args()
    ui = CliUI(json_mode=args.json)
    try:
        asyncio.run(run_cli(args))
    except KeyboardInterrupt:
        print()
        sys.exit(130)
    except Exception as exc:
        if args.debug:
            raise
        ui.error(str(exc))
        sys.exit(1)


if __name__ == "__main__":
    main()
