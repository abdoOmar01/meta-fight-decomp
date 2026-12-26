"""The 16 areas as maps for Tiled.

    map/area1_side.tmx ...      an area: 128 x 128 blocks, its walls between rooms, enemies, items, doors
    map/blocks/area1_side.tmx   the blocks of an area: 2 x 2 tiles each
    map/blocks/area1_side.yaml  ...and what they do
    map/areas.yaml              colours, and which graphics belong to an area
    map/pictures/               pictures of all that for Tiled. The build does not read them;
                                `tools/assets.py redraw` makes them again after changes.

The format in the ROM is described in tools/rooms.py and src/map.c. The game packs four blocks into a group and four of
these into a larger one; that is done here again when a map was changed. An area that has grown too much for its bank
moves to an additional one. The game cannot count more than 256 different groups: such a map is only possible in the
Windows program, which gets it as it is (big_maps in src/map.c).
"""
import re

from . import graphics, png, tiled
from .common import FIXED, Image, Mistake, Record, load, records, scalar, write
from .names import AREAS, AREA_NAMES, LISTED, MOST_LISTED, kind_of, name_of, number_of, view

WIDTH, SCREEN, OFFSET = 128, 16, 2      # blocks; screens begin 2 blocks after the multiples of 16
HEADERS, WALLS = 0xC93C, 0xC94C         # per area: bank << 4 | number in the bank's list
BACKGROUNDS, SPRITES, BOSS_BACKGROUNDS, BOSS_SCREENS, MUSIC = 0xC627, 0xC637, 0xC647, 0xC677, 0xCD48
STARTS, BOSS_PLACES, DOORS = 0xC973, 0xC4AF, 0xEAD0
LIST_BANK, LIST_TABLE = 2, 3
MOST_ENTRIES, MOST_DOORS = 250, 128
GROUPS = 256                            # different ones an area can have

BITS = {"side": {"solid": 0x80, "breakable": 0xC0, "water": 0x40, "ladder": 0x20, "hurts": 0x10, "door": 0x08, "bit2": 0x04},
        "above": {"solid": 0x80, "breakable": 0xC0, "bit6": 0x40, "bit5": 0x20, "water": 0x10, "door": 0x08, "roof": 0x04}}
MEANINGS = {"side": """#   solid       a wall, or ground
#   breakable   the same, but the third gun destroys it
#   water       here the tank is slow, and fish can swim
#   ladder      the pilot can climb it
#   hurts       acid, spikes; together with bit2 it kills at once
#   door        leads to the place that map/%s.tmx says; together with bit2 only sideways
""", "above": """#   solid       a wall
#   breakable   the same, but shots destroy it
#   water       costs energy; together with roof the pilot drowns. In area 5 that is ice
#   door        leads to the place that map/%s.tmx says
#   roof        hides the pilot
#   bit5, bit6  not used by themselves
"""}


# ---- an area in the ROM ----
class Area:
    """what is in the files about one area, whichever way it is stored"""

    def __init__(self, number, colours, tiles, kinds, rows, walls):
        self.number = number
        self.colours, self.tiles, self.kinds = colours, tiles, kinds    # tiles: 4 for each block
        self.rows, self.walls = rows, walls                             # rows of 128 blocks; 16 bytes


class Tables:
    """where the parts of an area are"""

    def __init__(self, img, number):
        self.number = number
        code, wall_code = img.byte(FIXED, HEADERS + number), img.byte(FIXED, WALLS + number)
        self.bank, self.entry = code >> 4, 0x8000 + 2 * (code & 15)
        self.wall_bank, self.wall_entry = wall_code >> 4, 0x8000 + 2 * (wall_code & 15)
        self.head, self.walls = img.word(self.bank, self.entry), img.word(self.wall_bank, self.wall_entry)
        self.colours, self.kinds, self.tiles, self.pairs, self.quads, self.parts = (img.word(self.bank, self.head + 2 * i) for i in range(6))
        # the next thing in this bank after the properties of the blocks. Only what the areas use counts: the list at the
        # beginning of a bank does not say how long it is
        codes = [img.byte(FIXED, table + n) for table in (HEADERS, WALLS) for n in range(AREAS)]
        listed = [img.word(self.bank, 0x8000 + 2 * (c & 15)) for c in codes if c >> 4 == self.bank]
        after = min((w for w in listed + [self.walls] if w > self.kinds), default=0xC000)
        self.count = min((self.pairs - self.tiles) // 4, after - self.kinds)
        self.height = min(32, (min(w for w in (self.kinds, self.walls) if w > self.parts) - self.parts) // 32) * 4
        self.end = max(self.kinds + self.count, self.walls + 16)


class TooManyGroups(Mistake):
    pass


def read_area(img, number):
    t = Tables(img, number)
    d = lambda a, n: img.read(t.bank, a, n)
    parts, quads, pairs = d(t.parts, t.height * 8), d(t.quads, 1024), d(t.pairs, 1024)
    rows = []
    for y in range(t.height):
        row = bytearray()
        for x in range(WIDTH):
            n = quads[4 * parts[(y >> 2) * 32 + (x >> 2)] + (y >> 1 & 1) * 2 + (x >> 1 & 1)]
            row.append(pairs[4 * n + (y & 1) * 2 + (x & 1)])
        rows.append(bytes(row))
    if number in img.big:
        rows = [img.big[number][y * WIDTH:(y + 1) * WIDTH] for y in range(t.height)]
    return Area(number, d(t.colours, 16), d(t.tiles, t.count * 4), d(t.kinds, t.count), rows, img.read(t.wall_bank, t.walls, 16))


def packed(area):
    """-> everything about an area in one piece, with addresses from 0 on, and where the walls are in it"""
    def groups(rows, what):
        """2 x 2 of them become one -> the table, rows of numbers in it"""
        seen, out = {}, []
        for y in range(0, len(rows), 2):
            line = bytearray()
            for x in range(0, len(rows[0]), 2):
                four = bytes((rows[y][x], rows[y][x + 1], rows[y + 1][x], rows[y + 1][x + 1]))
                if seen.setdefault(four, len(seen)) >= GROUPS:
                    raise TooManyGroups("map/%s.tmx: too many different places. A ROM image can only have %d different groups of %s "
                                        "blocks, at columns and rows that can be divided by %d. Repeat some of them, or empty rooms "
                                        "that nobody sees. The Windows program does not have this limit" % (
                                            AREA_NAMES[area.number], GROUPS, what, 2 if what[0] == "2" else 4))
                line.append(seen[four])
            out.append(bytes(line))
        return b"".join(seen), out
    pairs, rows = groups(area.rows, "2 x 2")
    quads, rows = groups(rows, "4 x 4")
    pieces = [bytes(12), area.colours, area.tiles, pairs, quads, b"".join(rows), area.walls, area.kinds]
    at = [sum(map(len, pieces[:i])) for i in range(len(pieces))]
    head = b"".join((at[i]).to_bytes(2, "little") for i in (1, 7, 2, 3, 4, 5))
    return head + b"".join(pieces[1:]), at[6]


def moved(blob, address):
    """the six addresses at its beginning become real ones"""
    words = [int.from_bytes(blob[i:i + 2], "little") + address for i in range(0, 12, 2)]
    return b"".join(w.to_bytes(2, "little") for w in words) + blob[12:]


def store(img, areas):
    """writes the areas that are different from the ROM"""
    blobs, tables = {}, {area.number: Tables(img, area.number) for area in areas}
    same = {}
    for area in areas:
        old = read_area(img, area.number)
        same[area.number] = area.rows == old.rows and len(area.kinds) == len(old.kinds)
    moving = {tables[n].bank for n in same if not same[n]}
    for area in areas:
        n = area.number
        t = tables[n]
        # some have a gap behind their tiles: how many blocks they have can only be seen from what comes next in the bank
        if same[n] and (t.bank not in moving or t.pairs - t.tiles == 4 * t.count):
            img.put(t.bank, t.colours, area.colours)
            img.put(t.bank, t.tiles, area.tiles)
            img.put(t.bank, t.kinds, area.kinds)
            img.put(t.wall_bank, t.walls, area.walls)
        else:
            img.big.pop(n, None)
            try:
                blobs[n] = packed(area)
            except TooManyGroups:
                if not img.for_windows:
                    raise
                img.big[n] = b"".join(area.rows) + bytes(WIDTH * (WIDTH - len(area.rows)))
                empty = [bytes(WIDTH)] * len(area.rows)
                blobs[n] = packed(Area(n, area.colours, area.tiles, area.kinds, empty, area.walls))
    outside = []
    for bank in sorted({tables[n].bank for n in blobs}):
        here = [n for n in blobs if tables[n].bank == bank]
        was = {n: (tables[n].head, tables[n].end - tables[n].head) for n in here}
        while True:
            at = img.arrange(bank, {n: len(blobs[n][0]) for n in here}, was)
            if not isinstance(at, int):
                break
            # no room: the one that has grown most moves out
            n = max(here, key=lambda n: len(blobs[n][0]) - was[n][1])
            here.remove(n)
            outside.append(n)
        for n, a in at.items():
            blob, walls = blobs[n]
            img.put(bank, a, moved(blob, a))
            img.put_word(bank, tables[n].entry, a)
            img.put_word(bank, tables[n].wall_entry, a + walls)
    if outside:
        img.more_banks()
    bank, listed, a = 8, 0, 0x8020
    for n in sorted(outside):
        blob, walls = blobs[n]
        if listed == 16 or a + len(blob) > 0xBFE0:
            bank, listed, a = bank + 1, 0, 0x8020
        img.put(bank, a, moved(blob, a))
        for table, target in ((HEADERS, a), (WALLS, a + walls)):
            img.put_word(bank, 0x8000 + 2 * listed, target)
            img.put(FIXED, table + n, bytes([bank << 4 | listed]))
            listed += 1
        a += len(blob)


# ---- enemies, doors, places ----
def read_list(img, area):
    """-> [(type, column, row)], address, bytes in use"""
    table = img.word(LIST_BANK, 0x8000 + 2 * LIST_TABLE)
    head = img.word(LIST_BANK, table + 2 * area)
    types, columns, rows = (img.word(LIST_BANK, head + 2 * i) for i in range(3))
    out = []
    while not img.byte(LIST_BANK, types + len(out)) & 0x80:
        i = len(out)
        out.append(tuple(img.byte(LIST_BANK, a + i) for a in (types, columns, rows)))
    return out, head, rows + len(out) - head


def store_lists(img, lists):
    table, sizes, was = img.word(LIST_BANK, 0x8000 + 2 * LIST_TABLE), {}, {}
    for area, new in enumerate(lists):
        old, head, size = read_list(img, area)
        if new != old:
            was[area], sizes[area] = (head, size), 7 + 3 * len(new)
    at = img.arrange(LIST_BANK, sizes, was)
    if isinstance(at, int):
        raise Mistake("map: no room, there are %d enemies and items too many in all areas together" % ((at + 2) // 3))
    for area, a in at.items():
        n = len(lists[area])
        head = b"".join((a + 6 + k).to_bytes(2, "little") for k in (0, n + 1, 2 * n + 1))
        types, columns, rows = (bytes(e[i] for e in lists[area]) for i in range(3))
        img.put(LIST_BANK, a, head + types + b"\xFF" + columns + rows)
        img.put_word(LIST_BANK, table + 2 * area, a)


def read_doors(img):
    """-> [(area, column, row)]; each even one leads to the next and back"""
    lists = img.word(FIXED, DOORS)
    areas, columns, rows = (img.word(FIXED, lists + 2 * i) for i in range(3))
    return [tuple(img.byte(FIXED, a + i) for a in (areas, columns, rows)) for i in range(columns - areas)]


def store_doors(img, doors):
    old = read_doors(img)
    if doors == old:
        return
    at = img.arrange(FIXED, {"doors": 6 + 3 * len(doors)}, {"doors": (img.word(FIXED, DOORS), 6 + 3 * len(old))})
    if isinstance(at, int):
        raise Mistake("map: no room for so many doors, %d bytes are missing" % at)
    a, n = at["doors"], len(doors)
    img.put(FIXED, a, b"".join((a + 6 + n * i).to_bytes(2, "little") for i in range(3)) + b"".join(bytes(d[i] for d in doors) for i in range(3)))
    img.put_word(FIXED, DOORS, a)


# ---- unpacking ----
AREAS_HEAD = """# The areas: those with "above" are seen from above, the others from the side.
#
# colors     4 times 4 colours of the NES (0x00-0x3F) for the blocks. The first of all is the background; 0x0F is black.
# graphics   the file in graphics/ with the pictures of the blocks
# sprites    the file with the pictures of the tank, the pilot and the enemies

areas:
"""
MORE_HEAD = """
# Both parts of an area have the same music: a number of a file in music/.
# boss_graphics and boss_screen: what the boss is made of, a file in graphics/ and one in screens/.
more:
"""


def unpack(img, folder):
    text = [AREAS_HEAD]
    doors = read_doors(img)
    for n in range(AREAS):
        area = read_area(img, n)
        text.append("- {area: %s, colors: [%s], graphics: %d, sprites: %d}\n" % (
            AREA_NAMES[n], ", ".join("0x%02X" % c for c in area.colours), img.byte(FIXED, BACKGROUNDS + n), img.byte(FIXED, SPRITES + n)))
        unpack_blocks(folder, area)
        unpack_map(img, folder, area, doors)
    text.append(MORE_HEAD)
    for n in range(8):
        text.append("- {area: %d, music: 0x%02X, boss_graphics: %d, boss_screen: %d}\n" % (
            n + 1, img.byte(FIXED, MUSIC + n), img.byte(FIXED, BOSS_BACKGROUNDS + n), img.byte(FIXED, BOSS_SCREENS + n)))
    write(folder, "map/areas.yaml", "".join(text))


def flags(kind, names):
    out, rest = [], kind & 0xFC
    if rest & 0xC0 == 0xC0:
        out, rest = ["breakable"], rest & 0x3F
    return out + [n for n, b in names.items() if n != "breakable" and rest & b]


def unpack_blocks(folder, area):
    name = AREA_NAMES[area.number]
    rows = [[0] * 32 for _ in range(32)]
    for i, t in enumerate(area.tiles):
        block = i >> 2
        rows[block // 16 * 2 + (i >> 1 & 1)][block % 16 * 2 + (i & 1)] = 1 + (area.kinds[block] & 3) * 256 + t
    tiled.save_map(folder, "map/blocks/%s.tmx" % name, (32, 32), 8, [(1, "../pictures/tiles_%s.tsx" % name)], [("tiles", rows, {})])
    names = BITS[view(area.number)]
    text = ["# What the blocks of %s.tmx do. They are counted from the left, 16 in a row, from 0 on.\n#\n" % name,
            MEANINGS[view(area.number)] % name,
            "#\n# Blocks that are not in this list are just a background. The colours of a block come from its tiles in %s.tmx.\n\n" % name]
    text += ["- {block: %d, is: %s}\n" % (n, scalar(flags(k, names))) for n, k in enumerate(area.kinds) if k & 0xFC]
    write(folder, "map/blocks/%s.yaml" % name, "".join(text))


def wall_bits(walls, sx, sy):
    """-> 0 none, 1 above, 2 left, 3 both"""
    return (walls[sy] >> (7 - sx) & 1) | (walls[8 + sy] >> (7 - sx) & 1) << 1


def unpack_map(img, folder, area, doors):
    n, name, height = area.number, AREA_NAMES[area.number], len(area.rows)
    walls = [[0] * WIDTH for _ in range(height)]
    for sy in range(8):
        for sx in range(8):
            if sy * SCREEN + OFFSET < height and wall_bits(area.walls, sx, sy):
                walls[sy * SCREEN + OFFSET][sx * SCREEN + OFFSET] = 256 + wall_bits(area.walls, sx, sy)
    names = LISTED[view(n)]
    things = [(kind_of(t), name_of(names, t), x, y) for t, x, y in read_list(img, n)[0]]
    places = [("start", "start", img.byte(FIXED, STARTS + 2 * n), img.byte(FIXED, STARTS + 2 * n + 1))]
    if n < 8:
        places.append(("boss", "after the boss", img.byte(FIXED, BOSS_PLACES + 2 * n), img.byte(FIXED, BOSS_PLACES + 2 * n + 1)))
    places += [("door", "door %d%s" % (i // 2 + 1, "ab"[i & 1]), x, y) for i, (a, x, y) in enumerate(doors) if a == n]
    tiled.save_map(folder, "map/%s.tmx" % name, (WIDTH, height), 16,
                   [(1, "pictures/%s.tsx" % name), (257, "pictures/walls.tsx")],
                   [("blocks", [[1 + b for b in r] for r in area.rows], {}), ("walls", walls, {"opacity": "0.8"})],
                   [("things", "#ff4040", things), ("places", "#40ff40", places)])


# ---- back into the ROM ----
def area_number(r):
    name = r.take("area")
    if name not in AREA_NAMES:
        r.mistake("%s is not one of %s" % (scalar(name), ", ".join(AREA_NAMES)))
    return AREA_NAMES.index(name)


def pack(img, folder):
    colours, name = {}, "map/areas.yaml"
    for d in (load(folder, name) or {}).get("areas") or []:
        r = Record(d, name)
        n = area_number(r)
        r.where = "%s, %s" % (name, AREA_NAMES[n])
        if n in colours:
            r.mistake("is there twice")
        colours[n] = bytes(r.numbers("colors", 16, 63))
        img.put(FIXED, BACKGROUNDS + n, bytes([r.number("graphics", 31)]))
        img.put(FIXED, SPRITES + n, bytes([r.number("sprites", 31)]))
        r.done()
    for n, r in records(folder, name, "area", "more"):
        if not 1 <= n <= 8:
            r.mistake("there are the areas 1 to 8")
        for field, at, most in (("music", MUSIC, 0x53), ("boss_graphics", BOSS_BACKGROUNDS, 31), ("boss_screen", BOSS_SCREENS, 10)):
            img.put(FIXED, at + n - 1, bytes([r.number(field, most)]))
        r.done()
    areas, lists, doors = [], [], {}
    for n in range(AREAS):
        if n not in colours:
            raise Mistake("%s: %s is missing" % (name, AREA_NAMES[n]))
        tiles, kinds = pack_blocks(folder, n)
        area, things = pack_map(img, folder, n, doors, colours[n], tiles, kinds)
        areas.append(area)
        lists.append(things)
    store(img, areas)
    store_lists(img, lists)
    pairs = []
    for number in sorted(doors):
        both = doors[number]
        if set(both) != {"a", "b"}:
            have, = both
            raise Mistake("map/%s.tmx: door %d%s leads nowhere, there is no door %d%s in any area" % (
                AREA_NAMES[both[have][0]], number, have, number, "ba"["ab".index(have)]))
        pairs += [both["a"], both["b"]]
    if len(pairs) > 2 * MOST_DOORS:
        raise Mistake("map: there can be %d pairs of doors, not %d" % (MOST_DOORS, len(pairs) // 2))
    store_doors(img, pairs)


def pack_blocks(folder, n):
    """-> tiles, kinds"""
    file, name = "map/blocks/%s.tmx" % AREA_NAMES[n], "map/blocks/%s.yaml" % AREA_NAMES[n]
    rows = tiled.Map(folder, file).must_be((32, 32)).tiles("tiles", "tiles_%s.tsx" % AREA_NAMES[n], empty=True)
    tiles, colours, ended = bytearray(), [], None
    for b in range(256):
        four = [rows[b // 16 * 2 + (i >> 1)][b % 16 * 2 + (i & 1)] for i in range(4)]
        if four == [None] * 4:
            ended = b if ended is None else ended
            continue
        where = "%s, block %d (columns %d-%d, rows %d-%d)" % (file, b, b % 16 * 2, b % 16 * 2 + 1, b // 16 * 2, b // 16 * 2 + 1)
        if ended is not None:
            raise Mistake("%s: block %d in front of it is empty, but there cannot be gaps" % (where, ended))
        if None in four:
            raise Mistake("%s: a part of it is empty" % where)
        if len({t >> 8 for t in four}) > 1:
            raise Mistake("%s: its four tiles must have the same colours, so all of the same quarter of the tileset" % where)
        tiles += bytes(t & 255 for t in four)
        colours.append(four[0] >> 8)
    if not colours:
        raise Mistake("%s: there are no blocks" % file)
    names, kinds = BITS[view(n)], bytearray(colours)
    for b, r in records(folder, name, "block"):
        if b >= len(colours):
            r.mistake("there are only %d blocks in %s" % (len(colours), file))
        kinds[b] |= r.flags("is", names)
        r.done()
    return bytes(tiles), bytes(kinds)


def pack_map(img, folder, n, doors, colours, tiles, kinds):
    """-> Area, list of enemies; doors: number -> a or b -> place"""
    file = "map/%s.tmx" % AREA_NAMES[n]
    m = tiled.Map(folder, file)
    if m.size[0] != WIDTH or not 4 <= m.size[1] <= WIDTH or m.size[1] % 4:
        raise Mistake("%s: the map must be %d blocks wide, and up to %d high (a multiple of 4), not %d x %d" % ((file, WIDTH, WIDTH) + m.size))
    height = m.size[1]
    rows = [bytes(r) for r in m.tiles("blocks", "%s.tsx" % AREA_NAMES[n])]
    for y, row in enumerate(rows):
        for x, b in enumerate(row):
            if b >= len(kinds):
                raise Mistake("%s: column %d, row %d has block %d, but there are only %d of them in map/blocks/%s.tmx" % (
                    file, x, y, b, len(kinds), AREA_NAMES[n]))
    walls = bytearray(img.read(*wall_place(img, n), 16))
    marks = m.tiles("walls", "walls.tsx", empty=True)
    for y, row in enumerate(marks):
        for x, w in enumerate(row):
            if w is not None and (x % SCREEN != OFFSET or y % SCREEN != OFFSET):
                raise Mistake("%s, layer walls: the mark at column %d, row %d must be in the corner of a screen: at columns and rows "
                              "2, 18, 34, 50, 66, 82, 98, 114" % (file, x, y))
    for sy in range(8):
        for sx in range(8):
            if sy * SCREEN + OFFSET < height:
                w, bit = marks[sy * SCREEN + OFFSET][sx * SCREEN + OFFSET], 0x80 >> sx
                w = 0 if w is None else w + 1
                for at, on in ((sy, w & 1), (8 + sy, w & 2)):
                    walls[at] = walls[at] | bit if on else walls[at] & ~bit
    things, places, names = [], {}, LISTED[view(n)]
    for kind, name, x, y in m.objects():
        where = "%s: %r at column %d, row %d" % (file, name, x, y)
        if not (0 <= x < WIDTH and 0 <= y < height):
            raise Mistake("%s is outside of the map" % where)
        door = re.match(r"^door (\d+)([ab])$", name)
        if door:
            both = doors.setdefault(int(door[1]), {})
            if door[2] in both:
                raise Mistake("%s: this door is there twice, also in %s.tmx" % (where, AREA_NAMES[both[door[2]][0]]))
            both[door[2]] = n, x, y
        elif name == "start" or name == "after the boss" and n < 8:
            if name in places:
                raise Mistake("%s is there twice" % where)
            places[name] = x, y
        elif kind == "door" or name.startswith("door"):
            raise Mistake("%s: doors need a name like \"door 200a\", and the one it leads to \"door 200b\"" % where)
        else:
            things.append((number_of(names, name, MOST_LISTED - 1, where), x, y))
    if len(things) > MOST_ENTRIES:
        raise Mistake("%s: %d enemies and items, there can be %d" % (file, len(things), MOST_ENTRIES))
    for name, at in [("start", STARTS)] + [("after the boss", BOSS_PLACES)] * (n < 8):
        if name not in places:
            raise Mistake("%s: the place %r is missing" % (file, name))
        img.put(FIXED, at + 2 * n, bytes(places[name]))
    return Area(n, colours, tiles, kinds, rows, bytes(walls)), things


def wall_place(img, n):
    t = Tables(img, n)
    return t.wall_bank, t.walls


# ---- pictures for Tiled ----
def redraw(img, folder):
    """img: with all changes"""
    clear, red = (0, 0, 0, 0), (255, 40, 40, 255)
    side = SCREEN * 16
    sheet = [bytearray(side * 3) for _ in range(side)]
    for i in range(3):
        if (i + 1) & 1:
            for y in range(5):
                sheet[y][i * side:(i + 1) * side] = b"\1" * side
        if (i + 1) & 2:
            for y in range(side):
                sheet[y][i * side:i * side + 5] = b"\1" * 5
    png.save(folder, "map/pictures/walls.png", side * 3, sheet, [clear, red])
    tiled.save_tileset(folder, "map/pictures/walls.tsx", "walls.png", side, 3, 3, down=side - 16,
                       names={0: "wall above", 1: "wall on the left", 2: "both"})
    rgb = graphics.system_colours()
    for n in range(AREAS):
        area, name = read_area(img, n), AREA_NAMES[n]
        bank = img.byte(FIXED, BACKGROUNDS + n)
        graphics.save_coloured(img, folder, "map/pictures/tiles_%s" % name, bank, area.colours)
        rows = [bytearray(256) for _ in range(256)]
        for i, t in enumerate(area.tiles):
            b = i >> 2
            four = [area.colours[(area.kinds[b] & 3) * 4 + k if k else 0] & 63 for k in range(4)]
            x, y = b % 16 * 16 + (i & 1) * 8, b // 16 * 16 + (i >> 1 & 1) * 8
            for k, line in enumerate(graphics.tile(img.chr, bank, t)):
                rows[y + k][x:x + 8] = bytes(four[v] for v in line)
        png.save(folder, "map/pictures/%s.png" % name, 256, rows, rgb)
        tiled.save_tileset(folder, "map/pictures/%s.tsx" % name, "%s.png" % name, 16, 16, 256)


def check(img):
    """what is packed anew must contain the same as before"""
    bad = 0
    for n in range(AREAS):
        area, t = read_area(img, n), Tables(img, n)
        blob, walls = packed(area)
        other = Image(img)
        other.put(t.bank, t.head, moved(blob, t.head))
        other.put_word(t.bank, t.wall_entry, t.head + walls)
        if len(blob) > t.end - t.head or vars(read_area(other, n)) != vars(area):
            print("%s: %d bytes when packed anew, %d in the ROM" % (AREA_NAMES[n], len(blob), t.end - t.head))
            bad += 1
    return bad
