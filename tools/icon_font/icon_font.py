#!/usr/bin/env python3
"""
icon_font.py
------------
Combines icon_header.py and font_convert.py into one step: take a folder of
descriptively-named icon PNGs (air.png, battery-0.png, edit.png, ...) and go
straight to a single output .h file containing:

  1. Icon macros mapping each source filename to the single character it
     was assigned, in the same style as Mirror_Icons12_Post.h:

        #define ICON_AIR 'A'
        #define ICON_BATTERY_0 'B'
        #define ICON_EDIT 'C'

  2. An Adafruit GFX style font (bitmap array, GFXglyph[] table, GFXfont
     struct) built directly from those same source images, using each
     icon's assigned character as its ASCII code in the font.

WHY THIS IS COMBINED
--------------------
The old two-step pipeline (icon_header.py then font_convert.py) wrote an
intermediate folder of copies renamed to single characters -- A.png,
B.png, ... a.png, b.png, ... On a case-insensitive filesystem (default
macOS/Windows) "A.png" and "a.png" collide, which is exactly the failure
mode icon_header.py's docstring warned about.

This script never writes those intermediate per-character files at all.
Each source image is read once, converted to 1-bit pixel data in memory,
and packed straight into the font's bitmap array under its assigned
character code. There's nothing named "A.png"/"a.png" on disk to collide,
on any filesystem.

CHARACTER ASSIGNMENT
---------------------
Source PNGs are sorted by filename and assigned characters in order:
A-Z, then a-z, then 0-9, then the rest of the printable ASCII
punctuation/symbol characters (! through ~), and finally space as a last
resort -- i.e. the full 0x20-0x7E range a standard Adafruit GFX font can
represent (skipping any already used, see --existing). This gives up to
95 icon slots before you run out of identifiers.

IMAGE HANDLING
--------------
Same rule as font_convert.py: alpha 0 is "off"; otherwise luminance
< --threshold is "on" (foreground/lit). --invert flips that. Images that
aren't exactly --size x --size are resized with nearest-neighbor and a
warning is printed.

USAGE
-----
  python3 icon_font.py ./icons MirrorIcons13.h --font-name MirrorIcons13

  # continue on from an existing header so char codes already used by an
  # older icon set aren't reused for the new icons:
  python3 icon_font.py ./icons MirrorIcons13.h --font-name MirrorIcons13 \\
      --existing Mirror_Icons12_Post.h

  # preview character/macro assignment without writing anything:
  python3 icon_font.py ./icons MirrorIcons13.h --dry-run

Then in your sketch:
  #include "MirrorIcons13.h"
  ...
  tft.setFont(&MirrorIcons13);
  tft.write(ICON_BATTERY_0);
"""

import argparse
import re
import string
import sys
from pathlib import Path

from PIL import Image


# ---------------------------------------------------------------------------
# Character / macro assignment (from icon_header.py)
# ---------------------------------------------------------------------------

def to_macro_name(stem: str) -> str:
    """'battery-0' -> 'BATTERY_0'"""
    name = re.sub(r'[^A-Za-z0-9]+', '_', stem).strip('_')
    return name.upper()


def parse_existing_header(path: Path):
    """Pull already-used single characters out of an existing header file
    (works for headers produced by this script, or by the old
    icon_header.py, since both emit `#define NAME 'X'` lines).

    Handles the escaped forms this script itself emits for the two
    characters that can't appear raw inside a C char literal: ' (written
    as '\\'') and \\ (written as '\\\\')."""
    used = set()
    pattern = re.compile(r"#define\s+\w+\s+'(\\.|[^'\\])'")
    unescape = {"\\'": "'", "\\\\": "\\"}
    for m in pattern.finditer(path.read_text()):
        token = m.group(1)
        used.add(unescape.get(token, token.lstrip("\\")))
    return used


def escape_c_char(ch: str) -> str:
    """Return `ch` as it should appear between the quotes of a C char
    literal 'X' -- escaping the two characters (' and \\) that would
    otherwise break out of the literal. Every other printable ASCII
    character (including space) is returned unchanged."""
    if ch == "'":
        return "\\'"
    if ch == "\\":
        return "\\\\"
    return ch


def char_candidates():
    """Yield candidate single-char identifiers, in order of preference:
    A-Z, a-z, 0-9, then the remaining printable ASCII punctuation/symbol
    characters (! through ~, skipping the letters/digits already
    yielded), and finally space as a last resort. Together this covers
    the full 0x20-0x7E range a standard Adafruit GFX font can represent,
    so a large icon set has 95 possible slots instead of just 62."""
    yield from string.ascii_uppercase
    yield from string.ascii_lowercase
    yield from string.digits
    covered = set(string.ascii_uppercase + string.ascii_lowercase + string.digits)
    for code in range(0x21, 0x7F):  # '!' .. '~'
        c = chr(code)
        if c not in covered:
            yield c
    yield " "  # 0x20, last resort: least visually distinct as an "icon"


# ---------------------------------------------------------------------------
# Image -> bitmap (from font_convert.py)
# ---------------------------------------------------------------------------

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


# ---------------------------------------------------------------------------
# Combined build: assign chars, then build font data straight from source
# ---------------------------------------------------------------------------

def build_icon_font(
    source_folder: Path,
    prefix: str,
    existing_header: Path,
    size: int,
    threshold: int,
    invert: bool,
    x_advance: int,
    x_offset: int,
    y_offset: int,
):
    pngs = sorted(source_folder.glob("*.png"))
    if not pngs:
        raise SystemExit(f"No .png files found in {source_folder}")

    used_chars = set()
    if existing_header is not None:
        if not existing_header.exists():
            raise SystemExit(f"Error: existing header {existing_header} not found")
        used_chars = parse_existing_header(existing_header)

    candidates = char_candidates()

    def next_char():
        for c in candidates:
            if c not in used_chars:
                used_chars.add(c)
                return c
        raise SystemExit(
            "Ran out of available single-character identifiers "
            "(full printable ASCII range 0x20-0x7E exhausted)!"
        )

    # Assign macro + character to every source file, catching duplicate
    # macro names early (e.g. "battery-0" and "battery_0" would otherwise
    # both become ICON_BATTERY_0).
    icon_entries = []  # (macro, char, code, path)
    seen_macros = {}
    for png in pngs:
        macro = f"{prefix}{to_macro_name(png.stem)}"
        if macro in seen_macros:
            raise SystemExit(
                f"Error: '{png.name}' and '{seen_macros[macro].name}' both "
                f"produce macro {macro}. Rename one of the source files to "
                "disambiguate."
            )
        seen_macros[macro] = png
        char = next_char()
        icon_entries.append((macro, char, ord(char), png))

    # Build the font data directly from the source images -- no
    # intermediate single-character-named files ever touch disk.
    glyphs_by_code = {}
    for macro, char, code, path in icon_entries:
        bits = load_bilevel(path, size, threshold, invert)
        glyphs_by_code[code] = bits

    first = min(glyphs_by_code)
    last = max(glyphs_by_code)

    bitmap_bytes = []
    glyph_entries = []  # (bitmapOffset, w, h, xAdvance, xOffset, yOffset, comment)

    for code in range(first, last + 1):
        bits = glyphs_by_code.get(code)
        comment = escape_c_char(chr(code)) if 32 <= code < 127 else f"0x{code:02X}"
        if bits is None:
            # Blank filler glyph so the table stays contiguous / indexable
            # by (code - first). Draws nothing, still advances the cursor.
            glyph_entries.append((len(bitmap_bytes), 0, 0, x_advance, 0, 0, comment))
            continue
        offset = len(bitmap_bytes)
        packed = pack_bits(bits)
        bitmap_bytes.extend(packed)
        glyph_entries.append(
            (offset, size, size, x_advance, x_offset, y_offset, comment)
        )

    return icon_entries, bitmap_bytes, glyph_entries, first, last


def render_header(
    font_name: str,
    icon_entries,
    bitmap_bytes,
    glyph_entries,
    first: int,
    last: int,
    y_advance: int,
    size: int,
) -> str:
    ident = sanitize_identifier(font_name)
    bitmap_arr_name = f"{ident}Bitmaps"
    glyph_arr_name = f"{ident}Glyphs"

    lines = []
    lines.append("#pragma once")
    lines.append("")
    lines.append("#include <lcd/lcd_prim.h>")
    lines.append("")
    lines.append("// Icon character map (each macro's source filename is the icon name)")
    for macro, char, code, path in icon_entries:
        lines.append(f"#define {macro} '{escape_c_char(char)}'")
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
    icon_entries,
    bitmap_bytes,
    glyph_entries,
    first: int,
    last: int,
    y_advance: int,
    size: int,
    append_path: Path = None,
):
    content = render_header(
        font_name, icon_entries, bitmap_bytes, glyph_entries, first, last, y_advance, size
    )

    if append_path is not None:
        extra = append_path.read_text(encoding="utf-8")
        content += f"\n// ----- appended from {append_path.name} -----\n{extra}"

    out_path.write_text(content, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Take a folder of descriptively-named icon PNGs and produce a "
            "single .h file with icon macros + an Adafruit GFX font, "
            "without ever writing intermediate single-character-named "
            "files to disk."
        ),
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("source_folder", type=Path, help="Folder of descriptively-named icon PNGs")
    parser.add_argument("output_file", type=Path, help="Output .h file path")
    parser.add_argument(
        "--font-name",
        default="MyIconFont",
        help="C identifier to use for the font (default: MyIconFont)",
    )
    parser.add_argument("--prefix", default="ICON_", help="Macro prefix (default: ICON_)")
    parser.add_argument(
        "--existing",
        type=Path,
        default=None,
        help="An existing header (e.g. Mirror_Icons12_Post.h, or a previous "
        "output of this script) whose characters must not be reused -- new "
        "icons continue from the next free character instead of starting at 'A'",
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
        help="Path to a file whose contents get tacked onto the end of the "
        "generated output header -- e.g. hand-written helper code, extra "
        "tables, or a license notice.",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Print the planned character/macro assignment without touching anything",
    )
    args = parser.parse_args()

    size = args.size
    x_advance = args.x_advance if args.x_advance is not None else size
    y_offset = args.y_offset if args.y_offset is not None else -size
    y_advance = args.y_advance if args.y_advance is not None else size

    if not args.source_folder.is_dir():
        raise SystemExit(f"Not a folder: {args.source_folder}")

    if args.append is not None and not args.append.is_file():
        raise SystemExit(f"--append file not found: {args.append}")

    if args.dry_run:
        # For a dry run we only need the char/macro assignment, not the
        # (potentially slow) image processing, but building it all is cheap
        # and guarantees the preview matches exactly what a real run would do.
        pngs = sorted(args.source_folder.glob("*.png"))
        if not pngs:
            raise SystemExit(f"No .png files found in {args.source_folder}")
        used_chars = set()
        if args.existing is not None:
            if not args.existing.exists():
                raise SystemExit(f"Error: existing header {args.existing} not found")
            used_chars = parse_existing_header(args.existing)
        candidates = char_candidates()

        def next_char():
            for c in candidates:
                if c not in used_chars:
                    used_chars.add(c)
                    return c
            raise SystemExit(
                "Ran out of available single-character identifiers "
                "(full printable ASCII range 0x20-0x7E exhausted)!"
            )

        seen_macros = {}
        print(f"Output header: {args.output_file}")
        print()
        print(f"{'Source file':30s} Char  Macro")
        print("-" * 60)
        for png in pngs:
            macro = f"{args.prefix}{to_macro_name(png.stem)}"
            if macro in seen_macros:
                raise SystemExit(
                    f"Error: '{png.name}' and '{seen_macros[macro].name}' both "
                    f"produce macro {macro}. Rename one of the source files to "
                    "disambiguate."
                )
            seen_macros[macro] = png
            char = next_char()
            print(f"{png.name:30s} '{escape_c_char(char)}'   {macro}")
        print("\nDry run only -- no header written, no images processed.")
        return

    icon_entries, bitmap_bytes, glyph_entries, first, last = build_icon_font(
        args.source_folder,
        prefix=args.prefix,
        existing_header=args.existing,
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
        icon_entries,
        bitmap_bytes,
        glyph_entries,
        first,
        last,
        y_advance,
        size,
        append_path=args.append,
    )

    suffix = f" (+ appended {args.append.name})" if args.append is not None else ""
    print(f"Wrote {args.output_file}{suffix}")
    print(f"  {len(icon_entries)} icons -> chars, codes {first}-{last} ({last - first + 1} slots total)")
    print(f"  {len(bitmap_bytes)} bitmap bytes")


if __name__ == "__main__":
    main()
