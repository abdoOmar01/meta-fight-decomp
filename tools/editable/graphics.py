"""graphics/NN.png: the pictures of the game in 4 shades, 256 tiles of 8 x 8 pixels in each file."""
import os
import re

from . import png, tiled
from .common import Mistake, write

HERE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BANKS, SIZE = 32, 128
SHADES = [(0, 0, 0), (90, 90, 90), (170, 170, 170), (255, 255, 255)]
TALL = 16                       # seen from above, sprites are 8 x 16: here two tiles on top of each other belong together

ABOUT = """The files 00-31 are the pictures of the game: 128 x 128 pixels in the 4 shades that are in them.
The colours come from map/areas.yaml and colors.yaml: the darkest shade is the background, or transparent.

 00-06  seen from the side: tank, pilot, shots, enemies. The game shows one of these files at a time,
        so what is in several of them (as the tank) must be changed in each
 07     the letters of the menus
 08-15  blocks of the areas 1-8, seen from the side
 16     seen from above: the pilot and the enemies. Two tiles on top of each other are one picture of 8 x 16 pixels
 17-20  blocks of the areas, seen from above
 21     the screen where a special weapon is chosen
 22     title
 23     credits
 24-28  bosses
 29-30  story: background, faces
 31     the end: the base sinks
map/areas.yaml says which area uses which file.
"""


def name(bank):
    return "graphics/%02d.png" % bank


def system_colours():
    """-> the 64 colours of the NES as (red, green, blue), the same that the game shows"""
    with open(os.path.join(HERE, "runtime", "ppu.c"), encoding="utf-8") as f:
        table = re.search(r"nes_rgb\[64\] = \{(.*?)\};", f.read(), re.S)[1]
    return [tuple(bytes.fromhex(x)) for x in re.findall(r"0x([0-9A-Fa-f]{6})", table)]


SPREAD = [bytes(b >> (7 - x) & 1 for x in range(8)) for b in range(256)]


def tile(chr_, bank, n):
    """-> 8 lines of 8 numbers 0-3"""
    d = chr_[bank * 4096 + n * 16:][:16]
    return [bytes(a | b << 1 for a, b in zip(SPREAD[d[y]], SPREAD[d[y + 8]])) for y in range(8)]


def place(bank, n):
    """column and row of a tile in the picture"""
    if bank == TALL:
        return n >> 1 & 15, (n >> 5) * 2 + (n & 1)
    return n & 15, n >> 4


def pixels(chr_, bank):
    rows = [bytearray(SIZE) for _ in range(SIZE)]
    for n in range(256):
        x, y = place(bank, n)
        for k, line in enumerate(tile(chr_, bank, n)):
            rows[y * 8 + k][x * 8:x * 8 + 8] = line
    return rows


def from_pixels(rows, bank):
    out = bytearray(4096)
    for n in range(256):
        x, y = place(bank, n)
        for k in range(8):
            line = rows[y * 8 + k][x * 8:x * 8 + 8]
            out[n * 16 + k] = sum((v & 1) << (7 - i) for i, v in enumerate(line))
            out[n * 16 + k + 8] = sum((v >> 1) << (7 - i) for i, v in enumerate(line))
    return bytes(out)


def save_coloured(img, folder, file, bank, colours):
    """a tileset with all tiles of a bank in each of the 4 palettes, one below the other"""
    rows = []
    for p in range(4):
        four = bytes([colours[0] & 63] + [c & 63 for c in colours[p * 4 + 1:p * 4 + 4]])
        for y in range(0, 256, 16):
            tiles = [tile(img.chr, bank, y + x) for x in range(16)]
            rows += [b"".join(t[k].translate(four + bytes(252)) for t in tiles) for k in range(8)]
    png.save(folder, file + ".png", SIZE, rows, system_colours())
    tiled.save_tileset(folder, file + ".tsx", os.path.basename(file) + ".png", 8, 16, 1024)


def unpack(img, folder):
    for bank in range(BANKS):
        png.save(folder, name(bank), SIZE, pixels(img.chr, bank), SHADES)
    write(folder, "graphics/about.txt", ABOUT)


def pack(img, folder):
    shades = {c: i for i, c in enumerate(SHADES)}
    for bank in range(BANKS):
        w, h, p = png.load(folder, name(bank))
        if (w, h) != (SIZE, SIZE):
            raise Mistake("%s: the size must stay %d x %d" % (name(bank), SIZE, SIZE))
        try:
            numbers = bytes(shades[c] for c in p)
        except KeyError as e:
            i = p.index(e.args[0])
            raise Mistake("%s: only the 4 shades of the file can be used, not #%02X%02X%02X as at x %d, y %d" % (
                (name(bank),) + e.args[0] + (i % SIZE, i // SIZE)))
        img.chr[bank * 4096:bank * 4096 + 4096] = from_pixels([numbers[y:y + SIZE] for y in range(0, SIZE * SIZE, SIZE)], bank)


def check(img):
    bad = [b for b in range(BANKS) if from_pixels(pixels(img.chr, b), b) != img.chr[b * 4096:b * 4096 + 4096]]
    if bad:
        print("graphics", bad)
    return len(bad)
