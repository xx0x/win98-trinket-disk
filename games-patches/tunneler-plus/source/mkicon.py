#!/usr/bin/env python3
"""mkicon.py - make TUNNELER.ICO: the game's blue tank, pointing up.

Usage: python3 mkicon.py [output .ico]   (default: ../TUNNELER.ICO)

The sprite and colours are the game's own (5x7 pixels, read from video memory
during a round). The icon has 16x16, 32x32 and 48x48 images, each the sprite
scaled 2x / 4x / 6x, as 16-colour bitmaps with a transparency mask, so
Windows 95/98 can use it too.
"""
import os
import struct
import sys

# . transparent, T track (dark blue), B body (light blue), Y cannon (yellow)
SPRITE = [
    '..Y..',
    'T.Y.T',
    'TBYBT',
    'TBYBT',
    'TBBBT',
    'TBBBT',
    'T...T',
]
COLOURS = {'.': (0, 0, 0), 'T': (0, 0, 183), 'B': (47, 47, 255), 'Y': (240, 232, 31)}
INDEX = {k: i for i, k in enumerate(COLOURS)}


def image(size, scale):
    w, h = len(SPRITE[0]) * scale, len(SPRITE) * scale
    ox, oy = (size - w) // 2, (size - h) // 2
    grid = [['.'] * size for _ in range(size)]
    for y in range(h):
        for x in range(w):
            grid[oy + y][ox + x] = SPRITE[y // scale][x // scale]
    # BITMAPINFOHEADER (height doubled: colour bitmap + mask), 16-colour palette
    hdr = struct.pack('<IiiHHIIiiII', 40, size, size * 2, 1, 4, 0, 0, 0, 0, 16, 0)
    pal = b''.join(struct.pack('<BBBB', b, g, r, 0) for r, g, b in COLOURS.values())
    pal += b'\0' * (64 - len(pal))
    xor, mask = b'', b''
    for row in reversed(grid):                     # bitmaps are stored bottom-up
        px = [INDEX[c] for c in row]
        line = bytes(px[i] << 4 | px[i + 1] for i in range(0, size, 2))
        xor += line + b'\0' * (-len(line) % 4)
        bits = ''.join('1' if c == '.' else '0' for c in row)
        line = int(bits, 2).to_bytes(size // 8, 'big')
        mask += line + b'\0' * (-len(line) % 4)
    return hdr + pal + xor + mask


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    dst = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', 'TUNNELER.ICO')
    images = [(16, image(16, 2)), (32, image(32, 4)), (48, image(48, 6))]
    out = struct.pack('<HHH', 0, 1, len(images))
    offset = 6 + 16 * len(images)
    for size, data in images:
        out += struct.pack('<BBBBHHII', size, size, 16, 0, 1, 4, len(data), offset)
        offset += len(data)
    out += b''.join(data for _, data in images)
    open(dst, 'wb').write(out)
    print('wrote %s (%d bytes)' % (dst, len(out)))


if __name__ == '__main__':
    main()
