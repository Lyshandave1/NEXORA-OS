#!/usr/bin/env python3
"""Host build tool: rasterize pinned OFL-1.1 Inter TrueType font via libfreetype.so.6
into a compact 8-bit anti-aliased glyph atlas C header (system/include/nexora_font_aa.h).

This runs ONLY on the build host (WSL2); the guest OS remains 100% freestanding C
with zero runtime FreeType/libc dependency and blazing-fast alpha-blended AA text.
"""

from __future__ import annotations

import ctypes
import hashlib
import os
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
FONT_CACHE = Path.home() / ".cache" / "nexora-os" / "build" / "fonts" / "Inter-Regular.ttf"
OUT_HEADER = REPO_ROOT / "system" / "include" / "nexora_font_aa.h"
EXPECTED_SHA256 = "29160a80ff49ddcab2c97711247e08b1fab27a484a329ce8b813d820dc559031"

# FreeType 2.13 x86_64 ABI structs (subset up to bitmap_left / bitmap_top)
class FT_Vector(ctypes.Structure):
    _fields_ = [("x", ctypes.c_long), ("y", ctypes.c_long)]


class FT_Glyph_Metrics(ctypes.Structure):
    _fields_ = [
        ("width", ctypes.c_long),
        ("height", ctypes.c_long),
        ("horiBearingX", ctypes.c_long),
        ("horiBearingY", ctypes.c_long),
        ("horiAdvance", ctypes.c_long),
        ("vertBearingX", ctypes.c_long),
        ("vertBearingY", ctypes.c_long),
        ("vertAdvance", ctypes.c_long),
    ]


class FT_Bitmap(ctypes.Structure):
    _fields_ = [
        ("rows", ctypes.c_uint),
        ("width", ctypes.c_uint),
        ("pitch", ctypes.c_int),
        ("buffer", ctypes.POINTER(ctypes.c_ubyte)),
        ("num_grays", ctypes.c_ushort),
        ("pixel_mode", ctypes.c_ubyte),
        ("palette_mode", ctypes.c_ubyte),
        ("palette", ctypes.c_void_p),
    ]


class FT_GlyphSlotRec(ctypes.Structure):
    _fields_ = [
        ("library", ctypes.c_void_p),
        ("face", ctypes.c_void_p),
        ("next", ctypes.c_void_p),
        ("glyph_index", ctypes.c_uint),
        ("generic_data", ctypes.c_void_p),
        ("generic_finalizer", ctypes.c_void_p),
        ("metrics", FT_Glyph_Metrics),
        ("linearHoriAdvance", ctypes.c_long),
        ("linearVertAdvance", ctypes.c_long),
        ("advance", FT_Vector),
        ("format", ctypes.c_uint),
        ("bitmap", FT_Bitmap),
        ("bitmap_left", ctypes.c_int),
        ("bitmap_top", ctypes.c_int),
    ]


class FT_FaceRec(ctypes.Structure):
    _fields_ = [
        ("num_faces", ctypes.c_long),
        ("face_index", ctypes.c_long),
        ("face_flags", ctypes.c_long),
        ("style_flags", ctypes.c_long),
        ("num_glyphs", ctypes.c_long),
        ("family_name", ctypes.c_char_p),
        ("style_name", ctypes.c_char_p),
        ("num_fixed_sizes", ctypes.c_int),
        ("available_sizes", ctypes.c_void_p),
        ("num_charmaps", ctypes.c_int),
        ("charmaps", ctypes.c_void_p),
        ("generic_data", ctypes.c_void_p),
        ("generic_finalizer", ctypes.c_void_p),
        ("bbox_xMin", ctypes.c_long),
        ("bbox_yMin", ctypes.c_long),
        ("bbox_xMax", ctypes.c_long),
        ("bbox_yMax", ctypes.c_long),
        ("units_per_EM", ctypes.c_ushort),
        ("ascender", ctypes.c_short),
        ("descender", ctypes.c_short),
        ("height", ctypes.c_short),
        ("max_advance_width", ctypes.c_short),
        ("max_advance_height", ctypes.c_short),
        ("underline_position", ctypes.c_short),
        ("underline_thickness", ctypes.c_short),
        ("glyph", ctypes.POINTER(FT_GlyphSlotRec)),
    ]


FT_LOAD_RENDER = 1 << 2


def rasterize_size(ft: ctypes.CDLL, face_ptr: ctypes.c_void_p, px: int):
    err = ft.FT_Set_Pixel_Sizes(face_ptr, 0, px)
    if err != 0:
        raise RuntimeError(f"FT_Set_Pixel_Sizes({px}) failed: {err}")
    face = ctypes.cast(face_ptr, ctypes.POINTER(FT_FaceRec)).contents
    glyphs = []
    blob = bytearray()
    for ch in range(32, 127):
        err = ft.FT_Load_Char(face_ptr, ch, FT_LOAD_RENDER)
        if err != 0:
            glyphs.append((0, 0, 0, 0, px // 2, 0))
            continue
        slot = face.glyph.contents
        bm = slot.bitmap
        w = int(bm.width)
        h = int(bm.rows)
        left = int(slot.bitmap_left)
        top = int(slot.bitmap_top)
        adv = int((slot.advance.x + 32) >> 6)
        off = len(blob)
        pitch = int(bm.pitch)
        if w > 0 and h > 0 and bm.buffer:
            for row in range(h):
                base = row * pitch
                for col in range(w):
                    blob.append(bm.buffer[base + col])
        glyphs.append((w, h, left, top, adv, off))
    return glyphs, bytes(blob)


def emit_font_arrays(lines: list[str], prefix: str, px: int, asc: int, glyphs, blob: bytes):
    lines.append(f"static const struct nx_aa_glyph {prefix}_glyphs[95] = {{")
    for ch_idx, (w, h, left, top, adv, off) in enumerate(glyphs):
        lines.append(f"    {{ {w}, {h}, {left}, {top}, {adv}, {off}U }}, /* '{chr(32 + ch_idx).replace('*/', '')}' */")
    lines.append("};")
    lines.append(f"static const unsigned char {prefix}_alpha[{len(blob)}] = {{")
    for i in range(0, len(blob), 16):
        chunk = ", ".join(f"{b}" for b in blob[i : i + 16])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append(f"#define {prefix.upper()}_PX {px}")
    lines.append(f"#define {prefix.upper()}_ASCENT {asc}")
    lines.append("")


def main() -> int:
    if not FONT_CACHE.exists():
        raise SystemExit(f"Missing font file: {FONT_CACHE}")
    digest = hashlib.sha256(FONT_CACHE.read_bytes()).hexdigest()
    if digest != EXPECTED_SHA256:
        raise SystemExit(f"Font SHA-256 mismatch: {digest} != {EXPECTED_SHA256}")

    ft = ctypes.CDLL("libfreetype.so.6")
    lib = ctypes.c_void_p()
    if ft.FT_Init_FreeType(ctypes.byref(lib)) != 0:
        raise RuntimeError("FT_Init_FreeType failed")
    face = ctypes.c_void_p()
    if ft.FT_New_Face(lib, str(FONT_CACHE).encode("utf-8"), 0, ctypes.byref(face)) != 0:
        raise RuntimeError("FT_New_Face failed")

    g14, b14 = rasterize_size(ft, face, 14)
    g22, b22 = rasterize_size(ft, face, 22)

    # Sanity check 'A' glyph at 14px
    a_w, a_h, _, _, a_adv, _ = g14[ord("A") - 32]
    if a_w < 5 or a_h < 7 or a_adv < 6:
        raise RuntimeError(f"Sanity check failed for 'A' at 14px: w={a_w} h={a_h} adv={a_adv}")

    ft.FT_Done_Face(face)
    ft.FT_Done_FreeType(lib)

    lines = [
        "/*",
        " * NEXORA OS - Pre-rasterized Anti-Aliased TrueType Font Atlas (Inter, OFL-1.1)",
        " * Generated on host via FreeType 2 (scripts/build-fonts.py).",
        f" * Source SHA-256: {EXPECTED_SHA256}",
        " * Pure static 8-bit grayscale coverage data — zero runtime libc/FreeType.",
        " */",
        "",
        "#ifndef NEXORA_FONT_AA_H",
        "#define NEXORA_FONT_AA_H",
        "",
        "struct nx_aa_glyph {",
        "    unsigned char w;",
        "    unsigned char h;",
        "    signed char left;",
        "    signed char top;",
        "    unsigned char advance;",
        "    unsigned int offset;",
        "};",
        "",
    ]
    emit_font_arrays(lines, "nx_font14", 14, 12, g14, b14)
    emit_font_arrays(lines, "nx_font22", 22, 18, g22, b22)
    lines.append("#endif /* NEXORA_FONT_AA_H */")
    OUT_HEADER.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(
        f"[nexora-fonts] Generated {OUT_HEADER.name}: "
        f"14px={len(b14)}B ('A' {a_w}x{a_h} adv={a_adv}), 22px={len(b22)}B"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
