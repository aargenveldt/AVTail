"""Generates the toolbar icons (src/AVTail/resources/toolbar/*.ico) from the
vendored Fugue icons in third_party/fugue-icons ([12] GUI (in Phasen).md,
Phase 4; docs/Decisions.md #27).

Fugue Icons (c) Yusuke Kamiyamane, CC BY 3.0 - see
third_party/fugue-icons/LICENSE-ICONS.md. The sources are the 32x32 versions
from the "fugue-2x-icons" upscale (github.com/chrisjbillington/fugue-2x-icons).

Pure Python (standard library only), like tools/make_icon.py:

    python tools/make_toolbar_icons.py

For every icon one .ico with 16/20/24/32 px is written (32-bit BGRA DIBs,
readable on every Windows version incl. 7). 32 px is the source itself; 16 px
is a 2x2 rebin, which the fugue-2x README describes as near-identical to the
original 16 px icons; 20/24 px are area-averaged. The two line-spacing icons
do not exist in the set and are composed the way Fugue builds its own
"--plus"/"--minus" variants: the matching overlay alpha-composited into the
bottom right corner of the base icon. The two font-size icons use the same
overlays: their base is the "A" of edit-size-up/-down without the small blue
triangle beside it (BASE_WIDTH), which was hard to read at 16 px. "Word Wrap" (phase 6) is composed the
same way: the text lines of edit-alignment with the return arrow
arrow-return-180, scaled down to 20 px, in the bottom right corner.
"""

import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_icon import encode_dib, write_ico  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "third_party", "fugue-icons")
TARGET = os.path.join(ROOT, "src", "AVTail", "resources", "toolbar")
SIZES = [16, 20, 24, 32]

# target name -> (base icon, overlay or None). An overlay is either the name
# of a full-size image in overlays/ or (icon in icons-2x/, size in px).
ICONS = {
    "open": ("folder-open-document", None),
    "close": ("cross", None),
    "filter": ("funnel", None),
    "highlighting": ("highlighter-color", None),
    "font-bigger": ("edit-size-up", "plus"),
    "font-smaller": ("edit-size-down", "minus"),
    "spacing-bigger": ("edit-line-spacing", "plus"),
    "spacing-smaller": ("edit-line-spacing", "minus"),
    "reset": ("arrow-circle-225-left", None),
    "word-wrap": ("edit-alignment", ("arrow-return-180", 20)),
    # Filter view header and input area (GUI phase 9).
    "filter-start": ("control", None),
    "filter-pause": ("control-pause", None),
    "filter-stop": ("control-stop-square", None),
    "filter-restart": ("arrow-circle", None),
    "filter-clear": ("eraser", None),
    "favorites": ("star--pencil", None),
    "favorite-mark": ("star", None),
    "favorite-add": ("star--plus", None),
    "edit-group": ("pencil", None),
}

# Base icons of which only the left part is used (px of the 32 px source): the
# "A" without the triangle to its right.
BASE_WIDTH = {"edit-size-up": 22, "edit-size-down": 22}


def read_png(path):
    """Decodes an 8-bit, non-interlaced PNG of colour type 6 (RGBA), 2 (RGB)
    or 3 (palette, optional tRNS) into rows of (r, g, b, a) tuples."""
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG: " + path)
    pos = 8
    idat = b""
    palette = []
    alphas = b""
    while pos < len(data):
        length, tag = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if tag == b"IHDR":
            width, height, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or interlace != 0 or ctype not in (2, 3, 6):
                raise ValueError("unsupported PNG format in " + path)
        elif tag == b"PLTE":
            palette = [tuple(body[i:i + 3]) for i in range(0, len(body), 3)]
        elif tag == b"tRNS":
            alphas = body
        elif tag == b"IDAT":
            idat += body
        elif tag == b"IEND":
            break
    channels = {2: 3, 3: 1, 6: 4}[ctype]
    stride = width * channels
    raw = zlib.decompress(idat)
    rows = []
    previous = bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        ftype = raw[start]
        line = bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride):
            left = line[i - channels] if i >= channels else 0
            up = previous[i]
            upleft = previous[i - channels] if i >= channels else 0
            if ftype == 1:
                line[i] = (line[i] + left) & 0xFF
            elif ftype == 2:
                line[i] = (line[i] + up) & 0xFF
            elif ftype == 3:
                line[i] = (line[i] + (left + up) // 2) & 0xFF
            elif ftype == 4:
                p = left + up - upleft
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - upleft)
                predictor = left if pa <= pb and pa <= pc else (up if pb <= pc else upleft)
                line[i] = (line[i] + predictor) & 0xFF
        previous = line
        row = []
        for x in range(width):
            if ctype == 6:
                row.append(tuple(line[x * 4:x * 4 + 4]))
            elif ctype == 2:
                row.append(tuple(line[x * 3:x * 3 + 3]) + (255,))
            else:
                index = line[x]
                alpha = alphas[index] if index < len(alphas) else 255
                row.append(palette[index] + (alpha,))
        rows.append(row)
    return rows


def crop_right(rows, width):
    """Makes everything from column `width` on transparent."""
    return [[pixel if x < width else (0, 0, 0, 0) for x, pixel in enumerate(row)] for row in rows]


def composite(base, overlay):
    """Alpha-composites `overlay` (source-over) into the bottom right corner."""
    out = [list(row) for row in base]
    offset_y = len(base) - len(overlay)
    offset_x = len(base[0]) - len(overlay[0])
    for y, row in enumerate(overlay):
        for x, (r, g, b, a) in enumerate(row):
            br, bg, bb, ba = out[offset_y + y][offset_x + x]
            sa, da = a / 255.0, ba / 255.0
            oa = sa + da * (1 - sa)
            if oa <= 0:
                out[offset_y + y][offset_x + x] = (0, 0, 0, 0)
                continue
            mix = lambda s, d: round((s * sa + d * da * (1 - sa)) / oa)
            out[offset_y + y][offset_x + x] = (mix(r, br), mix(g, bg), mix(b, bb), round(oa * 255))
    return out


def resample(rows, size):
    """Area-average downscale (premultiplied alpha) of a square image."""
    source = len(rows)
    if size == source:
        return rows
    scale = source / size
    out = []
    for ty in range(size):
        y0, y1 = ty * scale, (ty + 1) * scale
        row = []
        for tx in range(size):
            x0, x1 = tx * scale, (tx + 1) * scale
            acc = [0.0, 0.0, 0.0, 0.0]
            total = 0.0
            for sy in range(int(y0), min(source, int(y1 + 0.999999))):
                wy = min(y1, sy + 1) - max(y0, sy)
                if wy <= 0:
                    continue
                for sx in range(int(x0), min(source, int(x1 + 0.999999))):
                    wx = min(x1, sx + 1) - max(x0, sx)
                    if wx <= 0:
                        continue
                    w = wx * wy
                    r, g, b, a = rows[sy][sx]
                    acc[0] += r * a * w
                    acc[1] += g * a * w
                    acc[2] += b * a * w
                    acc[3] += a * w
                    total += w
            alpha = acc[3] / total
            if acc[3] > 0:
                row.append((round(acc[0] / acc[3]), round(acc[1] / acc[3]), round(acc[2] / acc[3]), round(alpha)))
            else:
                row.append((0, 0, 0, 0))
        out.append(row)
    return out


def main():
    os.makedirs(TARGET, exist_ok=True)
    for name, (base_name, overlay_name) in ICONS.items():
        image = read_png(os.path.join(SOURCE, "icons-2x", base_name + ".png"))
        if base_name in BASE_WIDTH:
            image = crop_right(image, BASE_WIDTH[base_name])
        if isinstance(overlay_name, tuple):
            overlay_icon, overlay_size = overlay_name
            overlay = resample(read_png(os.path.join(SOURCE, "icons-2x", overlay_icon + ".png")), overlay_size)
            image = composite(image, overlay)
        elif overlay_name:
            image = composite(image, read_png(os.path.join(SOURCE, "overlays", overlay_name + ".png")))
        images = [(size, encode_dib(resample(image, size))) for size in SIZES]
        target = os.path.join(TARGET, name + ".ico")
        write_ico(target, images)
        sys.stdout.write("wrote %s\n" % target)


if __name__ == "__main__":
    main()
