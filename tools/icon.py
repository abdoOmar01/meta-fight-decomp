"""Icon of the exe: the tank, from the ROM.  icon.py OUT.ico ROM

Like the ROM, the icon must not be shared or committed.
"""
import os
import re
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rom import FIXED_BANK, ROOT, Rom  # noqa: E402

# the tank as it stands at the start, facing right: x, y, tile, turned around
TANK = (0, 0, 0x20, True), (8, 0, 0x10, True), (16, 0, 0x15, True), (0, 9, 0x30, False), (8, 8, 0x0C, False), (16, 9, 0x40, False)
COLOURS = 0xC5D8                # sprites, seen from the side
SIDE = 26                       # with an outline, for windows with a light background
SIZES = 16, 20, 24, 32, 40, 48, 64, 128, 256
AS_PNG = 256                    # Windows wants bitmaps for the smaller ones


def tank(rom):
    """-> SIDE rows of SIDE colours, None = transparent"""
    text = open(os.path.join(ROOT, "runtime", "ppu.c")).read()
    rgb = [int(v, 16) for v in re.findall(r"0x(\w{6})", text[text.index("nes_rgb[64]"):])[:64]]
    dots = {}
    for x, y, n, turned in TANK:
        for k in range(64):
            bit = k % 8 if turned else 7 - k % 8
            v = (rom.chr[n * 16 + k // 8] >> bit & 1) | (rom.chr[n * 16 + k // 8 + 8] >> bit & 1) << 1
            if v:
                c = rgb[rom.byte(FIXED_BANK, COLOURS + v)]
                dots.setdefault((x + k % 8, y + k // 8), (c >> 16, c >> 8 & 255, c & 255))
    xs, ys = [x for x, _ in dots], [y for _, y in dots]
    left, top = (SIDE - max(xs) + min(xs) - 1) // 2 - min(xs), (SIDE - max(ys) + min(ys) - 1) // 2 - min(ys)
    dots = {(x + left, y + top): c for (x, y), c in dots.items()}
    edge = {(x + dx, y + dy) for x, y in dots for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))}
    return [[dots.get((x, y), (0, 0, 0) if (x, y) in edge else None) for x in range(SIDE)] for y in range(SIDE)]


def shares(size):
    """for each new pixel: which old ones it covers, and how much of them"""
    out = []
    for i in range(size):
        a, b = i * SIDE / size, (i + 1) * SIDE / size
        out.append([(n, min(b, n + 1) - max(a, n)) for n in range(SIDE) if min(b, n + 1) - max(a, n) > 1e-9])
    return out


def scale(picture, size):
    """-> rows of (red, green, blue, alpha)"""
    parts = shares(size)
    whole = (SIDE / size) ** 2
    out = []
    for rows in parts:
        line = []
        for columns in parts:
            seen, total = 0, [0, 0, 0]
            for y, h in rows:
                for x, w in columns:
                    if picture[y][x]:
                        seen += w * h
                        total = [t + c * w * h for t, c in zip(total, picture[y][x])]
            line.append(tuple(round(t / seen) for t in total) + (round(255 * seen / whole),) if seen else (0, 0, 0, 0))
        out.append(line)
    return out


def png(rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    n = len(rows)
    data = b"".join(b"\0" + b"".join(map(bytes, row)) for row in rows)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(data, 9)) + chunk(b"IEND", b""))


def bitmap(rows):
    """from the bottom up, then a mask with 1 bit per pixel for programs that don't know alpha"""
    n = len(rows)
    colours = b"".join(bytes((b, g, r, a)) for row in reversed(rows) for r, g, b, a in row)
    width = (n + 31) // 32 * 32
    mask = b"".join(int("".join("0" if p[3] >= 128 else "1" for p in row).ljust(width, "0"), 2).to_bytes(width // 8, "big")
                    for row in reversed(rows))
    return struct.pack("<IiiHHIIiiII", 40, n, 2 * n, 1, 32, 0, len(colours) + len(mask), 0, 0, 0, 0) + colours + mask


def icon(picture):
    images = [(png if n == AS_PNG else bitmap)(scale(picture, n)) for n in SIZES]
    out, at = struct.pack("<HHH", 0, 1, len(SIZES)), 6 + 16 * len(SIZES)
    for n, image in zip(SIZES, images):
        out += struct.pack("<BBBBHHII", n & 255, n & 255, 0, 0, 1, 32, len(image), at)     # 0 = 256
        at += len(image)
    return out + b"".join(images)


def main(args):
    if len(args) != 2:
        raise SystemExit(__doc__)
    rom = Rom(args[1])          # checked by tools/assets.py, and maybe changed
    with open(args[0], "wb") as f:
        f.write(icon(tank(rom)))


if __name__ == "__main__":
    main(sys.argv[1:])
