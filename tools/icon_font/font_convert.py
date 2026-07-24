#!/usr/bin/env python3
"""
font_convert.py
-------------------
Convert a folder of small (default 12x12) pixel-art PNGs into a single
Adafruit GFX style font (a .h file usable with the lcd_prim library.

FILE NAMING
-----------
Each PNG represents one glyph. Name each file with EITHER:
  - its decimal ASCII code, e.g. "65.png" for 'A', "32.png" for space
  - a single literal character, e.g. "A.png", "a.png", "1.png"
(".png" is stripped; anything else in the stem raises an error so you
notice a bad filename instead of silently skipping a glyph.)

IMAGE HANDLING
--------------
Images are converted to strict black & white (no dithering):
  - Any pixel with alpha 0 counts as "off" (background).
  - Otherwise, luminance < --threshold counts as "on" (foreground/lit).
  - --invert flips that rule (useful if your art is white-on-black).
Images that aren't exactly --size x --size are resized with nearest-
neighbor and a warning is printed -- for pixel art you almost always
want to fix the source instead of relying on this.

OUTPUT
------
A .h file with:
  - a packed bitmap byte array (bits packed MSB-first, continuously
    across rows -- this matches Adafruit's own fontconvert.c, note
    rows are NOT byte-aligned)
  - a GFXglyph[] table (bitmapOffset, width, height, xAdvance,
    xOffset, yOffset) covering every code from the lowest to the
    highest glyph you supplied (gaps are filled with blank glyphs)
  - a GFXfont struct tying it together

Pass --append FILE to have the contents of FILE tacked onto the end
of the generated output header (after the closing #endif) -- handy
for adding hand-written helper code, extra tables, or a license
notice to the same .h file the font gets written into.

USAGE
-----
  python3 png_to_gfx_font.py ./glyphs MyFont.h --font-name MyFont

  # tack extra hand-written code onto the end of the generated header:
  python3 png_to_gfx_font.py ./glyphs MyFont.h --font-name MyFont --append extras.h

Then in your sketch:
  #include "MyFont.h"
  ...
  tft.setFont(&MyFont);
"""

import argparse
import sys
from pathlib import Path

from PIL import Image

def parse_char_code(path: Path) -> int:
    """Figure out which ASCII code a glyph file represents from its name."""
    stem = path.stem
    if stem.isdigit():
        return int(stem)
    if len(stem) == 1:
        return ord(stem)
    raise ValueError(
        f"Can't figure out a character code for '{path.name}'. "
        f"Name files either by decimal ASCII code (e.g. '65.png') "
        f"or as a single literal character (e.g. 'A.png')."
    )


def load_bilevel(path: Path, size: int, threshold: int, invert: bool):
    """Load a PNG and return a list of 0/1 ints, row-major, size x size."""
    img = Image.open(path).convert("RGBA")
    if img.size != (size, size):
        print(
            f"  warning: {path.name} is {img.size[0]}x{img.size[1]}, "
            f"resizing to {size}x{size} (nearest-neighbor)",
            file=sys.stderr,
        )
        img = img.resize((size, size), Image.NEAREST)

    px = img.load()
    bits = []
    for y in range(size):
        for x in range(size):
            r, g, b, a = px[x, y]
            if a == 0:
                on = False
            else:
                lum = 0.299 * r + 0.587 * g + 0.114 * b
                on = lum < threshold
            if invert:
                on = not on
            bits.append(1 if on else 0)
    return bits


def pack_bits(bits):
    """Pack a flat list of 0/1 ints into bytes, MSB first, continuously
    (no per-row padding -- matches Adafruit GFX's own font format)."""
    out = []
    cur = 0
    nbits = 0
    for b in bits:
        cur = (cur << 1) | b
        nbits += 1
        if nbits == 8:
            out.append(cur)
            cur = 0
            nbits = 0
    if nbits:
        cur <<= (8 - nbits)  # pad remaining bits on the right with 0
        out.append(cur)
    return out


def sanitize_identifier(name: str) -> str:
    safe = "".join(c if (c.isalnum() or c == "_") else "_" for c in name)
    if safe and safe[0].isdigit():
        safe = "_" + safe
    return safe or "MyFont"


def format_bitmap_array(byte_values, per_line=12):
    lines = []
    for i in range(0, len(byte_values), per_line):
        chunk = byte_values[i : i + per_line]
        lines.append("  " + ", ".join(f"0x{b:02X}" for b in chunk) + ",")
    return "\n".join(lines)


def build_font(
    input_folder: Path,
    size: int,
    threshold: int,
    invert: bool,
    x_advance: int,
    x_offset: int,
    y_offset: int,
):
    png_files = sorted(Path(input_folder).glob("*.png"))
    if not png_files:
        raise SystemExit(f"No .png files found in {input_folder}")

    glyphs_by_code = {}
    for path in png_files:
        code = parse_char_code(path)
        if code in glyphs_by_code:
            raise SystemExit(
                f"Duplicate glyph for code {code} ({chr(code)!r}): "
                f"{glyphs_by_code[code]['path'].name} and {path.name}"
            )
        bits = load_bilevel(path, size, threshold, invert)
        glyphs_by_code[code] = {"path": path, "bits": bits}

    first = min(glyphs_by_code)
    last = max(glyphs_by_code)

    bitmap_bytes = []
    glyph_entries = []  # (bitmapOffset, w, h, xAdvance, xOffset, yOffset, comment)

    for code in range(first, last + 1):
        entry = glyphs_by_code.get(code)
        comment = repr(chr(code))[1:-1] if 32 <= code < 127 else f"0x{code:02X}"
        if entry is None:
            # Blank filler glyph so the table stays contiguous / indexable
            # by (code - first). Draws nothing, still advances the cursor.
            glyph_entries.append((len(bitmap_bytes), 0, 0, x_advance, 0, 0, comment))
            continue
        offset = len(bitmap_bytes)
        packed = pack_bits(entry["bits"])
        bitmap_bytes.extend(packed)
        glyph_entries.append(
            (offset, size, size, x_advance, x_offset, y_offset, comment)
        )

    return bitmap_bytes, glyph_entries, first, last, len(glyphs_by_code)


def render_header(
    font_name: str,
    bitmap_bytes,
    glyph_entries,
    first: int,
    last: int,
    y_advance: int,
    size: int,
) -> str:
    """Build the text of the auto-generated font header block."""
    ident = sanitize_identifier(font_name)
    guard = f"{ident.upper()}_H"

    bitmap_arr_name = f"{ident}Bitmaps"
    glyph_arr_name = f"{ident}Glyphs"

    lines = []
    lines.append("#pragma once")
    lines.append("")
    lines.append("#include <lcd/lcd_prim.h>")
    lines.append("")
    lines.append(
        f"// Auto-generated by mirror OS tools from a folder of "
        f"{size}x{size} PNGs."
    )
    lines.append(f"// {len(glyph_entries)} glyph slots, codes {first}-{last}.")
    lines.append("")
    lines.append(f"const uint8_t __attribute__((weak)) {bitmap_arr_name}[] = {{")
    lines.append(format_bitmap_array(bitmap_bytes))
    lines.append("};")
    lines.append("")
    lines.append(f"const GFXglyph __attribute__((weak)) {glyph_arr_name}[] = {{")
    for offset, w, h, xadv, xoff, yoff, comment in glyph_entries:
        lines.append(
            f"  {{ {offset:>5}, {w:>2}, {h:>2}, {xadv:>2}, "
            f"{xoff:>3}, {yoff:>4} }}, // '{comment}'"
        )
    lines.append("};")
    lines.append("")
    lines.append(f"const GFXfont __attribute__((weak)) {ident} = {{")
    lines.append(f"  (uint8_t  *){bitmap_arr_name},")
    lines.append(f"  (GFXglyph *){glyph_arr_name},")
    lines.append(f"  {first}, {last}, {y_advance}}};")
    lines.append("")

    return "\n".join(lines)


def write_header(
    out_path: Path,
    font_name: str,
    bitmap_bytes,
    glyph_entries,
    first: int,
    last: int,
    y_advance: int,
    size: int,
    append_path: Path = None,
):
    content = render_header(
        font_name,
        bitmap_bytes,
        glyph_entries,
        first,
        last,
        y_advance,
        size,
    )

    if append_path is not None:
        extra = append_path.read_text(encoding="utf-8")
        content += (
            f"\n// ----- appended from {append_path.name} -----\n"
            f"{extra}"
        )

    out_path.write_text(content, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(
        description="Convert a folder of 8x8 PNGs into an Adafruit GFX font (.h)."
    )
    parser.add_argument("input_folder", type=Path, help="Folder of glyph PNGs")
    parser.add_argument("output_file", type=Path, help="Output .h file path")
    parser.add_argument(
        "--font-name",
        default="MyFont",
        help="C identifier to use for the font (default: MyFont)",
    )
    parser.add_argument(
        "--size", type=int, default=12, help="Glyph width/height in pixels (default: 12)"
    )
    parser.add_argument(
        "--threshold",
        type=int,
        default=128,
        help="Luminance threshold 0-255 below which a pixel is 'on' (default: 128)",
    )
    parser.add_argument(
        "--invert", action="store_true", help="Treat light pixels as 'on' instead of dark"
    )
    parser.add_argument(
        "--x-advance",
        type=int,
        default=None,
        help="Horizontal cursor advance per glyph (default: --size)",
    )
    parser.add_argument(
        "--x-offset",
        type=int,
        default=0,
        help="Horizontal offset of glyph from cursor (default: 0)",
    )
    parser.add_argument(
        "--y-offset",
        type=int,
        default=None,
        help="Vertical offset of glyph top from baseline cursor "
        "(default: -size, i.e. glyph sits fully above the cursor y)",
    )
    parser.add_argument(
        "--y-advance",
        type=int,
        default=None,
        help="Line height / vertical cursor advance (default: --size)",
    )
    parser.add_argument(
        "--append",
        type=Path,
        default=None,
        metavar="FILE",
        help="Path to a file whose contents get tacked onto the end of "
        "the generated output header (after the closing #endif) -- e.g. "
        "hand-written helper code, extra tables, or a license notice.",
    )
    args = parser.parse_args()

    size = args.size
    x_advance = args.x_advance if args.x_advance is not None else size
    y_offset = args.y_offset if args.y_offset is not None else -size
    y_advance = args.y_advance if args.y_advance is not None else size

    if not args.input_folder.is_dir():
        raise SystemExit(f"Not a folder: {args.input_folder}")

    if args.append is not None and not args.append.is_file():
        raise SystemExit(f"--append file not found: {args.append}")

    bitmap_bytes, glyph_entries, first, last, count = build_font(
        args.input_folder,
        size=size,
        threshold=args.threshold,
        invert=args.invert,
        x_advance=x_advance,
        x_offset=args.x_offset,
        y_offset=y_offset,
    )

    write_header(
        args.output_file,
        args.font_name,
        bitmap_bytes,
        glyph_entries,
        first,
        last,
        y_advance,
        size,
        append_path=args.append,
    )

    suffix = f" (+ appended {args.append.name})" if args.append is not None else ""
    print(
        f"Wrote {args.output_file}{suffix} : {count} glyphs supplied, "
        f"codes {first}-{last} ({last - first + 1} slots total), "
        f"{len(bitmap_bytes)} bitmap bytes."
    )


if __name__ == "__main__":
    main()
