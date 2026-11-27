#!/usr/bin/env python3
"""Pre-render 391_rosmon Spine 3.8 animations and pack into RLE-I8 RGB565+A8 C tables."""

from __future__ import annotations

import argparse
import re
import subprocess
import tempfile
from pathlib import Path
from PIL import Image, ImageDraw

ANIMS = [
    ("Relax", 16, 250),
    ("Interact", 12, 100),
    ("Move", 12, 110),
    ("Sit", 10, 180),
    ("Sleep", 12, 240),
]

SPRITE_W = 96
SPRITE_H = 96


def rgb888_to_rgb565(r: int, g: int, b: int) -> int:
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def rle_encode_frame(indices: list[int]) -> bytes:
    """RLE-encode 8-bit palette indices:
      0x00, count (1..255)      : run of transparent index 0
      0x80 | (len-1), val       : run of non-zero val (len 1..128)
      0x01..0x7F (len 1..127)   : literal run of len indices
    """
    out = bytearray()
    n = len(indices)
    i = 0
    while i < n:
        v = indices[i]
        if v == 0:
            run = 1
            while i + run < n and run < 255 and indices[i + run] == 0:
                run += 1
            out.append(0x00)
            out.append(run)
            i += run
            continue

        run = 1
        while i + run < n and run < 128 and indices[i + run] == v:
            run += 1
        if run >= 3:
            out.append(0x80 | (run - 1))
            out.append(v)
            i += run
            continue

        lit_start = i
        lit_len = 0
        while i + lit_len < n and lit_len < 127:
            cur = indices[i + lit_len]
            if cur == 0:
                if (i + lit_len + 1 < n and indices[i + lit_len + 1] == 0) or lit_len > 0:
                    break
            # Check if a repeated run of >= 3 starts here
            if (
                i + lit_len + 2 < n
                and indices[i + lit_len + 1] == cur
                and indices[i + lit_len + 2] == cur
            ):
                break
            lit_len += 1

        if lit_len == 0:
            # Single isolated 0 or single run of 2
            out.append(0x01)
            out.append(indices[i])
            i += 1
        else:
            out.append(lit_len)
            out.extend(indices[lit_start : lit_start + lit_len])
            i += lit_len

    return bytes(out)


def rle_decode_check(rle: bytes, expected_len: int) -> list[int]:
    out: list[int] = []
    p = 0
    while p < len(rle):
        tag = rle[p]
        p += 1
        if tag == 0x00:
            cnt = rle[p]
            p += 1
            out.extend([0] * cnt)
        elif tag & 0x80:
            cnt = (tag & 0x7F) + 1
            val = rle[p]
            p += 1
            out.extend([val] * cnt)
        else:
            cnt = tag
            out.extend(rle[p : p + cnt])
            p += cnt
    assert len(out) == expected_len, f"Decoded len {len(out)} != {expected_len}"
    return out


def main() -> None:
    repo = Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--model-dir",
        type=Path,
        default=Path("/home/mutong233/Projects/Ark-Models/models/391_rosmon"),
    )
    ap.add_argument(
        "--spine-c",
        type=Path,
        default=Path("/home/mutong233/Projects/spine-runtimes/spine-c/spine-c"),
    )
    ap.add_argument("--out-dir", type=Path, default=repo / "main")
    ap.add_argument("--preview", type=Path, default=None)
    args = ap.parse_args()

    atlas_path = args.model_dir / "build_char_391_rosmon.atlas"
    skel_path = args.model_dir / "build_char_391_rosmon.skel"
    png_path = args.model_dir / "build_char_391_rosmon.png"

    atlas_img = Image.open(png_path).convert("RGBA")
    tex_w, tex_h = atlas_img.size

    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        raw_atlas = tmp_dir / "atlas.rgba"
        raw_atlas.write_bytes(atlas_img.tobytes())

        renderer_bin = tmp_dir / "spine_render"
        spine_srcs = sorted((args.spine_c / "src/spine").glob("*.c"))
        cmd_cc = [
            "gcc",
            "-O2",
            f"-I{args.spine_c / 'include'}",
            str(repo / "tools/spine_render.c"),
            *[str(s) for s in spine_srcs],
            "-lm",
            "-o",
            str(renderer_bin),
        ]
        subprocess.run(cmd_cc, check=True)

        # Inspect world bounds across animations
        insp = subprocess.run(
            [
                str(renderer_bin),
                str(atlas_path),
                str(skel_path),
                str(raw_atlas),
                str(tex_w),
                str(tex_h),
                "--inspect",
            ],
            check=True,
            capture_output=True,
            text=True,
        )
        print(insp.stdout.strip())

        bounds: dict[str, tuple[float, float, float, float]] = {}
        for line in insp.stdout.splitlines():
            m = re.match(
                r"\s*(\S+)\s+dur=[\d.]+s\s+x=\[([-\d.]+),\s*([-\d.]+)\]\s+y=\[([-\d.]+),\s*([-\d.]+)\]",
                line,
            )
            if m:
                bounds[m.group(1)] = tuple(float(m.group(i)) for i in range(2, 6))  # type: ignore

        needed = [name for name, _, _ in ANIMS]
        min_x = min(bounds[n][0] for n in needed)
        max_x = max(bounds[n][1] for n in needed)
        min_y = min(bounds[n][2] for n in needed)
        max_y = max(bounds[n][3] for n in needed)

        span = max(max_x - min_x, max_y - min_y)
        cw = ch = 448
        scale = 400.0 / span
        cx = (min_x + max_x) * 0.5
        cy = (min_y + max_y) * 0.5
        off_x = (cw * 0.5) - cx * scale
        off_y = (ch * 0.5) - cy * scale

        frames_dir = tmp_dir / "frames"
        frames_dir.mkdir()
        anim_specs = [f"{name}:{cnt}" for name, cnt, _ in ANIMS]
        subprocess.run(
            [
                str(renderer_bin),
                str(atlas_path),
                str(skel_path),
                str(raw_atlas),
                str(tex_w),
                str(tex_h),
                str(frames_dir),
                str(cw),
                str(ch),
                f"{scale:.6f}",
                f"{off_x:.3f}",
                f"{off_y:.3f}",
                *anim_specs,
            ],
            check=True,
        )

        # Load rendered supersampled frames and find tight global opaque bounding box
        raw_frames: dict[str, list[Image.Image]] = {}
        g_x0, g_y0, g_x1, g_y1 = cw, ch, 0, 0
        for name, cnt, _ in ANIMS:
            lst: list[Image.Image] = []
            for idx in range(cnt):
                fpath = frames_dir / f"{name}_{idx:02d}.rgba"
                im = Image.frombytes("RGBA", (cw, ch), fpath.read_bytes())
                bb = im.getbbox()
                if bb:
                    g_x0 = min(g_x0, bb[0])
                    g_y0 = min(g_y0, bb[1])
                    g_x1 = max(g_x1, bb[2])
                    g_y1 = max(g_y1, bb[3])
                lst.append(im)
            raw_frames[name] = lst

        # Square crop centered horizontally on global bbox, bottom-aligned with small pad
        bw = g_x1 - g_x0
        bh = g_y1 - g_y0
        side = max(bw, bh) + 16
        cx_px = (g_x0 + g_x1) // 2
        cy_px = (g_y0 + g_y1) // 2
        crop_x0 = cx_px - side // 2
        crop_y0 = cy_px - side // 2
        crop_box = (crop_x0, crop_y0, crop_x0 + side, crop_y0 + side)
        print(f"Global bbox=({g_x0},{g_y0},{g_x1},{g_y1}) -> square crop={crop_box} (side={side})")

        # Downscale all frames cleanly to 96x96 RGBA
        scaled_frames: list[tuple[str, int, Image.Image]] = []
        for name, cnt, _ in ANIMS:
            for idx in range(cnt):
                im = raw_frames[name][idx]
                sq = Image.new("RGBA", (side, side), (0, 0, 0, 0))
                # Paste overlapping region cleanly
                sx0 = max(0, crop_x0)
                sy0 = max(0, crop_y0)
                sx1 = min(cw, crop_x0 + side)
                sy1 = min(ch, crop_y0 + side)
                if sx1 > sx0 and sy1 > sy0:
                    sq.paste(im.crop((sx0, sy0, sx1, sy1)), (sx0 - crop_x0, sy0 - crop_y0))
                sm = sq.resize((SPRITE_W, SPRITE_H), Image.Resampling.LANCZOS)
                scaled_frames.append((name, idx, sm))

        # Save optional contact-sheet preview
        if args.preview:
            cols = max(cnt for _, cnt, _ in ANIMS)
            rows = len(ANIMS)
            pad = 8
            cell_w = SPRITE_W + 4
            cell_h = SPRITE_H + 18
            sheet_img = Image.new("RGBA", (cols * cell_w + pad * 2, rows * cell_h + pad * 2), (24, 30, 44, 255))
            draw = ImageDraw.Draw(sheet_img)
            f_cursor = 0
            for r, (name, cnt, _) in enumerate(ANIMS):
                for c in range(cnt):
                    _, _, im = scaled_frames[f_cursor]
                    f_cursor += 1
                    px = pad + c * cell_w
                    py = pad + r * cell_h + 14
                    bg = Image.new("RGBA", (SPRITE_W, SPRITE_H), (19, 26, 40, 255))
                    bg.alpha_composite(im)
                    sheet_img.paste(bg, (px, py))
                    if c == 0:
                        draw.text((px, pad + r * cell_h), f"{name} ({cnt})", fill=(94, 234, 212, 255))
            args.preview.parent.mkdir(parents=True, exist_ok=True)
            sheet_img.save(args.preview)
            print(f"Saved preview contact sheet to {args.preview}")

        # Build shared 255-color RGBA palette across all opaque/semi-transparent pixels (index 0 = transparent)
        non_zero_pixels: list[tuple[int, int, int, int]] = []
        for _, _, im in scaled_frames:
            for r, g, b, a in im.get_flattened_data():
                if a >= 12:
                    non_zero_pixels.append((r, g, b, a))

        # Pack non-zero pixels into a temporary square image for FASTOCTREE RGBA quantization
        n_nz = len(non_zero_pixels)
        q_side = int(n_nz ** 0.5) + 1
        q_img = Image.new("RGBA", (q_side, q_side), (0, 0, 0, 0))
        padded = non_zero_pixels + [(0, 0, 0, 0)] * (q_side * q_side - n_nz)
        q_img.putdata(padded)
        q_pal = q_img.quantize(colors=255, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
        raw_pal = q_pal.getpalette("RGBA")
        assert raw_pal is not None

        # Extract unique active RGBA tuples (indices 1..255)
        pal_entries: list[tuple[int, int, int, int]] = [(0, 0, 0, 0)]
        for k in range(255):
            rgba = (raw_pal[k * 4], raw_pal[k * 4 + 1], raw_pal[k * 4 + 2], raw_pal[k * 4 + 3])
            if rgba[3] >= 12:
                pal_entries.append(rgba)
        while len(pal_entries) < 256:
            pal_entries.append((0, 0, 0, 0))
        pal_entries = pal_entries[:256]

        # Build fast nearest-color cache for all RGBA pixels across our 62 frames
        pal_lookup: dict[tuple[int, int, int, int], int] = {}

        def map_pixel(px: tuple[int, int, int, int]) -> int:
            r, g, b, a = px
            if a < 12:
                return 0
            # Quantize lookup key slightly for fast mapping while staying exact on unique colors
            cached = pal_lookup.get(px)
            if cached is not None:
                return cached
            best_i = 1
            best_d = 10**12
            for idx in range(1, 256):
                pr, pg, pb, pa = pal_entries[idx]
                if pa < 12:
                    continue
                dr = r - pr
                dg = g - pg
                db = b - pb
                da = a - pa
                d = dr * dr + dg * dg + db * db + 2 * da * da
                if d < best_d:
                    best_d = d
                    best_i = idx
                    if d == 0:
                        break
            pal_lookup[px] = best_i
            return best_i

        # Encode all frames
        encoded_frames: list[tuple[str, int, bytes]] = []
        total_rle = 0
        for name, idx, im in scaled_frames:
            pxs = list(im.get_flattened_data())
            idxs = [map_pixel(px) for px in pxs]
            rle = rle_encode_frame(idxs)
            dec = rle_decode_check(rle, SPRITE_W * SPRITE_H)
            assert dec == idxs
            total_rle += len(rle)
            encoded_frames.append((name, idx, rle))

        print(f"Encoded {len(encoded_frames)} frames ({SPRITE_W}x{SPRITE_H}): {total_rle} RLE bytes ({total_rle / 1024:.1f} KiB)")

        # Write C header & source
        h_path = args.out_dir / "pet_rosmon_sprites.h"
        c_path = args.out_dir / "pet_rosmon_sprites.c"

        h_path.write_text(
            f"""#pragma once

#include <stdint.h>

#define PET_SPRITE_W          {SPRITE_W}U
#define PET_SPRITE_H          {SPRITE_H}U
#define PET_SPRITE_ANIM_COUNT {len(ANIMS)}U

typedef struct {{
    uint16_t rgb565;
    uint8_t alpha;
}} pet_pal_entry_t;

typedef struct {{
    const uint8_t *rle;
    uint32_t rle_size;
}} pet_sprite_frame_t;

typedef struct {{
    uint8_t frame_count;
    uint16_t frame_ms;
    const pet_sprite_frame_t *frames;
}} pet_sprite_anim_t;

typedef struct {{
    uint16_t width;
    uint16_t height;
    const pet_pal_entry_t *palette;
    const pet_sprite_anim_t *anims;
}} pet_sprite_sheet_t;

extern const pet_sprite_sheet_t g_pet_rosmon_sheet;
""",
            encoding="utf-8",
        )

        lines: list[str] = [
            "/* Auto-generated by tools/pack_pet_rosmon.py from Ark-Models 391_rosmon */",
            '#include "pet_rosmon_sprites.h"',
            "",
            "static const pet_pal_entry_t s_palette[256] = {",
        ]
        for idx, (r, g, b, a) in enumerate(pal_entries):
            c565 = rgb888_to_rgb565(r, g, b) if a >= 12 else 0
            lines.append(f"    {{ 0x{c565:04X}U, {a:3d}U }}, /* {idx} */")
        lines.append("};")
        lines.append("")

        frame_cursor = 0
        anim_table_lines: list[str] = []
        for a_idx, (name, cnt, fms) in enumerate(ANIMS):
            frame_entries: list[str] = []
            for f_idx in range(cnt):
                _, _, rle = encoded_frames[frame_cursor]
                frame_cursor += 1
                sym = f"s_f_{a_idx}_{f_idx}"
                lines.append(f"static const uint8_t {sym}[{len(rle)}] = {{")
                for off in range(0, len(rle), 16):
                    chunk = ", ".join(f"0x{b:02X}" for b in rle[off : off + 16])
                    lines.append(f"    {chunk},")
                lines.append("};")
                frame_entries.append(f"    {{ .rle = {sym}, .rle_size = {len(rle)}U }},")
            lines.append(f"static const pet_sprite_frame_t s_anim_{a_idx}_frames[{cnt}] = {{")
            lines.extend(frame_entries)
            lines.append("};")
            lines.append("")
            anim_table_lines.append(
                f"    {{ .frame_count = {cnt}U, .frame_ms = {fms}U, .frames = s_anim_{a_idx}_frames }}, /* {name} */"
            )

        lines.append(f"static const pet_sprite_anim_t s_anims[PET_SPRITE_ANIM_COUNT] = {{")
        lines.extend(anim_table_lines)
        lines.append("};")
        lines.append("")
        lines.append("const pet_sprite_sheet_t g_pet_rosmon_sheet = {")
        lines.append("    .width = PET_SPRITE_W,")
        lines.append("    .height = PET_SPRITE_H,")
        lines.append("    .palette = s_palette,")
        lines.append("    .anims = s_anims,")
        lines.append("};")
        lines.append("")

        c_path.write_text("\n".join(lines), encoding="utf-8")
        print(f"Generated {h_path} and {c_path}")


if __name__ == "__main__":
    main()
