#!/usr/bin/env python3
"""Render Dual-LOD (Full + Focus) Rosmontis 2025#sale#4 DynIllust frames into C tables."""

from __future__ import annotations

import argparse
import subprocess
import tempfile
from pathlib import Path
from PIL import Image, ImageDraw

OUT_W = 240
OUT_H = 320
SSAA = 2
FRAME_COUNT = 24
SUBFRAMES = 6
TICK_MS = 44
FRAME_MS = SUBFRAMES * TICK_MS
BG_RGB = (10, 14, 24)

# Mathematically matched framing: LOD1 center (120,160) corresponds to LOD0 (106,170)
LOD0_SCALE = 0.130
LOD0_OFF_X = 124.0
LOD0_OFF_Y = 46.0

LOD1_SCALE = 0.280
LOD1_OFF_X = 158.0
LOD1_OFF_Y = -65.0


def rgb888_to_rgb565(r: int, g: int, b: int) -> int:
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def composite_downsample(rgba_bytes: bytes) -> Image.Image:
    ss_w = OUT_W * SSAA
    ss_h = OUT_H * SSAA
    im = Image.frombytes("RGBA", (ss_w, ss_h), rgba_bytes)
    comp = Image.new("RGBA", (ss_w, ss_h), (*BG_RGB, 255))
    comp.alpha_composite(im)
    return comp.convert("RGB").resize((OUT_W, OUT_H), Image.Resampling.LANCZOS)


def build_shared_palette(rgb_frames: list[Image.Image]) -> tuple[Image.Image, list[int]]:
    sample_indices = [i for i in range(0, len(rgb_frames), 4)][:6]
    strip = Image.new("RGB", (OUT_W, OUT_H * len(sample_indices)))
    for row_idx, fi in enumerate(sample_indices):
        strip.paste(rgb_frames[fi], (0, row_idx * OUT_H))
    pal_img = strip.quantize(colors=256, method=Image.Quantize.LIBIMAGEQUANT)
    raw_pal = pal_img.getpalette("RGB")
    assert raw_pal is not None
    pal565: list[int] = []
    for i in range(256):
        if i * 3 + 2 < len(raw_pal):
            r = raw_pal[i * 3]
            g = raw_pal[i * 3 + 1]
            b = raw_pal[i * 3 + 2]
            pal565.append(rgb888_to_rgb565(r, g, b))
        else:
            pal565.append(0)
    return pal_img, pal565


BAYER4 = (
    (0, 8, 2, 10),
    (12, 4, 14, 6),
    (3, 11, 1, 9),
    (15, 7, 13, 5),
)
BAYER_DELTA = [
    [int(round(((v + 0.5) / 16.0 - 0.5) * 6.5)) for v in row]
    for row in BAYER4
]
BAYER_RGB_TILE = tuple(
    BAYER_DELTA[y & 3][x & 3]
    for y in range(OUT_H)
    for x in range(OUT_W)
    for _ in range(3)
)


def apply_ordered_dither(rgb: Image.Image) -> Image.Image:
    raw = rgb.tobytes()
    out = bytearray(len(raw))
    for i, (v, d) in enumerate(zip(raw, BAYER_RGB_TILE)):
        nv = v + d
        out[i] = 0 if nv < 0 else (255 if nv > 255 else nv)
    return Image.frombytes("RGB", (OUT_W, OUT_H), bytes(out))


def quantize_lod(rgb_frames: list[Image.Image]) -> tuple[list[int], list[tuple[bytes, Image.Image]]]:
    pal_img, pal565 = build_shared_palette(rgb_frames)
    out: list[tuple[bytes, Image.Image]] = []
    for rgb in rgb_frames:
        dithered = apply_ordered_dither(rgb)
        q = dithered.quantize(palette=pal_img, dither=Image.Dither.NONE)
        pixels = bytes(q.get_flattened_data())
        assert len(pixels) == OUT_W * OUT_H
        out.append((pixels, q.convert("RGB")))
    return pal565, out


def main() -> None:
    repo = Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--model-dir",
        type=Path,
        default=Path("/home/mutong233/Projects/Ark-Models/models_illust/dyn_illust_391_rosmon_sale#16"),
    )
    ap.add_argument(
        "--spine-c",
        type=Path,
        default=Path("/home/mutong233/Projects/spine-runtimes/spine-c/spine-c"),
    )
    ap.add_argument("--out-dir", type=Path, default=repo / "main")
    ap.add_argument("--preview", type=Path, default=None)
    args = ap.parse_args()

    atlas_path = args.model_dir / "dyn_illust_char_391_rosmon_sale#16.atlas"
    skel_path = args.model_dir / "dyn_illust_char_391_rosmon_sale#16.skel"
    png_path = args.model_dir / "dyn_illust_char_391_rosmon_sale#16.png"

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

        lod0_dir = tmp_dir / "lod0"
        lod1_dir = tmp_dir / "lod1"
        lod0_dir.mkdir()
        lod1_dir.mkdir()

        ss_w = OUT_W * SSAA
        ss_h = OUT_H * SSAA

        subprocess.run(
            [
                str(renderer_bin),
                str(atlas_path),
                str(skel_path),
                str(raw_atlas),
                str(tex_w),
                str(tex_h),
                str(lod0_dir),
                str(ss_w),
                str(ss_h),
                f"{LOD0_SCALE * SSAA:.6f}",
                f"{LOD0_OFF_X * SSAA:.3f}",
                f"{LOD0_OFF_Y * SSAA:.3f}",
                f"Idle:{FRAME_COUNT}",
            ],
            check=True,
        )
        subprocess.run(
            [
                str(renderer_bin),
                str(atlas_path),
                str(skel_path),
                str(raw_atlas),
                str(tex_w),
                str(tex_h),
                str(lod1_dir),
                str(ss_w),
                str(ss_h),
                f"{LOD1_SCALE * SSAA:.6f}",
                f"{LOD1_OFF_X * SSAA:.3f}",
                f"{LOD1_OFF_Y * SSAA:.3f}",
                f"Idle:{FRAME_COUNT}",
            ],
            check=True,
        )

        lod0_rgb = [
            composite_downsample((lod0_dir / f"Idle_{f:02d}.rgba").read_bytes())
            for f in range(FRAME_COUNT)
        ]
        lod1_rgb = [
            composite_downsample((lod1_dir / f"Idle_{f:02d}.rgba").read_bytes())
            for f in range(FRAME_COUNT)
        ]

        lod0_pal, lod0_frames = quantize_lod(lod0_rgb)
        lod1_pal, lod1_frames = quantize_lod(lod1_rgb)

        if args.preview:
            cols = 4
            pad = 8
            pw = cols * (OUT_W + pad) + pad
            ph = 2 * (OUT_H + 22) + pad
            sheet = Image.new("RGB", (pw, ph), (16, 20, 32))
            draw = ImageDraw.Draw(sheet)
            sample_idxs = [0, 6, 12, 18]
            for c, fi in enumerate(sample_idxs):
                x = pad + c * (OUT_W + pad)
                draw.text((x, 4), f"Full f{fi}", fill=(94, 234, 212))
                sheet.paste(lod0_frames[fi][1], (x, 20))
                draw.text((x, OUT_H + 26), f"Focus f{fi}", fill=(167, 139, 250))
                sheet.paste(lod1_frames[fi][1], (x, OUT_H + 42))
            args.preview.parent.mkdir(parents=True, exist_ok=True)
            sheet.save(args.preview)
            print(f"Saved preview to {args.preview}")

        h_path = args.out_dir / "showcase_rosmon_data.h"
        c_path = args.out_dir / "showcase_rosmon_data.c"

        lod1_zoom_q8 = int(round((LOD1_SCALE / LOD0_SCALE) * 256.0))
        h_path.write_text(
            f"""#pragma once

#include <stdint.h>

#define SHOWCASE_W             {OUT_W}U
#define SHOWCASE_H             {OUT_H}U
#define SHOWCASE_FRAME_COUNT   {FRAME_COUNT}U
#define SHOWCASE_SUBFRAMES     {SUBFRAMES}U
#define SHOWCASE_TICK_MS       {TICK_MS}U
#define SHOWCASE_FRAME_MS      {FRAME_MS}U
#define SHOWCASE_LOD0_ANCHOR_X 106
#define SHOWCASE_LOD0_ANCHOR_Y 170
#define SHOWCASE_LOD1_ZOOM_Q8  {lod1_zoom_q8}U

typedef struct {{
    const uint16_t *pal;
    const uint8_t *pixels;
}} showcase_frame_t;

extern const showcase_frame_t g_showcase_full[SHOWCASE_FRAME_COUNT];
extern const showcase_frame_t g_showcase_focus[SHOWCASE_FRAME_COUNT];
""",
            encoding="utf-8",
        )

        lines: list[str] = [
            "/* Auto-generated by tools/pack_showcase_rosmon.py from dyn_illust_391_rosmon_sale#16 */",
            '#include "showcase_rosmon_data.h"',
            "",
        ]

        def emit_lod(
            prefix: str,
            pal: list[int],
            frames: list[tuple[bytes, Image.Image]],
            table_name: str,
        ) -> None:
            psym = f"s_{prefix}_pal"
            lines.append(f"static const uint16_t {psym}[256] = {{")
            for off in range(0, 256, 12):
                chunk = ", ".join(f"0x{v:04X}U" for v in pal[off : off + 12])
                lines.append(f"    {chunk},")
            lines.append("};")

            entries: list[str] = []
            for idx, (pxs, _) in enumerate(frames):
                xsym = f"s_{prefix}_px_{idx}"
                lines.append(f"static const uint8_t {xsym}[{OUT_W * OUT_H}] = {{")
                for off in range(0, len(pxs), 24):
                    chunk = ", ".join(f"0x{b:02X}" for b in pxs[off : off + 24])
                    lines.append(f"    {chunk},")
                lines.append("};")
                entries.append(f"    {{ .pal = {psym}, .pixels = {xsym} }},")
            lines.append(f"const showcase_frame_t {table_name}[SHOWCASE_FRAME_COUNT] = {{")
            lines.extend(entries)
            lines.append("};")
            lines.append("")

        emit_lod("lod0", lod0_pal, lod0_frames, "g_showcase_full")
        emit_lod("lod1", lod1_pal, lod1_frames, "g_showcase_focus")

        c_path.write_text("\n".join(lines), encoding="utf-8")
        total_bytes = 2 * (256 * 2 + FRAME_COUNT * OUT_W * OUT_H)
        print(f"Generated {h_path} and {c_path} ({total_bytes} B = {total_bytes / 1024:.1f} KiB)")


if __name__ == "__main__":
    main()
