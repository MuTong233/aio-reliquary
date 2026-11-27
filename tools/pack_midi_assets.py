#!/usr/bin/env python3
"""Pack Piano1 wavetable from Casio CTK-230.sf2 and MIDI files from assets/midi/ into C sources."""

from __future__ import annotations

import argparse
import math
import struct
from pathlib import Path

OUTPUT_SAMPLE_HZ = 22050
ENV_STEP_SAMPLES = 16


def read_vlq(data: bytes, pos: int) -> tuple[int, int]:
    val = 0
    while pos < len(data):
        b = data[pos]
        pos += 1
        val = (val << 7) | (b & 0x7F)
        if not (b & 0x80):
            return val, pos
    raise ValueError("Truncated VLQ in MIDI stream")


def parse_midi_stats(data: bytes) -> tuple[int, int]:
    if len(data) < 14 or data[:4] != b"MThd":
        raise ValueError("Invalid MThd header")
    hdr_len, fmt, ntrk, div = struct.unpack(">IHHH", data[4:14])
    if fmt not in (0, 1) or (div & 0x8000):
        raise ValueError(f"Unsupported MIDI format/division: fmt={fmt} div={div:#x}")

    pos = 8 + hdr_len
    tracks: list[bytes] = []
    for _ in range(ntrk):
        if pos + 8 > len(data) or data[pos : pos + 4] != b"MTrk":
            raise ValueError("Invalid MTrk chunk")
        tlen = struct.unpack(">I", data[pos + 4 : pos + 8])[0]
        pos += 8
        tracks.append(data[pos : pos + tlen])
        pos += tlen

    # Merge-walk all tracks to get exact tempo-integrated duration and note count.
    class Cursor:
        def __init__(self, buf: bytes) -> None:
            self.buf = buf
            self.pos = 0
            self.running = 0
            self.ended = False
            self.next_tick = 0
            self._advance_delta()

        def _advance_delta(self) -> None:
            if self.pos >= len(self.buf):
                self.ended = True
                return
            d, self.pos = read_vlq(self.buf, self.pos)
            self.next_tick += d

    cursors = [Cursor(t) for t in tracks]
    tempos: list[tuple[int, int]] = []
    max_tick = 0
    note_count = 0

    while True:
        best: Cursor | None = None
        for c in cursors:
            if not c.ended and (best is None or c.next_tick < best.next_tick):
                best = c
        if best is None:
            break

        tick = best.next_tick
        if tick > max_tick:
            max_tick = tick
        if best.pos >= len(best.buf):
            best.ended = True
            continue

        status = best.buf[best.pos]
        if status & 0x80:
            best.pos += 1
            if status < 0xF0:
                best.running = status
        else:
            status = best.running

        if status == 0xFF:
            mtype = best.buf[best.pos]
            best.pos += 1
            mlen, best.pos = read_vlq(best.buf, best.pos)
            mdata = best.buf[best.pos : best.pos + mlen]
            best.pos += mlen
            if mtype == 0x51 and mlen == 3:
                us = (mdata[0] << 16) | (mdata[1] << 8) | mdata[2]
                if us > 0:
                    tempos.append((tick, us))
            elif mtype == 0x2F:
                best.ended = True
                continue
        elif status in (0xF0, 0xF7):
            slen, best.pos = read_vlq(best.buf, best.pos)
            best.pos += slen
        else:
            hi = status & 0xF0
            if hi in (0xC0, 0xD0):
                best.pos += 1
            else:
                d1 = best.buf[best.pos]
                d2 = best.buf[best.pos + 1]
                best.pos += 2
                if hi == 0x90 and d2 > 0:
                    note_count += 1
                _ = d1

        best._advance_delta()

    cur_tempo = 500000
    last_tick = 0
    total_us = 0.0
    for tt, us in tempos:
        if tt > last_tick:
            total_us += (tt - last_tick) * cur_tempo / div
            last_tick = tt
        cur_tempo = us
    if max_tick > last_tick:
        total_us += (max_tick - last_tick) * cur_tempo / div

    return int(round(total_us / 1000.0)), note_count


def parse_sf2_chunks(data: bytes) -> dict[bytes, bytes]:
    if data[:4] != b"RIFF" or data[8:12] != b"sfbk":
        raise ValueError("Invalid SF2 RIFF/sfbk header")
    chunks: dict[bytes, bytes] = {}

    def walk(start: int, end: int) -> None:
        p = start
        while p + 8 <= end:
            cid = data[p : p + 4]
            clen = struct.unpack("<I", data[p + 4 : p + 8])[0]
            p += 8
            if cid == b"LIST":
                walk(p + 4, p + clen)
            else:
                chunks[cid] = data[p : p + clen]
            p += clen + (clen & 1)

    walk(12, len(data))
    return chunks


def make_lowpass_kernel(num_taps: int = 33, cutoff_norm: float = 0.22) -> list[float]:
    assert num_taps % 2 == 1
    half = num_taps // 2
    coeffs: list[float] = []
    for i in range(num_taps):
        n = i - half
        if n == 0:
            sinc = 2.0 * cutoff_norm
        else:
            x = 2.0 * math.pi * cutoff_norm * n
            sinc = math.sin(x) / (math.pi * n)
        hann = 0.5 * (1.0 - math.cos(2.0 * math.pi * i / (num_taps - 1)))
        coeffs.append(sinc * hann)
    s = sum(coeffs)
    return [c / s for c in coeffs]


def decimate4_piano5(samples: list[int], loop_start: int, loop_end: int) -> tuple[list[int], int, int]:
    if loop_start % 4 != 0:
        raise ValueError(f"Expected piano5 loop_start % 4 == 0, got {loop_start}")
    loop_len = loop_end - loop_start
    kernel = make_lowpass_kernel(33, 0.22)
    half = len(kernel) // 2

    # Decimate attack (0..loop_start) by 4 with clamped boundary padding.
    attack_out: list[int] = []
    for idx in range(0, loop_start, 4):
        acc = 0.0
        for k, w in enumerate(kernel):
            src = idx + (k - half)
            if src < 0:
                src = 0
            elif src >= loop_end:
                src = loop_end - 1
            acc += samples[src] * w
        v = int(round(acc))
        attack_out.append(max(-32768, min(32767, v)))

    # Tile the 291-sample loop 4x (1164 samples), circular-filter, then decimate by 4 -> 291 samples at 48 kHz.
    loop_raw = samples[loop_start:loop_end]
    tiled = loop_raw * 4
    n_tiled = len(tiled)
    loop_out: list[int] = []
    for idx in range(0, n_tiled, 4):
        acc = 0.0
        for k, w in enumerate(kernel):
            src = (idx + (k - half)) % n_tiled
            acc += tiled[src] * w
        v = int(round(acc))
        loop_out.append(max(-32768, min(32767, v)))

    new_loop_start = len(attack_out)
    new_loop_end = new_loop_start + len(loop_out)
    out = attack_out + loop_out + [loop_out[0]]
    assert len(loop_out) == loop_len
    return out, new_loop_start, new_loop_end


def extract_piano1(sf2_path: Path) -> tuple[list[dict], list[int], list[int], list[int]]:
    raw = sf2_path.read_bytes()
    chunks = parse_sf2_chunks(raw)

    phdr = chunks[b"phdr"]
    pbag = chunks[b"pbag"]
    pgen = chunks[b"pgen"]
    inst = chunks[b"inst"]
    ibag = chunks[b"ibag"]
    igen = chunks[b"igen"]
    shdr = chunks[b"shdr"]
    smpl = chunks[b"smpl"]

    def get_phdr(idx: int) -> tuple[str, int, int, int]:
        off = idx * 38
        nm = phdr[off : off + 20].split(b"\x00", 1)[0].decode("ascii", "replace")
        pr, bk, pb = struct.unpack("<HHH", phdr[off + 20 : off + 26])
        return nm, bk, pr, pb

    piano_idx = None
    for i in range(len(phdr) // 38 - 1):
        nm, bk, pr, _ = get_phdr(i)
        if bk == 0 and pr == 0:
            piano_idx = i
            break
    if piano_idx is None:
        raise ValueError("Preset bank=0 prog=0 not found in SF2")

    _, _, _, pb0 = get_phdr(piano_idx)
    _, _, _, pb1 = get_phdr(piano_idx + 1)
    inst_idx = None
    for bi in range(pb0, pb1):
        g0 = struct.unpack("<H", pbag[bi * 4 : bi * 4 + 2])[0]
        g1 = struct.unpack("<H", pbag[(bi + 1) * 4 : (bi + 1) * 4 + 2])[0]
        for g in range(g0, g1):
            op, val = struct.unpack("<Hh", pgen[g * 4 : g * 4 + 4])
            if op == 41:
                inst_idx = val
    if inst_idx is None:
        raise ValueError("Instrument generator missing in Piano1")

    ib0 = struct.unpack("<H", inst[inst_idx * 22 + 20 : inst_idx * 22 + 22])[0]
    ib1 = struct.unpack("<H", inst[(inst_idx + 1) * 22 + 20 : (inst_idx + 1) * 22 + 22])[0]

    global_gens: dict[int, int] = {}
    zones: list[dict] = []

    for j in range(ib0, ib1):
        ig0 = struct.unpack("<H", ibag[j * 4 : j * 4 + 2])[0]
        ig1 = struct.unpack("<H", ibag[(j + 1) * 4 : (j + 1) * 4 + 2])[0]
        zgens = [struct.unpack("<Hh", igen[g * 4 : g * 4 + 4]) for g in range(ig0, ig1)]
        zdict = dict(global_gens)
        for op, val in zgens:
            zdict[op] = val

        if 53 not in zdict:
            if j == ib0:
                global_gens = {op: val for op, val in zgens}
            continue

        sid = zdict[53]
        soff = sid * 46
        sname = shdr[soff : soff + 20].split(b"\x00", 1)[0].decode("ascii", "replace")
        st, en, lst, len_, sr, opitch, corr, _, _ = struct.unpack("<IIIIIBbHH", shdr[soff + 20 : soff + 46])
        loop_start = lst - st
        loop_end = len_ - st

        # Read up to loop_end as int16 PCM
        n_pcm = loop_end
        pcm = list(struct.unpack(f"<{n_pcm}h", smpl[st * 2 : (st + n_pcm) * 2]))
        if sr == 192000:
            pcm, loop_start, loop_end = decimate4_piano5(pcm, loop_start, loop_end)
            sr = 48000
        else:
            pcm.append(pcm[loop_start])

        kr_raw = zdict.get(43, 0x7F00) & 0xFFFF
        key_lo = kr_raw & 0xFF
        key_hi = (kr_raw >> 8) & 0xFF
        root_key = zdict.get(58, opitch)
        coarse_tune = zdict.get(51, 0)
        fine_tune = zdict.get(52, 0)
        cents_offset = corr + fine_tune + coarse_tune * 100

        zones.append({
            "name": sname,
            "key_lo": key_lo,
            "key_hi": key_hi,
            "root_key": root_key,
            "cents_offset": cents_offset,
            "sr": sr,
            "loop_start": loop_start,
            "loop_end": loop_end,
            "pcm": pcm,
        })

    # Build 128-entry note lookup tables
    note_zone = [0] * 128
    note_inc_q16 = [0] * 128
    note_decay_q15 = [0] * 128

    for note in range(128):
        zi = len(zones) - 1
        for idx, z in enumerate(zones):
            if z["key_lo"] <= note <= z["key_hi"]:
                zi = idx
                break
        z = zones[zi]
        semitones = (note - z["root_key"]) + (z["cents_offset"] / 100.0)
        ratio = (2.0 ** (semitones / 12.0)) * (z["sr"] / float(OUTPUT_SAMPLE_HZ))
        inc_q16 = max(1, int(round(ratio * 65536.0)))

        # Musical acoustic-piano decay curve: ~7.5 s at note 24 -> ~1.9 s at note 108 (to -60 dB = 1/1000)
        t_clamp = max(21, min(108, note))
        decay_sec = 7.8 * (0.5 ** ((t_clamp - 21) / 42.0))
        steps = (decay_sec * OUTPUT_SAMPLE_HZ) / ENV_STEP_SAMPLES
        mul = math.exp(math.log(0.001) / steps)
        mul_q15 = max(1, min(32767, int(round(mul * 32768.0))))

        note_zone[note] = zi
        note_inc_q16[note] = inc_q16
        note_decay_q15[note] = mul_q15

    return zones, note_zone, note_inc_q16, note_decay_q15


def format_array_lines(vals: list[int], per_line: int, fmt: str) -> list[str]:
    lines: list[str] = []
    for i in range(0, len(vals), per_line):
        chunk = ", ".join(fmt.format(v) for v in vals[i : i + per_line])
        lines.append(f"    {chunk},")
    return lines


def write_piano_bank(
    out_dir: Path,
    zones: list[dict],
    note_zone: list[int],
    note_inc_q16: list[int],
    note_decay_q15: list[int],
) -> int:
    h_path = out_dir / "midi_piano_bank.h"
    c_path = out_dir / "midi_piano_bank.c"

    h_text = """#pragma once

#include <stdint.h>

#define MIDI_PIANO_ZONE_COUNT 6U
#define MIDI_PIANO_SAMPLE_HZ  22050U
#define MIDI_PIANO_ENV_STEP   16U

typedef struct {
    const int16_t *samples;
    uint32_t loop_start;
    uint32_t loop_end;
} midi_piano_zone_t;

extern const midi_piano_zone_t g_piano_zones[MIDI_PIANO_ZONE_COUNT];
extern const uint8_t g_piano_note_zone[128];
extern const uint32_t g_piano_note_inc_q16[128];
extern const uint16_t g_piano_note_decay_q15[128];
"""
    h_path.write_text(h_text, encoding="utf-8")

    c_lines: list[str] = [
        "/* Auto-generated by tools/pack_midi_assets.py from Casio CTK-230.sf2 (Piano1) */",
        '#include "midi_piano_bank.h"',
        "",
    ]

    total_bytes = 0
    for idx, z in enumerate(zones):
        pcm = z["pcm"]
        total_bytes += len(pcm) * 2
        c_lines.append(
            f"/* Zone {idx}: {z['name']} keys {z['key_lo']}..{z['key_hi']} "
            f"sr={z['sr']} loop=[{z['loop_start']},{z['loop_end']}) len={len(pcm)} */"
        )
        c_lines.append(f"static const int16_t s_zone_{idx}_pcm[{len(pcm)}] = {{")
        c_lines.extend(format_array_lines(pcm, 12, "{:6d}"))
        c_lines.append("};")
        c_lines.append("")

    c_lines.append("const midi_piano_zone_t g_piano_zones[MIDI_PIANO_ZONE_COUNT] = {")
    for idx, z in enumerate(zones):
        c_lines.append(
            f"    {{ .samples = s_zone_{idx}_pcm, .loop_start = {z['loop_start']}U, .loop_end = {z['loop_end']}U }},"
        )
    c_lines.append("};")
    c_lines.append("")

    c_lines.append("const uint8_t g_piano_note_zone[128] = {")
    c_lines.extend(format_array_lines(note_zone, 16, "{}"))
    c_lines.append("};")
    c_lines.append("")

    c_lines.append("const uint32_t g_piano_note_inc_q16[128] = {")
    c_lines.extend(format_array_lines(note_inc_q16, 8, "{}U"))
    c_lines.append("};")
    c_lines.append("")

    c_lines.append("const uint16_t g_piano_note_decay_q15[128] = {")
    c_lines.extend(format_array_lines(note_decay_q15, 12, "{}U"))
    c_lines.append("};")
    c_lines.append("")

    c_path.write_text("\n".join(c_lines), encoding="utf-8")
    return total_bytes


def write_midi_tracks(out_dir: Path, midi_dir: Path) -> int:
    midis = sorted(midi_dir.glob("*.mid"))
    if not midis:
        raise ValueError(f"No .mid files found in {midi_dir}")

    h_path = out_dir / "midi_tracks.h"
    c_path = out_dir / "midi_tracks.c"

    h_text = """#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *title;
    const uint8_t *data;
    uint32_t size;
    uint32_t duration_ms;
    uint16_t note_count;
} midi_track_info_t;

extern const midi_track_info_t g_midi_tracks[];
extern const size_t g_midi_track_count;
"""
    h_path.write_text(h_text, encoding="utf-8")

    c_lines: list[str] = [
        "/* Auto-generated by tools/pack_midi_assets.py from assets/midi/ */",
        '#include "midi_tracks.h"',
        "",
    ]

    entries: list[str] = []
    total_midi_bytes = 0
    for idx, path in enumerate(midis):
        blob = path.read_bytes()
        dur_ms, notes = parse_midi_stats(blob)
        total_midi_bytes += len(blob)
        c_lines.append(f"/* Track {idx}: {path.name} ({len(blob)} B, {dur_ms} ms, {notes} notes) */")
        c_lines.append(f"static const uint8_t s_midi_{idx}_data[{len(blob)}] = {{")
        c_lines.extend(format_array_lines(list(blob), 16, "0x{:02X}"))
        c_lines.append("};")
        c_lines.append("")
        escaped = path.stem.replace("\\", "\\\\").replace('"', '\\"')
        entries.append(
            f'    {{ .title = "{escaped}", .data = s_midi_{idx}_data, '
            f".size = {len(blob)}U, .duration_ms = {dur_ms}U, .note_count = {notes}U }},"
        )

    c_lines.append("const midi_track_info_t g_midi_tracks[] = {")
    c_lines.extend(entries)
    c_lines.append("};")
    c_lines.append("")
    c_lines.append("const size_t g_midi_track_count = sizeof(g_midi_tracks) / sizeof(g_midi_tracks[0]);")
    c_lines.append("")

    c_path.write_text("\n".join(c_lines), encoding="utf-8")
    return total_midi_bytes


def main() -> None:
    repo = Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser()
    ap.add_argument("--sf2", type=Path, default=repo / "assets/soundfont/Casio CTK-230.sf2")
    ap.add_argument("--midi-dir", type=Path, default=repo / "assets/midi")
    ap.add_argument("--out-dir", type=Path, default=repo / "main")
    args = ap.parse_args()

    zones, note_zone, note_inc_q16, note_decay_q15 = extract_piano1(args.sf2)
    pcm_bytes = write_piano_bank(args.out_dir, zones, note_zone, note_inc_q16, note_decay_q15)
    midi_bytes = write_midi_tracks(args.out_dir, args.midi_dir)
    print(f"Piano1 bank: {len(zones)} zones, {pcm_bytes} PCM bytes ({pcm_bytes / 1024:.1f} KiB)")
    print(f"MIDI tracks: {midi_bytes} bytes ({midi_bytes / 1024:.1f} KiB)")


if __name__ == "__main__":
    main()
