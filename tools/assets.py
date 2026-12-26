"""The game's data as files that can be edited.

    assets.py unpack [FOLDER]           ROM -> files (default: assets/). Never overwrites an existing folder.
    assets.py pack OUT.nes [FOLDER]     ROM + files -> a ROM image with the changes
    assets.py build OUT.c OUT.nes ROM [FOLDER]
                                        both for CMakeLists.txt: as C code, and as a ROM image that other tools
                                        read; without the folder: the plain ROM
    assets.py redraw [FOLDER]           draw the pictures for Tiled again, after changes
    assets.py check                     unpack and pack must give the same ROM again

The files contain the game's data: like the ROM they must not be shared or committed.
"""
import os
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from editable import graphics, music, screens, texts, values, world  # noqa: E402
from editable.common import Image, Mistake  # noqa: E402
from rom import ROOT, Rom, emit_rom_c  # noqa: E402

MODULES = [graphics, world, screens, texts, values, music]
FOLDER = os.path.join(ROOT, "assets")


def unpack(rom, folder, draw=True):
    img = Image(rom)
    for m in MODULES:
        m.unpack(img, folder)
        if draw and hasattr(m, "redraw"):
            m.redraw(img, folder)


def pack(rom, folder, for_windows=False):
    """puts the files into `rom`; for_windows: the program can have maps that a ROM image cannot"""
    img = Image(rom)
    img.for_windows = for_windows
    for m in MODULES:
        m.pack(img, folder)
    rom.replace(img.finished(), img.chr)
    rom.big = img.big


def check():
    bad = sum(m.check(Image(Rom())) for m in MODULES)
    with tempfile.TemporaryDirectory() as folder:
        unpack(Rom(), folder, draw=False)
        rom, old = Rom(), Rom()
        pack(rom, folder)
    for name in ("prg", "chr"):
        a, b = getattr(old, name), getattr(rom, name)
        other = [i for i in range(max(len(a), len(b))) if a[i:i + 1] != b[i:i + 1]]
        print("%s: %d bytes differ %s" % (name, len(other), [hex(i) for i in other[:8]]))
        bad += len(other)
    print("assets: %s" % ("DIFFERENT" if bad else "the files give the same ROM"))
    return bad > 0


def pack_or_stop(rom, folder, for_windows):
    try:
        pack(rom, folder, for_windows)
    except Mistake as e:
        raise SystemExit("\n%s: %s\n" % (folder, e))
    except FileNotFoundError as e:
        raise SystemExit("\n%s is missing\n" % e.filename)


def main(args):
    need = {"unpack": 1, "pack": 2, "build": 4, "redraw": 1, "check": 1}
    if not args or len(args) < need.get(args[0], 99):
        raise SystemExit(__doc__)
    what = args[0]
    if what == "check":
        return check()
    folder = args[need[what]] if len(args) > need[what] else FOLDER
    rom = Rom(args[3]) if what == "build" else Rom()
    rom.check()
    if what == "unpack":
        if os.path.isdir(folder) and os.listdir(folder):
            raise SystemExit("%s exists already. Rename or remove it first, so that no changes are lost." % folder)
        unpack(rom, folder)
        shutil.copy(os.path.join(ROOT, "tools", "editable", "READ_ME.txt"), folder)
        print("unpacked to", folder)
        return 0
    if what != "build" or os.path.isdir(folder):
        pack_or_stop(rom, folder, for_windows=what != "pack")
    if what == "redraw":
        img = Image(rom)
        for m in MODULES:
            if hasattr(m, "redraw"):
                m.redraw(img, folder)
    elif what == "pack":
        rom.save(args[1])
    else:
        emit_rom_c(rom, args[1])
        rom.save(args[2])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
