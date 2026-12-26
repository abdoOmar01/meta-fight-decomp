"""Names for what stands in the lists of enemies, and for areas and items."""
from .common import Mistake

AREAS = 16


def area_name(n):
    """0-7 are seen from above, 8-15 from the side; both kinds count from 1 in the game"""
    return "area%d_%s" % ((n & 7) + 1, "side" if n >= 8 else "above")


AREA_NAMES = [area_name(n) for n in range(AREAS)]

# number in the list = number of the values, too; see src/side_enemies.c and src/top_enemies.c
SIDE = ["hopper", "crawler", "crawler on the ceiling", "egg dropper", "shooting walker", "jumper", "fast hopper", "bomb", "spinner",
        "ceiling gun", "bomber", "looper", "bat", "floater", "roller", "egg looper", "eye", "mine", "walker", "source of fliers",
        "source of small fliers", "thrower", "jellyfish", "diver", "runner", "source of fish", "wheeled gun", "hider", "fast crawler",
        "fast crawler on the ceiling"]
ABOVE = ["soldier", "hoverer", "hidden jumper", "source of hoverers", "two circling", "follower", "source of fliers", "swooper",
         "spiral gun", "double gun", "rusher up and down", "rusher sideways", "patrol", "touchy one", "large floater", "dark follower"]
ITEMS = ["energy", "much energy", "gun power", "much gun power", "hover fuel", "much hover fuel", "missiles", "thunder", "side missiles"]

FIRST_ITEM = 0x21
LISTED = {"side": {**dict(enumerate(SIDE)), 0x20: "guard", 0x2A: "gate", 0x2B: "gate with a lock on the left", 0x2C: "gate with a lock on the right"},
          "above": {**dict(enumerate(ABOVE)), 0x20: "boss"}}
for _names in LISTED.values():
    _names.update((FIRST_ITEM + i, n) for i, n in enumerate(ITEMS))
MOST_LISTED = 0x2D

# object types of the items: what an enemy can leave
LEFT = {"side": dict(zip((0x2C, 0x2D, 0x30, 0x31, 0x2E, 0x2F, 0x32, 0x33, 0x34), ITEMS)),
        "above": {0x1A + i: n for i, n in enumerate(ITEMS)}}


def view(area):
    return "side" if area >= 8 else "above"


def kind_of(n):
    return "item" if FIRST_ITEM <= n < FIRST_ITEM + len(ITEMS) else "enemy" if n < 0x20 else "place"


def name_of(names, n):
    return names.get(n, "type %d" % n)


def number_of(names, name, most, where):
    for n, t in names.items():
        if t == name:
            return n
    if name.startswith("type ") and name[5:].isdigit() and int(name[5:]) <= most:
        return int(name[5:])
    raise Mistake("%s: %r is not known. It can be: %s" % (where, name, ", ".join(names.values())))
