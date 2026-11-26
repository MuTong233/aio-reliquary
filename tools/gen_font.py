#!/usr/bin/env python3
"""Rasterize a TrueType/TTC font into a 4bpp PLAIN LVGL 9.6.0 C font file."""

from __future__ import annotations

import argparse
import re
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

EXTRA_CODEPOINTS = [
    0x00B0,  # °
    0x00B1,  # ±
    0x00B7,  # ·
    0x00D7,  # ×
    0x2013,  # –
    0x2014,  # —
    0x2022,  # •
    0x2026,  # …
    0x2192,  # →
    0x25B6,  # ▶
    0x25C6,  # ◆
    0x25CF,  # ●
    0x2605,  # ★
    0x266A,  # ♪
]

STRING_LITERAL_RE = re.compile(r'"((?:\\.|[^"\\])*)"')


def pack_4bpp(pixels: list[int]) -> bytes:
    out = bytearray()
    for i in range(0, len(pixels), 2):
        hi = pixels[i] & 0x0F
        lo = (pixels[i + 1] & 0x0F) if (i + 1) < len(pixels) else 0
        out.append((hi << 4) | lo)
    return bytes(out)


def unpack_4bpp(data: bytes, count: int) -> list[int]:
    pixels: list[int] = []
    for i in range(count):
        b = data[i // 2]
        pixels.append((b >> 4) & 0x0F if (i % 2 == 0) else (b & 0x0F))
    return pixels


def scan_c_string_chars(paths: list[Path]) -> set[int]:
    cps: set[int] = set()
    for path in paths:
        text = path.read_text(encoding="utf-8")
        for m in STRING_LITERAL_RE.finditer(text):
            raw = m.group(1)
            for ch in raw:
                cp = ord(ch)
                if cp >= 0x20 and not (0xE000 <= cp <= 0xF8FF):
                    cps.add(cp)
    return cps


def rasterize_glyph(font: ImageFont.FreeTypeFont, cp: int) -> dict:
    ch = chr(cp)
    adv_w = int(round(font.getlength(ch) * 16.0))
    bbox = font.getbbox(ch, anchor="ls")
    if ch.isspace() or bbox is None or bbox[2] <= bbox[0] or bbox[3] <= bbox[1]:
        return {
            "cp": cp,
            "adv_w": adv_w,
            "box_w": 0,
            "box_h": 0,
            "ofs_x": 0,
            "ofs_y": 0,
            "pixels": [],
            "packed": b"",
        }

    x0, y0, x1, y1 = bbox
    box_w = x1 - x0
    box_h = y1 - y0
    ofs_x = x0
    ofs_y = -y1

    img = Image.new("L", (box_w, box_h), 0)
    draw = ImageDraw.Draw(img)
    draw.text((-x0, -y0), ch, fill=255, font=font, anchor="ls")

    raw = list(img.get_flattened_data()) if hasattr(img, "get_flattened_data") else list(img.getdata())
    q_pixels = [(v * 15 + 127) // 255 for v in raw]
    packed = pack_4bpp(q_pixels)

    decoded = unpack_4bpp(packed, box_w * box_h)
    if decoded != q_pixels:
        raise AssertionError(f"4bpp verification mismatch for U+{cp:04X}")

    return {
        "cp": cp,
        "adv_w": adv_w,
        "box_w": box_w,
        "box_h": box_h,
        "ofs_x": ofs_x,
        "ofs_y": ofs_y,
        "pixels": q_pixels,
        "packed": packed,
    }


def measure_height(font: ImageFont.FreeTypeFont, ch: str, fallback: int) -> int:
    bbox = font.getbbox(ch, anchor="ls")
    if bbox is None or bbox[3] <= bbox[1]:
        return fallback
    return int(bbox[3] - bbox[1])


def chunk_sparse_codepoints(cps: list[int], max_span: int = 4096) -> list[list[int]]:
    if not cps:
        return []
    chunks: list[list[int]] = [[cps[0]]]
    for cp in cps[1:]:
        if (cp - chunks[-1][0]) > max_span:
            chunks.append([cp])
        else:
            chunks[-1].append(cp)
    return chunks


def generate_font(
    ttf: Path,
    size: int,
    index: int,
    weight: int | None,
    name: str,
    out_path: Path,
    chars: str | None = None,
    scan_files: list[Path] | None = None,
) -> None:
    font = ImageFont.truetype(str(ttf), size, index=index)
    if weight is not None:
        try:
            font.set_variation_by_axes([weight])
        except Exception:
            pass

    ascent, descent = font.getmetrics()
    line_height = int(ascent + descent)
    base_line = int(descent)
    cap_height = measure_height(font, "H", max(1, int(round(size * 0.72))))
    x_height = measure_height(font, "x", max(1, int(round(size * 0.52))))

    if chars is not None:
        all_cps = sorted({ord(c) for c in chars})
        if not all_cps:
            raise ValueError("--chars must contain at least one character")
        ascii_only_mode = False
    else:
        cp_set = set(range(0x20, 0x7F))
        cp_set.update(EXTRA_CODEPOINTS)
        if scan_files:
            cp_set.update(scan_c_string_chars(scan_files))
        ascii_cps = sorted(cp for cp in cp_set if 0x20 <= cp <= 0x7E)
        extra_cps = sorted(cp for cp in cp_set if cp > 0x7E)
        all_cps = ascii_cps + extra_cps
        ascii_only_mode = True

    glyphs = [rasterize_glyph(font, cp) for cp in all_cps]

    for g in glyphs:
        if not chr(g["cp"]).isspace():
            if g["box_w"] == 0 or g["box_h"] == 0 or not any(g["pixels"]):
                raise AssertionError(f"Expected non-empty glyph for U+{g['cp']:04X} ({chr(g['cp'])})")

    bitmap_bytes = bytearray()
    glyph_entries: list[dict] = []
    for g in glyphs:
        idx = len(bitmap_bytes)
        bitmap_bytes.extend(g["packed"])
        glyph_entries.append({**g, "bitmap_index": idx})

    for g in glyph_entries:
        count = g["box_w"] * g["box_h"]
        n_bytes = (count + 1) // 2
        slice_bytes = bytes(bitmap_bytes[g["bitmap_index"] : g["bitmap_index"] + n_bytes])
        if unpack_4bpp(slice_bytes, count) != g["pixels"]:
            raise AssertionError(f"Combined bitmap mismatch for U+{g['cp']:04X}")

    lines: list[str] = []
    lines.append(f"/* Generated by tools/gen_font.py from {ttf.name} (index={index}), size={size} */")
    lines.append('#include "lvgl.h"')
    lines.append("")
    lines.append("static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {")
    for g in glyph_entries:
        ch_disp = chr(g["cp"]).replace("*/", "* /")
        lines.append(f"    /* U+{g['cp']:04X} '{ch_disp}' */")
        packed = g["packed"]
        for off in range(0, len(packed), 16):
            chunk = ", ".join(f"0x{b:02x}" for b in packed[off : off + 16])
            lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")
    lines.append("static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {")
    lines.append("    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0},")
    for g in glyph_entries:
        lines.append(
            f"    {{.bitmap_index = {g['bitmap_index']}, .adv_w = {g['adv_w']}, "
            f".box_w = {g['box_w']}, .box_h = {g['box_h']}, "
            f".ofs_x = {g['ofs_x']}, .ofs_y = {g['ofs_y']}}}, /* U+{g['cp']:04X} */"
        )
    lines.append("};")
    lines.append("")

    cmap_blocks: list[str] = []
    if not ascii_only_mode:
        chunks = chunk_sparse_codepoints(all_cps)
        gid = 1
        for ci, chunk in enumerate(chunks):
            cp_start = chunk[0]
            cp_range_len = chunk[-1] - cp_start + 1
            offsets = ", ".join(str(cp - cp_start) for cp in chunk)
            lines.append(f"static const uint16_t unicode_list_{ci}[] = {{{offsets}}};")
            cmap_blocks.append(
                "    {\n"
                f"        .range_start = 0x{cp_start:04x}, .range_length = {cp_range_len}, .glyph_id_start = {gid},\n"
                f"        .unicode_list = unicode_list_{ci}, .glyph_id_ofs_list = NULL, .list_length = {len(chunk)},\n"
                "        .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY,\n"
                "    },"
            )
            gid += len(chunk)
        cmap_num = len(chunks)
    else:
        cmap_blocks.append(
            "    {\n"
            "        .range_start = 0x20, .range_length = 95, .glyph_id_start = 1,\n"
            "        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0,\n"
            "        .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY,\n"
            "    },"
        )
        chunks = chunk_sparse_codepoints(extra_cps)
        gid = 96
        for ci, chunk in enumerate(chunks, start=1):
            cp_start = chunk[0]
            cp_range_len = chunk[-1] - cp_start + 1
            offsets = ", ".join(str(cp - cp_start) for cp in chunk)
            lines.append(f"static const uint16_t unicode_list_{ci}[] = {{{offsets}}};")
            cmap_blocks.append(
                "    {\n"
                f"        .range_start = 0x{cp_start:04x}, .range_length = {cp_range_len}, .glyph_id_start = {gid},\n"
                f"        .unicode_list = unicode_list_{ci}, .glyph_id_ofs_list = NULL, .list_length = {len(chunk)},\n"
                "        .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY,\n"
                "    },"
            )
            gid += len(chunk)
        cmap_num = 1 + len(chunks)

    lines.append("")
    lines.append("static const lv_font_fmt_txt_cmap_t cmaps[] = {")
    lines.extend(cmap_blocks)
    lines.append("};")
    lines.append("")
    lines.append("static lv_font_fmt_txt_dsc_t font_dsc = {")
    lines.append("    .glyph_bitmap = glyph_bitmap,")
    lines.append("    .glyph_dsc = glyph_dsc,")
    lines.append("    .cmaps = cmaps,")
    lines.append("    .kern_dsc = NULL,")
    lines.append("    .kern_scale = 0,")
    lines.append(f"    .cmap_num = {cmap_num},")
    lines.append("    .bpp = 4,")
    lines.append("    .kern_classes = 0,")
    lines.append("    .bitmap_format = 0,")
    lines.append("};")
    lines.append("")
    lines.append(f"const lv_font_t {name} = {{")
    lines.append("    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,")
    lines.append("    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,")
    lines.append(f"    .line_height = {line_height},")
    lines.append(f"    .base_line = {base_line},")
    lines.append("#if LV_VERSION_CHECK(9, 6, 0) || LVGL_VERSION_MAJOR >= 10")
    lines.append(f"    .cap_height = {cap_height},")
    lines.append(f"    .x_height = {x_height},")
    lines.append("#endif")
    lines.append("    .subpx = LV_FONT_SUBPX_NONE,")
    lines.append("    .underline_position = -1,")
    lines.append("    .underline_thickness = 1,")
    lines.append("#if LV_VERSION_CHECK(9, 3, 0)")
    lines.append("    .static_bitmap = 1,")
    lines.append("#endif")
    lines.append("    .dsc = &font_dsc,")
    lines.append("    .fallback = NULL,")
    lines.append("    .user_data = NULL,")
    lines.append("};")
    lines.append("")

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text("\n".join(lines), encoding="utf-8")
    print(
        f"Generated {out_path} ({len(glyph_entries)} glyphs, "
        f"{len(bitmap_bytes)} bitmap bytes, {cmap_num} cmaps, line_h={line_height}, base={base_line})"
    )


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ttf", required=True, type=Path)
    ap.add_argument("--size", required=True, type=int)
    ap.add_argument("--index", type=int, default=0)
    ap.add_argument("--weight", type=int, default=None)
    ap.add_argument("--name", required=True)
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--chars", default=None)
    ap.add_argument("--scan-files", nargs="*", type=Path, default=None)
    args = ap.parse_args()
    generate_font(
        args.ttf,
        args.size,
        args.index,
        args.weight,
        args.name,
        args.out,
        args.chars,
        args.scan_files,
    )


if __name__ == "__main__":
    main()
