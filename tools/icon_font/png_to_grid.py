import argparse
import sys
import json
try:
    from PIL import Image
except ImportError:
    print("Error: Pillow library is not installed. Run 'pip install Pillow' first.")
    sys.exit(1)

def main():
    parser = argparse.ArgumentParser(description="Convert a PNG to a 12x12 icon grid for Mirror OS.")
    parser.add_argument("input", help="Path to the input image file (e.g., icon.png)")
    parser.add_argument("-t", "--threshold", type=int, default=128,
                        help="Brightness threshold 0-255 to determine on/off pixels (default: 128)")
    parser.add_argument("-s", "--size", type=int, default=12,
                        help="Size of the output grid (default: 12)")
    parser.add_argument("-i", "--invert", action="store_true",
                        help="Invert the on/off output (useful if your source is white-on-transparent)")

    args = parser.parse_args()

    try:
        img = Image.open(args.input).convert("RGBA")
    except Exception as e:
        print(f"Error opening image '{args.input}': {e}")
        sys.exit(1)

    resample_method = getattr(Image, 'Resampling', Image).NEAREST
    img = img.resize((args.size, args.size), resample_method)

    grid = []
    for y in range(12):
        row_str = ""
        for x in range(12):
            r, g, b, a = img.getpixel((x, y))

            if a < 128:
                is_on = False
            else:
                # Calculate human-perceived luminance for the pixel
                luminance = (0.299 * r) + (0.587 * g) + (0.114 * b)

                # By default, assume dark pixels drawn on a light/transparent canvas are the 'ON' pixels
                is_on = luminance < args.threshold

            # Apply inversion if requested
            if args.invert:
                # Only invert if it isn't transparent, or invert everything?
                # Usually, transparent should stay background, but we'll flip the calculated state.
                # If transparent was off, inversion turns it on.
                # (To keep transparent as ALWAYS off, un-indent this check and add `if a >= 128:`)
                if a >= 128:
                    is_on = not is_on

            row_str += "X" if is_on else "."

        grid.append(row_str)

    # 4. Output the result in the exact JSON format needed for package.json
    print("\n\"icon_grid\":", json.dumps(grid, indent=4))
    print("\n(Copy the block above into your package.json)")

if __name__ == "__main__":
    main()
