"""enemies.yaml, items.yaml, values.yaml, colors.yaml: numbers in tables that stay where they are."""
from .common import FIXED, Record, load, scalar, write
from .names import ABOVE, ITEMS, LEFT, SIDE, name_of, number_of

# the enemies: names, bank, address of the table's address
VALUES = {"side": (SIDE, 6, 0xA359), "above": (ABOVE, 3, 0xA9C5)}
GUARD = 6, 0xBC0E

ENEMIES = """# The enemies. The names are those in the maps.
#
# energy    how much it can take. The shots of the tank take %s, missiles 8
# damage    what it costs to touch it; the player has 255, the pilot loses twice as much in the side view
# leaves    what it can leave when it is destroyed: %s
# chance    how often, of 256 times
#
# The energy of the bosses, and how the enemies move, is in src/: side_enemies.c, top_enemies.c, bosses.c.
"""
ITEMS_AT = {"side": (6, 0x9D23, 0x9CFD, 0x9D06), "above": (3, 0x8D90, 0x8D6A, 0x8D73)}     # amounts, tiles, colours
ITEMS_HEAD = """# What lies around.
#
# amount    how much one gets. Energy, gun power and hover fuel: 255 is all; the others: how many, 99 is all
# tile      its picture: the first of four tiles in graphics/00.png, or of two pairs in graphics/16.png
# colors    1-3 = one of the palettes of the sprites, 4 = it glitters
"""

# name: bank, address, how many, with a sign?, what it is
TABLES = {
    "tank gun power": (6, 0x982A, 3, False, "what a shot takes: first, second, third gun"),
    "tank gun speed x": (6, 0x9777, 4, True, "for shots up, right, down, left; 16 is a pixel per frame"),
    "tank gun speed y": (6, 0x977B, 4, True, None),
    "tank jump": (6, 0x94F1, 2, True, "speed on land, in water; upwards is negative"),
    "pilot jump": (6, 0x855C, 1, True, "...of the pilot, seen from the side"),
    "missile speed": (6, 0x9898, 5, True, "up and down for a shot up, right, down, left; to the sides it is the next number"),
    "pilot walks x": (3, 0x8447, 9, True, "seen from above; nothing pressed, then up, up right, right... clockwise"),
    "pilot walks y": (3, 0x8450, 9, True, None),
    "pilot slides x": (3, 0x8459, 9, True, "the same on ice: how fast it becomes faster"),
    "pilot slides y": (3, 0x8462, 9, True, None),
    "pilot shot speed": (3, 0x8644, 5, True, "as for the missile"),
    "wave shot speed": (3, 0x87BF, 5, True, None),
    "grenade speed": (3, 0x88E1, 5, True, None),
    "credits speed": (FIXED, 0xE594, 1, False, "frames for each line of pixels"),
}
VALUES_HEAD = """# Speeds and powers. Other rules of the game are in src/: tank.c, pilot.c, top_player.c, weapons.c.

"""

COLOURS = {
    "sprites from the side": (FIXED, 0xC5D8, 12, "4 colours each for tank and pilot, enemies, shots; the first is never seen"),
    "sprites from above": (FIXED, 0xC5CC, 12, None),
    "glitter": (FIXED, 0xC55E, 8, "the colours that things that glitter go through"),
    "title": (FIXED, 0xDF66, 20, "16 for the picture, 4 for the glint"),
    "story": (FIXED, 0xE03D, 28, "16 for the picture, 12 for the face"),
    "entering": (FIXED, 0xE0C6, 4, None),
    "menus": (FIXED, 0xE1A8, 8, "4 for the text, 4 for the mark"),
    "choice of the area": (FIXED, 0xDEE0, 4, None),
    "weapons": (FIXED, 0xE304, 16, None),
    "sea": (FIXED, 0xDD06, 32, "16 for the picture, 16 for base and bird"),
    "dawn": (FIXED, 0xDD44, 32, "the first 8 colours of the sea, in 4 steps"),
    "credits": (FIXED, 0xE620, 20, "16 for the last picture, 4 for the portrait"),
    "boss bodies": (3, 0x95C9, 32, "4 for each area"),
    "boss sprites": (FIXED, 0xC5E4, 24, "3 for each area"),
    "boss of area 3": (3, 0x9B54, 16, None),
    "boss of area 8": (3, 0xA257, 16, None),
    "last boss": (3, 0xA520, 16, None),
    "last boss sprites": (3, 0xA530, 4, None),
}
COLOURS_HEAD = """# Colours of the NES, 0x00-0x3F: the first digit is how bright, the second which colour; 0x0F is black.
# Those of the areas are in map/areas.yaml.

"""


def signed(n):
    return n - 256 if n > 127 else n


def unpack(img, folder):
    guns = ", ".join(map(str, img.read(6, 0x982A, 3)))
    text = [ENEMIES % (guns, ", ".join(ITEMS))]
    for where, (names, bank, pointer) in VALUES.items():
        text.append("\n%s:\n" % where)
        at = img.word(bank, pointer)
        for n, name in enumerate(names):
            energy, damage, item, chance = img.read(bank, at + 4 * n, 4)
            text.append("- {enemy: %s, energy: %d, damage: %d, leaves: %s, chance: %d}\n" % (
                scalar(name), energy, damage, scalar(name_of(LEFT[where], item)), chance))
    energy, damage = img.read(GUARD[0], img.word(*GUARD), 2)
    text.append("\nguard:      # of the first gate, only the second gun hurts it\n- {enemy: guard, energy: %d, damage: %d}\n" % (energy, damage))
    write(folder, "enemies.yaml", "".join(text))

    text = [ITEMS_HEAD]
    for where, (bank, amounts, tiles, colours) in ITEMS_AT.items():
        text.append("\n%s:\n" % where)
        for n, name in enumerate(ITEMS):
            text.append("- {item: %s, amount: %d, tile: 0x%02X, colors: %d}\n" % (
                name, img.byte(bank, amounts + n), img.byte(bank, tiles + n), img.byte(bank, colours + n)))
    write(folder, "items.yaml", "".join(text))

    text = [VALUES_HEAD]
    for name, (bank, at, count, sign, about) in TABLES.items():
        numbers = [signed(b) if sign else b for b in img.read(bank, at, count)]
        text.append("%s%s: [%s]\n" % ("# %s\n" % about if about else "", name, ", ".join(map(str, numbers))))
    write(folder, "values.yaml", "".join(text))
    text = [COLOURS_HEAD]
    for name, (bank, at, count, about) in COLOURS.items():
        text.append("%s%s: [%s]\n" % ("# %s\n" % about if about else "", name, ", ".join("0x%02X" % c for c in img.read(bank, at, count))))
    write(folder, "colors.yaml", "".join(text))


def entries(folder, file, top, key, names):
    """-> [(number, Record)], all names must be there once"""
    data, seen = load(folder, file) or {}, {}
    for d in data.get(top) or []:
        r = Record(d, "%s, %s" % (file, top))
        name = r.take(key)
        r.where = "%s, %s, %s" % (file, top, name)
        if name not in names or name in seen:
            r.mistake("is there twice" if name in seen else "this name is not known")
        seen[name] = names.index(name), r
    for name in names:
        if name not in seen:
            Record({}, "%s, %s" % (file, top)).mistake("%s is missing" % name)
    return seen.values()


def pack(img, folder):
    for where, (names, bank, pointer) in VALUES.items():
        at = img.word(bank, pointer)
        for n, r in entries(folder, "enemies.yaml", where, "enemy", names):
            energy, damage = r.number("energy", 255), r.number("damage", 127)
            item = number_of(LEFT[where], str(r.take("leaves")), 255, "%s, leaves" % r.where)
            img.put(bank, at + 4 * n, bytes([energy, damage, item, r.number("chance", 255)]))
            r.done()
    for _, r in entries(folder, "enemies.yaml", "guard", "enemy", ["guard"]):
        img.put(GUARD[0], img.word(*GUARD), bytes([r.number("energy", 255), r.number("damage", 127)]))
        r.done()
    for where, (bank, amounts, tiles, colours) in ITEMS_AT.items():
        for n, r in entries(folder, "items.yaml", where, "item", ITEMS):
            for field, at, most in (("amount", amounts, 255), ("tile", tiles, 255), ("colors", colours, 4)):
                img.put(bank, at + n, bytes([r.number(field, most)]))
            r.done()
    for file, tables in (("values.yaml", TABLES), ("colors.yaml", COLOURS)):
        r = Record(load(folder, file) or {}, file)
        for name, (bank, at, count, *more) in tables.items():
            least, most = (0, 63) if file == "colors.yaml" else (-128, 127) if more[0] else (0, 255)
            numbers = r.numbers(name, count, most, least)
            img.put(bank, at, bytes(x & 255 for x in numbers))
        r.done()


def check(img):
    return 0
