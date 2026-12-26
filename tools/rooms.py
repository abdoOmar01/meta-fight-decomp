"""The world: 16 areas (0-7 seen from above, 8-15 from the side) of 128 x 128 blocks of 16 x 16 pixels.

  python tools/rooms.py               list the rooms of every area
  python tools/rooms.py AREA OUT.png  picture of a whole area, walls in red (needs Pillow)

An area is packed in four steps (7:D84F): 32 x 32 parts of 4 x 4 blocks -> 2 x 2 -> a block -> 4 tiles.
It is divided into 8 x 8 screens of 16 x 16 blocks, which begin 2 blocks to the right of and below
the multiples of 16. Bits tell between which screens there is a wall (7:CC68); a room is what is
connected. The camera shows 15 of the 16 lines, without half a block above and below.
"""
import functools
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rom import DEFAULT_ROM, FIXED_BANK, Rom  # noqa: E402

SIZE, SCREENS, SCREEN, OFFSET = 128, 8, 16, 2
AREA_HEADERS, AREA_WALLS = 0xC93C, 0xC94C       # per area: bank << 4 | number in the bank's list
CHR_BG, DOORS = 0xC627, 0xEAD0


def map_rom():
    """the ROM image whose maps count: with changes from assets/, if MAP_ROM names it"""
    return Rom(os.environ.get("MAP_ROM", DEFAULT_ROM))


def table(rom, code):
    bank = code >> 4
    return bank, rom.word(bank, 0x8000 + 2 * (code & 15))


class Area:
    def __init__(self, rom, number):
        self.rom, self.number = rom, number
        self.bank, head = table(rom, rom.byte(FIXED_BANK, AREA_HEADERS + number))
        w = [rom.word(self.bank, head + 2 * i) for i in range(6)]
        self.palette, self.kinds, self.tiles, self.pairs, self.quads, self.parts = w
        self.walls_at = table(rom, rom.byte(FIXED_BANK, AREA_WALLS + number))
        self.chr_bank = rom.byte(FIXED_BANK, CHR_BG + number)

    def byte(self, a):
        return self.rom.byte(self.bank, a)

    @functools.lru_cache(None)
    def block(self, x, y):
        """number of the block at x, y"""
        x, y = x & 127, y & 127
        if self.number in self.rom.big:
            return self.rom.big[self.number][y * SIZE + x]
        n = self.byte(self.parts + (y >> 2) * 32 + (x >> 2))
        n = self.byte(self.quads + 4 * n + (y >> 1 & 1) * 2 + (x >> 1 & 1))
        return self.byte(self.pairs + 4 * n + (y & 1) * 2 + (x & 1))

    def kind(self, n):
        """b0-1 = palette, b7 = solid, others: water, ladder, ..."""
        return self.byte(self.kinds + n)

    def tile(self, n, i):
        return self.byte(self.tiles + 4 * n + i)

    def _wall(self, row, bit):
        b, a = self.walls_at
        return self.rom.byte(b, a + row) >> (7 - (bit & 7)) & 1

    def wall_left(self, sx, sy):
        return self._wall(8 + (sy & 7), sx)

    def wall_above(self, sx, sy):
        return self._wall(sy & 7, sx)

    @functools.lru_cache(None)
    def rooms(self):
        """-> list of sorted lists of screens (sx, sy)"""
        seen, out = set(), []
        for start in ((x, y) for y in range(SCREENS) for x in range(SCREENS)):
            if start in seen:
                continue
            seen.add(start)
            room, work = [], [start]
            while work:
                x, y = work.pop()
                room.append((x, y))
                for n, wall in (((x - 1, y), self.wall_left(x, y)), ((x + 1, y), self.wall_left(x + 1, y)),
                                ((x, y - 1), self.wall_above(x, y)), ((x, y + 1), self.wall_above(x, y + 1))):
                    n = n[0] & 7, n[1] & 7
                    if not wall and n not in seen:
                        seen.add(n)
                        work.append(n)
            out.append(sorted(room))
        return out

    def screen_blocks(self, sx, sy):
        return [[self.block(sx * 16 + OFFSET + x, sy * 16 + OFFSET + y) for x in range(16)] for y in range(16)]


def doors(rom):
    """-> list of (area, x, y); each even one leads to the next and back"""
    lists = [rom.word(FIXED_BANK, rom.word(FIXED_BANK, DOORS) + 2 * i) for i in range(3)]
    n = lists[1] - lists[0]
    return [tuple(rom.byte(FIXED_BANK, l + i) for l in lists) for i in range(n)]


START, BOSS_PLACES = 0xC973, 0xC4AF     # x and y per area


def places(rom):
    """-> doors, where each area begins, where its boss is: everything that shows a room is in use"""
    out = doors(rom)
    out += [(a, rom.byte(FIXED_BANK, START + 2 * a), rom.byte(FIXED_BANK, START + 2 * a + 1)) for a in range(16)]
    return out + [(a, rom.byte(FIXED_BANK, BOSS_PLACES + 2 * a), rom.byte(FIXED_BANK, BOSS_PLACES + 2 * a + 1)) for a in range(8)]


def screen_of(x, y):
    return (x - OFFSET & 127) >> 4, (y - OFFSET & 127) >> 4


@functools.lru_cache(None)
def used_rooms():
    """-> list of (area number, screens)"""
    rom = map_rom()
    out, spots = [], {}
    for a, x, y in places(rom):
        spots.setdefault(a, set()).add(screen_of(x, y))
    for a in range(16):
        for room in Area(rom, a).rooms():
            if spots.get(a, set()) & set(room):
                out.append((a, room))
    return out


def standing(area, sx, sy):
    """blocks of a screen where one can stand"""
    out = []
    for y in range(sy * 16 + OFFSET, sy * 16 + OFFSET + 16):
        for x in range(sx * 16 + OFFSET, sx * 16 + OFFSET + 16):
            free = not area.kind(area.block(x, y)) & 0x80
            if free and (area.number < 8 or area.kind(area.block(x, y + 1)) & 0x80 and not area.kind(area.block(x, y - 1)) & 0x80):
                out.append((x & 127, y & 127))
    return out


def warp(area, x, y, frame, foot=False):
    """options for the game: at this frame it goes on from a checkpoint at this place"""
    top = area < 8
    p = {0x3F5: 0x80, 0x3F6: x, 0x3F7: 0x80, 0x3F8: y, 0x3F9: area, 0x3FA: 0 if foot else 0xFF,
         0x360: 0x1B if foot and not top else 3, 0xDD: 9, 0xB7: 2, 0xC5: 0, 0x15: 0x40, 0xB6: 0}
    return " ".join("--poke %X=%X@%d-%d" % (k, v, frame, frame) for k, v in p.items())


def picture(area):
    from PIL import Image, ImageDraw
    grey = [(0, 0, 0), (90, 90, 90), (170, 170, 170), (255, 255, 255)]
    chars = area.rom.chr[area.chr_bank * 0x1000:]
    blocks = {}

    def draw(n):
        im = Image.new("RGB", (16, 16))
        for i in range(4):
            t = area.tile(n, i) * 16
            for y in range(8):
                for x in range(8):
                    p = (chars[t + y] >> (7 - x) & 1) | (chars[t + y + 8] >> (7 - x) & 1) << 1
                    im.putpixel((i % 2 * 8 + x, i // 2 * 8 + y), grey[p])
        return im
    out = Image.new("RGB", (SIZE * 16, SIZE * 16))
    for y in range(SIZE):
        for x in range(SIZE):
            n = area.block(x, y)
            if n not in blocks:
                blocks[n] = draw(n)
            out.paste(blocks[n], (x * 16, y * 16))
    d = ImageDraw.Draw(out)
    for sy in range(8):
        for sx in range(8):
            x, y = (sx * 16 + 2) * 16, (sy * 16 + 2) * 16
            if area.wall_left(sx, sy):
                d.line((x, y, x, y + 256), fill=(255, 0, 0), width=4)
            if area.wall_above(sx, sy):
                d.line((x, y, x + 256, y), fill=(255, 0, 0), width=4)
    return out


def main():
    rom = map_rom()
    if len(sys.argv) > 2:
        picture(Area(rom, int(sys.argv[1]))).save(sys.argv[2])
        return
    for a in range(16):
        area = Area(rom, a)
        print("area %2d: %d rooms, %s" % (a, len(area.rooms()), " ".join(str(len(r)) for r in area.rooms())))
    used = used_rooms()
    print("%d doors, %d rooms in use with %d screens" % (len(doors(rom)), len(used), sum(len(r) for _, r in used)))


if __name__ == "__main__":
    main()
