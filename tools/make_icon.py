"""Generates src/AVTail/resources/AVTail.ico - the (preliminary) AVTail
application icon ([12] GUI (in Phasen).md, Phase 1, "Icon").

Motif: a stylized text document with a torn top edge, grey text lines of
which two are highlighted in color, and a blue downward arrow in front of
the lower half of the document. Everything around the document is fully
transparent.

Pure Python (standard library only), so the icon can be regenerated on any
machine without extra packages:

    python tools/make_icon.py [--preview <dir>]

The shapes are defined once in a 256x256 design space and rasterized per
target size with supersampling (anti-aliasing). Stroke widths are clamped
to at least one target pixel so the small sizes (16/24 px) stay crisp
instead of washing out. Small sizes also get fewer, thicker text lines.

Output format: one ICO with 16/24/32/48/64 px as 32-bit BGRA DIBs (read by
every Windows version including Windows 7's resource loader) plus 256 px as
PNG (the usual Vista+ convention, keeps the file small).
"""

import argparse
import os
import struct
import sys
import zlib

DESIGN = 256.0
SIZES = [16, 24, 32, 48, 64, 256]

PAPER = (252, 252, 250)
OUTLINE = (70, 74, 82)
TEXT = (150, 154, 162)
HIGHLIGHT_1 = (240, 170, 20)   # amber
HIGHLIGHT_2 = (215, 50, 50)    # red
ARROW = (25, 105, 225)
ARROW_EDGE = (255, 255, 255)

DOC_LEFT, DOC_RIGHT = 46.0, 206.0
DOC_TOP, DOC_BOTTOM = 22.0, 244.0
TEAR_DEPTH = 14.0
TEAR_TEETH = 7


def torn_top(left, right, top, depth, teeth):
    """Zigzag points from left to right along the torn top edge."""
    points = []
    step = (right - left) / (teeth * 2)
    for i in range(teeth * 2 + 1):
        x = left + i * step
        y = top + (depth if i % 2 else 0.0)
        points.append((x, y))
    return points


def document_polygon(inset):
    """Document outline, shrunk by `inset` on every side (used to draw the
    outline as 'dark polygon, then paper polygon on top')."""
    left, right = DOC_LEFT + inset, DOC_RIGHT - inset
    top, bottom = DOC_TOP + inset, DOC_BOTTOM - inset
    pts = torn_top(left, right, top, TEAR_DEPTH, TEAR_TEETH)
    pts.append((right, bottom))
    pts.append((left, bottom))
    return pts


def rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def arrow_polygon(grow):
    """Down arrow, enlarged by `grow` on every side (for the white halo)."""
    cx = 150.0
    shaft_half = 20.0 + grow
    shaft_top = 118.0 - grow
    head_top = 176.0 - grow * 0.5
    head_half = 50.0 + grow * 1.6
    tip = 250.0 + grow * 0.6
    return [
        (cx - shaft_half, shaft_top), (cx + shaft_half, shaft_top),
        (cx + shaft_half, head_top), (cx + head_half, head_top),
        (cx, tip),
        (cx - head_half, head_top), (cx - shaft_half, head_top),
    ]


def build_shapes(size):
    """Painter-ordered list of (polygon, rgb) for one target size."""
    px = DESIGN / size  # one target pixel, in design units
    stroke = max(8.0, px * 1.0)
    shapes = [
        (document_polygon(0.0), OUTLINE),
        (document_polygon(stroke), PAPER),
    ]

    text_left = DOC_LEFT + stroke + max(14.0, px)
    if size <= 24:
        # Few, fat lines: at 16 px only ~4 rows of detail are readable.
        bar_h = max(16.0, px * 2)
        rows = [(62.0, 0.95, TEXT), (100.0, 0.80, HIGHLIGHT_1),
                (138.0, 0.55, TEXT), (176.0, 0.40, HIGHLIGHT_2)]
    elif size <= 48:
        bar_h = max(12.0, px * 1.5)
        rows = [(58.0, 0.90, TEXT), (84.0, 0.75, HIGHLIGHT_1), (110.0, 0.85, TEXT),
                (136.0, 0.50, TEXT), (162.0, 0.45, HIGHLIGHT_2), (188.0, 0.35, TEXT)]
    else:
        bar_h = 10.0
        rows = [(56.0, 0.90, TEXT), (76.0, 0.70, TEXT), (96.0, 0.85, HIGHLIGHT_1),
                (116.0, 0.60, TEXT), (136.0, 0.45, TEXT), (156.0, 0.40, HIGHLIGHT_2),
                (176.0, 0.35, TEXT), (196.0, 0.30, TEXT), (216.0, 0.38, TEXT)]
    text_width = DOC_RIGHT - stroke - 14.0 - text_left
    for y, frac, color in rows:
        shapes.append((rect(text_left, y, text_left + text_width * frac, y + bar_h), color))

    halo = max(7.0, px * 1.0)
    shapes.append((arrow_polygon(halo), ARROW_EDGE))
    shapes.append((arrow_polygon(0.0), ARROW))
    return shapes


def point_in_polygon(x, y, poly):
    inside = False
    n = len(poly)
    j = n - 1
    for i in range(n):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > y) != (yj > y):
            if x < (xj - xi) * (y - yi) / (yj - yi) + xi:
                inside = not inside
        j = i
    return inside


def bbox(poly):
    xs = [p[0] for p in poly]
    ys = [p[1] for p in poly]
    return min(xs), min(ys), max(xs), max(ys)


def render(size, samples=4):
    """Returns RGBA rows (top-down), each a list of (r, g, b, a)."""
    shapes = [(poly, color, bbox(poly)) for poly, color in build_shapes(size)]
    scale = DESIGN / size
    sub = [(i + 0.5) / samples for i in range(samples)]
    total = samples * samples
    rows = []
    for py in range(size):
        row = []
        for px in range(size):
            acc_r = acc_g = acc_b = acc_a = 0.0
            for sy in sub:
                y = (py + sy) * scale
                for sx in sub:
                    x = (px + sx) * scale
                    color = None
                    for poly, c, (x0, y0, x1, y1) in reversed(shapes):
                        if x0 <= x <= x1 and y0 <= y <= y1 and point_in_polygon(x, y, poly):
                            color = c
                            break
                    if color is not None:
                        acc_r += color[0]
                        acc_g += color[1]
                        acc_b += color[2]
                        acc_a += 1.0
            if acc_a == 0:
                row.append((0, 0, 0, 0))
            else:
                # Un-premultiplied: average color over covered samples only.
                row.append((round(acc_r / acc_a), round(acc_g / acc_a), round(acc_b / acc_a),
                            round(255 * acc_a / total)))
        rows.append(row)
    return rows


def encode_png(rows):
    size = len(rows)
    raw = bytearray()
    for row in rows:
        raw.append(0)  # filter type: none
        for r, g, b, a in row:
            raw += bytes((r, g, b, a))

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
            chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def encode_dib(rows):
    """32-bit BGRA DIB as stored inside an ICO: BITMAPINFOHEADER with doubled
    height, bottom-up XOR bitmap, then the 1-bpp AND mask (all zero - the
    alpha channel carries transparency; the mask only matters to pre-XP)."""
    size = len(rows)
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    pixels = bytearray()
    for row in reversed(rows):
        for r, g, b, a in row:
            pixels += bytes((b, g, r, a))
    mask_stride = ((size + 31) // 32) * 4
    mask = bytearray()
    for row in reversed(rows):
        bits = bytearray(mask_stride)
        for x, (_, _, _, a) in enumerate(row):
            if a == 0:
                bits[x // 8] |= 0x80 >> (x % 8)
        mask += bits
    return header + bytes(pixels) + bytes(mask)


def write_ico(path, images):
    """images: list of (size, bytes)."""
    count = len(images)
    out = bytearray(struct.pack("<HHH", 0, 1, count))
    offset = 6 + 16 * count
    for size, data in images:
        dim = 0 if size >= 256 else size
        out += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for _, data in images:
        out += data
    with open(path, "wb") as f:
        f.write(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--preview", help="also write one PNG per size into this directory")
    args = parser.parse_args()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    target = os.path.join(root, "src", "AVTail", "resources", "AVTail.ico")

    images = []
    for size in SIZES:
        sys.stdout.write("rendering %d px...\n" % size)
        rows = render(size, samples=4 if size >= 64 else 8)
        if args.preview:
            os.makedirs(args.preview, exist_ok=True)
            with open(os.path.join(args.preview, "AVTail_%d.png" % size), "wb") as f:
                f.write(encode_png(rows))
        images.append((size, encode_png(rows) if size >= 256 else encode_dib(rows)))
    write_ico(target, images)
    sys.stdout.write("wrote %s\n" % target)


if __name__ == "__main__":
    main()
