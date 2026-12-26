"""screens/NN_name.tmx: the pictures that are not part of the map: title, story, bosses...

In the ROM they are packed, see unpack_picture() in src/vram.c: a name table of 32 x 30 tiles and 64 bytes with the
colours of 2 x 2 tiles each; some have two of these side by side. The last picture is a list of rows instead, see
show_last_screen() in src/ending.c.
"""
from . import graphics, tiled
from .common import FIXED, Mistake

BANK, TABLE = 2, 2
LAST = 11                       # number of the last picture
LAST_POINTER = 0xE64C
WIDTH, HEIGHT, PAGE = 32, 30, 0x400

# name, graphics, where its colours are: bank, address, how many; 4 are for all palettes
SCREENS = [("weapons", 21, FIXED, 0xE304, 16), ("story", 29, FIXED, 0xE03D, 16), ("title", 22, FIXED, 0xDF66, 16),
           ("boss_2_6", 24, 3, 0x95CD, 4), ("boss_4_7", 24, 3, 0x95D5, 4), ("boss_1", 25, 3, 0x95C9, 4), ("boss_3", 25, 3, 0x9B54, 16),
           ("boss_5", 26, 3, 0x95D9, 4), ("sea", 31, FIXED, 0xDD06, 16), ("boss_8", 27, 3, 0xA257, 16), ("last_boss", 28, 3, 0xA520, 16),
           ("last_picture", 23, FIXED, 0xE620, 16)]


def file_name(n):
    return "screens/%02d_%s" % (n, SCREENS[n][0])


def unpacked(img, a):
    """-> name tables, bytes in use"""
    out, start = bytearray(), a
    while True:
        n = img.byte(BANK, a)
        a += 1
        if not n:
            return bytes(out), a - start
        if n & 0x80:
            n = n & 0x7F or 0x80
            out += img.read(BANK, a, n)
            a += n
        else:
            out += bytes([img.byte(BANK, a)]) * n
            a += 1


def packed(data):
    out, plain, i = bytearray(), bytearray(), 0

    def flush():
        while plain:
            part = plain[:127]
            out.append(0x80 | len(part))
            out.extend(part)
            del plain[:127]
    while i < len(data):
        n = 1
        while n < 127 and i + n < len(data) and data[i + n] == data[i]:
            n += 1
        # two equal ones are only worth it if there is nothing to go on with
        if n > 2 or n == 2 and not plain:
            flush()
            out += bytes([n, data[i]])
        else:
            plain += data[i:i + n]
        i += n
    flush()
    return bytes(out + b"\0")


def read_last(img):
    """-> name table, bytes in use. One of the colours in the ROM is $FF, which ends its row too early: what comes behind
    it is taken for another row, at an address where it does nothing."""
    a = start = img.word(FIXED, LAST_POINTER)
    out = bytearray(PAGE)
    while img.byte(FIXED, a + 1):
        at = img.word(FIXED, a) - 0x2000
        a += 2
        while img.byte(FIXED, a) != 0xFF:
            if 0 <= at < PAGE:
                out[at] = img.byte(FIXED, a)
            at += 1
            a += 1
        a += 1
    return bytes(out), a + 2 - start


def packed_last(data):
    out = bytearray()
    for a in range(0, PAGE, 32):
        row = data[a:a + 32]
        used = [i for i, t in enumerate(row) if t]
        if not used:
            continue
        # a gap costs 3 bytes
        parts = [[used[0], used[0]]]
        for i in used[1:]:
            if i - parts[-1][1] > 4:
                parts.append([i, i])
            parts[-1][1] = i
        for first, last in parts:
            out += (0x2000 + a + first).to_bytes(2, "little") + row[first:last + 1] + b"\xFF"
    return bytes(out + b"\0\0")


def read(img, n):
    if n == LAST:
        return read_last(img)
    table = img.word(BANK, 0x8000 + 2 * TABLE)
    return unpacked(img, img.word(BANK, table + 2 * n))


def colour_place(x, y):
    """tile -> byte in the 64, bits"""
    return (y >> 2) * 8 + (x >> 2), (y & 2) * 2 + (x & 2)


def unpack(img, folder):
    for n in range(len(SCREENS)):
        data = read(img, n)[0]
        rows = []
        for y in range(HEIGHT):
            row = []
            for p in range(0, len(data), PAGE):
                for x in range(WIDTH):
                    at, bit = colour_place(x, y)
                    row.append(1 + (data[p + 0x3C0 + at] >> bit & 3) * 256 + data[p + y * WIDTH + x])
            rows.append(row)
        name = file_name(n)
        tiled.save_map(folder, name + ".tmx", (len(rows[0]), HEIGHT), 8, [(1, "pictures/%02d_%s.tsx" % (n, SCREENS[n][0]))], [("tiles", rows, {})])


def pack(img, folder):
    sizes, was, new = {}, {}, {}
    table = img.word(BANK, 0x8000 + 2 * TABLE)
    for n in range(len(SCREENS)):
        old, used = read(img, n)
        name, pages = file_name(n), len(old) // PAGE
        rows = tiled.Map(folder, name + ".tmx").must_be((WIDTH * pages, HEIGHT)).tiles("tiles", "%02d_%s.tsx" % (n, SCREENS[n][0]))
        data = bytearray(old)
        for y in range(HEIGHT):
            for x, t in enumerate(rows[y]):
                p = x // WIDTH * PAGE
                at, bit = colour_place(x % WIDTH, y)
                if rows[y & ~1][x & ~1] >> 8 != t >> 8:
                    raise Mistake("%s.tmx: the 2 x 2 tiles at columns %d-%d, rows %d-%d must have the same colours, so all of the same "
                                  "quarter of the tileset" % (name, x & ~1, x | 1, y & ~1, y | 1))
                if n == LAST and t & 255 == 255:
                    raise Mistake("%s.tmx: column %d, row %d: this picture cannot have the last tile of a quarter" % (name, x, y))
                data[p + y * WIDTH + x % WIDTH] = t & 255
                data[p + 0x3C0 + at] = data[p + 0x3C0 + at] & ~(3 << bit) | (t >> 8) << bit
        if bytes(data) == old:
            continue
        if n == LAST:
            if 0xFF in data[0x3C0:]:
                raise Mistake("%s.tmx: 4 x 4 tiles at columns and rows that can be divided by 4 cannot all have the last colours" % name)
            blob = packed_last(data)
            a = img.arrange(FIXED, {n: len(blob)}, {n: (img.word(FIXED, LAST_POINTER), used)})
            if isinstance(a, int):
                raise Mistake("%s.tmx: no room, %d bytes are missing. Make it simpler" % (name, a))
            img.put(FIXED, a[n], blob)
            img.put_word(FIXED, LAST_POINTER, a[n])
        else:
            new[n] = packed(bytes(data))
            sizes[n], was[n] = len(new[n]), (img.word(BANK, table + 2 * n), used)
    at = img.arrange(BANK, sizes, was)
    if isinstance(at, int):
        raise Mistake("screens: no room, %d bytes are missing. Make them simpler: rows of the same tile need the least" % at)
    for n, a in at.items():
        img.put(BANK, a, new[n])
        img.put_word(BANK, table + 2 * n, a)


def redraw(img, folder):
    for n, (name, bank, code, at, count) in enumerate(SCREENS):
        colours = img.read(code, at, count)
        graphics.save_coloured(img, folder, "screens/pictures/%02d_%s" % (n, name), bank, colours * (16 // count))


def check(img):
    bad = 0
    for n in range(len(SCREENS)):
        data, used = read(img, n)
        if n < LAST:
            again = packed(data)
            other = type(img)(img)
            other.put(BANK, 0x8000, bytes(0x4000))
            other.put(BANK, 0x8000, again)
            same = unpacked(other, 0x8000)[0] == data
        else:
            again, same = packed_last(data), True
        if not same or len(again) > used:
            print("%s: %d bytes when packed anew, %d in the ROM" % (file_name(n), len(again), used))
            bad += not same
    return bad
