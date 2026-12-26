"""Random changes in the unpacked files: packed and unpacked again they must come back exactly.

  python tools/edits.py [--rounds N] [--seed0 N] [--play]
  python tools/edits.py --mistakes  typical mistakes must stop with a clear message
  python tools/edits.py --junk      is what the tools take for unused really unused? They put changed data there

With --play each changed game is built and played: the C code and the original code must do the same with the changed
data, and the wide picture must hold. Needs the console version in build/cmake and build/play/stage.state, see the README.
"""
import argparse
import concurrent.futures
import glob
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile

import yaml

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import assets  # noqa: E402
from editable import music, names, png, screens, tiled, world  # noqa: E402
from editable.common import BANK, BANKS, UNUSED, Image  # noqa: E402
from rom import ROOT, Rom  # noqa: E402

WORDS = "BLUE CAT DOG EATS EVERY FRIEND GOOD HOME IN KING LIKES MOON NOT OF OLD QUIET RAT SEES THE TREE UNDER".split()


def path(folder, name):
    return os.path.join(folder, name)


def text_of(folder, name):
    with open(path(folder, name), encoding="utf-8") as f:
        return f.read()


def write(folder, name, text):
    with open(path(folder, name), "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


# ---- the edits ----
def layer(text, name):
    """-> rows of numbers, function that puts them back"""
    m = re.search(r'(<layer [^>]*name="%s".*?"csv">)(.*?)(</data>)' % name, text, re.S)
    rows = [[int(n) for n in r.rstrip(",").split(",")] for r in m[2].strip().split("\n")]
    return rows, lambda rows: text[:m.start(2)] + "\n" + ",\n".join(",".join(map(str, r)) for r in rows) + "\n" + text[m.end(2):]


def edit_blocks(folder, name, rnd):
    """other tiles, new blocks, other properties. -> how many there are"""
    text = text_of(folder, "map/blocks/%s.tmx" % name)
    rows, back = layer(text, "tiles")
    count = max(y // 2 * 16 + x // 2 + 1 for y in range(32) for x in range(32) if rows[y][x])
    for _ in range(rnd.randrange(8)):
        b = rnd.randrange(count)
        y, x, p = b // 16 * 2 + rnd.randrange(2), b % 16 * 2 + rnd.randrange(2), (rows[b // 16 * 2][b % 16 * 2] - 1) // 256
        rows[y][x] = 1 + p * 256 + rnd.randrange(256)
    more = rnd.choice((0, 0, 5, 40))
    for b in range(count, min(256, count + more)):
        p = rnd.randrange(4)
        for i in range(4):
            rows[b // 16 * 2 + (i >> 1)][b % 16 * 2 + (i & 1)] = 1 + p * 256 + rnd.randrange(256)
    count = min(256, count + more)
    write(folder, "map/blocks/%s.tmx" % name, back(rows))
    file = "map/blocks/%s.yaml" % name
    lines = text_of(folder, file).split("\n")
    known = [i for i, l in enumerate(lines) if l.startswith("- ")]
    for i in rnd.sample(known, 3):
        lines[i] = re.sub(r"is: .*\}", "is: [%s]}" % rnd.choice(("solid", "breakable", "water", "solid, bit2" if "side" in name else "roof")), lines[i])
    if more:
        lines.insert(known[-1] + 1, "- {block: %d, is: solid}" % (count - 1))
    write(folder, file, "\n".join(lines))
    return count


def edit_map(folder, n, rnd, doors):
    name = names.AREA_NAMES[n]
    count = edit_blocks(folder, name, rnd)
    file = "map/%s.tmx" % name
    text = text_of(folder, file)
    rows, back = layer(text, "blocks")
    height = len(rows)
    for _ in range(rnd.randrange(30)):          # 4 x 4 blocks from somewhere else
        x, y, x2, y2 = (rnd.randrange(0, m, 4) for m in (128, height, 128, height))
        for i in range(4):
            rows[y + i][x:x + 4] = rows[y2 + i][x2:x2 + 4]
    if rnd.random() < .5:                       # a lot of new places: it does not fit into its bank any more
        left = 252 - len({tuple(tuple(rows[y + i][x:x + 4]) for i in range(4)) for y in range(0, height, 4) for x in range(0, 128, 4)})
        for _ in range(min(left, rnd.choice((3, 30, 90)))):
            rows[rnd.randrange(height)][rnd.randrange(128)] = 1 + rnd.randrange(count)
    text = back(rows)
    if rnd.random() < .5:
        rows, back = layer(text, "walls")
        for _ in range(3):
            rows[2 + 16 * rnd.randrange((height - 2) // 16)][2 + 16 * rnd.randrange(8)] = rnd.choice((0, 257, 258, 259))
        text = back(rows)
    # things: moved, removed, more, others
    objects = re.findall(r"  <object [^>]*/>\n", text)
    things = [o for o in objects if not re.search(r'type="(door|start|boss)"', o)]
    kinds = [names.LISTED[names.view(n)][k] for k in range(0x1D if n >= 8 else 16)]
    for o in rnd.sample(things, 12):
        new = "" if rnd.random() < .3 else re.sub(r' x="\d+" y="\d+"', ' x="%d" y="%d"' % (16 * rnd.randrange(128), 16 * rnd.randrange(height)), o)
        new = re.sub(r'name="[^"]*"', 'name="%s"' % rnd.choice(kinds), new) if rnd.random() < .5 else new
        text = text.replace(o, new * rnd.choice((1, 1, 2)), 1)
    if rnd.random() < .3:
        door = '  <object id="9999" name="door %s" type="door" x="%d" y="%d" width="16" height="16"/>\n' % (
            "%s", 16 * rnd.randrange(128), 16 * rnd.randrange(height))
        doors.append((file, door))
    write(folder, file, text)


def edit_doors(folder, doors):
    """one new door in some areas: in pairs"""
    for k in range(0, len(doors) - 1, 2):
        for (file, door), side in zip(doors[k:k + 2], "ab"):
            text = text_of(folder, file)
            at = text.rindex("</objectgroup>")
            write(folder, file, text[:at] + "\n" + door % ("%d%s" % (200 + k, side)) + " " + text[at:])


def edit_screens(folder, rnd):
    for n in rnd.sample(range(len(screens.SCREENS)), 5):
        file = screens.file_name(n) + ".tmx"
        rows, back = layer(text_of(folder, file), "tiles")
        for _ in range(rnd.randrange(1, 12)):
            y, x = rnd.randrange(30), rnd.randrange(len(rows[0]))
            rows[y][x] = (rows[y][x] - 1) // 256 * 256 + 1 + rnd.randrange(255)
        if rnd.random() < .5:               # other colours for 2 x 2 tiles
            y, x, p = 2 * rnd.randrange(15), 2 * rnd.randrange(16), rnd.randrange(3)
            for i in range(4):
                rows[y + (i >> 1)][x + (i & 1)] = (rows[y + (i >> 1)][x + (i & 1)] - 1) % 256 + 1 + p * 256
        write(folder, file, back(rows))


def edit_texts(folder, rnd):
    head, credits = text_of(folder, "texts.txt").split("== credits\n")
    head = head.replace("ENTERING INTO", " ".join(rnd.choices(WORDS, k=3))[:23].strip()).replace("CONTINUE", rnd.choice(WORDS)).replace("REST", rnd.choice(("LEFT", "GO", "REST")))
    lines = credits.split("\n")
    for i in range(1, len(lines) - 4):
        if rnd.random() < .2:
            lines[i] = " ".join(rnd.choices(WORDS, k=rnd.randrange(4)))[:18].strip()
    for _ in range(rnd.choice((0, 5, 30))):
        lines.insert(3, rnd.choice(WORDS))
    write(folder, "texts.txt", head + "== credits\n" + "\n".join(lines))


def edit_numbers(folder, file, rnd, count, most, pattern=r"\b(?:energy|damage|chance|amount): (\d+)"):
    text = text_of(folder, file)
    found = list(re.finditer(pattern, text))
    for m in sorted(rnd.sample(found, min(count, len(found))), key=lambda m: -m.start(1)):
        text = text[:m.start(1)] + str(rnd.randrange(1, most)) + text[m.end(1):]
    write(folder, file, text)


def edit_graphics(folder, rnd):
    for bank in rnd.sample(range(32), 4):
        file = "graphics/%02d.png" % bank
        w, h, p = png.load(folder, file)
        numbers = bytearray(png_shades.index(c) for c in p)
        for _ in range(200):
            numbers[rnd.randrange(len(numbers))] = rnd.randrange(4)
        png.save(folder, file, w, [numbers[y:y + w] for y in range(0, w * h, w)], png_shades)


png_shades = assets.graphics.SHADES


def edit_music(folder, rnd):
    files = sorted(glob.glob(path(folder, "music/*.txt")))
    room = 600                              # so many bytes are free
    for file in rnd.sample(files, 8) + [path(folder, music.EFFECTS)]:
        name = "music/" + os.path.basename(file)
        lines = text_of(folder, name).split("\n")
        notes = [i for i, l in enumerate(lines) if re.match(r"  [-A-Gn][#0-9]*:\d", l)]
        for i in rnd.sample(notes, min(len(notes), 6)):
            part = lines[i].split()
            k = rnd.randrange(len(part))
            part[k] = rnd.choice(("-", "C4", "F#3", "G5", "n7", "x64")) + ":" + str(rnd.randrange(1, 257))
            if rnd.random() < .5 and room > 10:
                extra = ["A4:%d" % rnd.randrange(1, 60) for _ in range(rnd.randrange(1, 5))]
                part[k:k] = extra
                room -= 2 * len(extra)
            elif len(part) > 2:
                del part[k]
            lines[i] = "  " + " ".join(part)
            if rnd.random() < .3 and room > 10:
                lines[i] = "  %s\n%s" % (rnd.choice(("volume 5A", "curve none", "fade 3 keep", "detune -2", "vibrato jumps 4 2", "sweep 8A")), lines[i])
                room -= 3
        write(folder, name, "\n".join(lines))


def edit(folder, rnd):
    doors = []
    for n in rnd.sample(range(16), 9):
        edit_map(folder, n, rnd, doors)
    edit_doors(folder, doors)
    edit_screens(folder, rnd)
    edit_texts(folder, rnd)
    edit_numbers(folder, "enemies.yaml", rnd, 30, 120)
    edit_numbers(folder, "items.yaml", rnd, 6, 200)
    edit_numbers(folder, "colors.yaml", rnd, 30, 63, r"(0x[0-9A-F]{2})(?=[,\]])")
    edit_numbers(folder, "map/areas.yaml", rnd, 20, 63, r"(0x[0-9A-F]{2})(?=, 0x)")
    edit_graphics(folder, rnd)
    edit_music(folder, rnd)


# ---- are two folders the same? ----
def content(folder, name):
    if name.endswith(".tmx"):
        m = tiled.Map(folder, name)
        return m.size, m.layers, sorted(m.objects(), key=lambda o: o[0] in ("door", "start", "boss")) if "blocks" not in name else 0
    if name.endswith(".yaml"):
        data = yaml.safe_load(text_of(folder, name))
        for d in data if isinstance(data, list) else []:
            d["is"] = sorted(d["is"]) if isinstance(d["is"], list) else [d["is"]]
        return data
    if name.endswith(".png"):
        return png.load(folder, name)
    lines = [re.sub(r"(^|\s)# .*|^#.*", "", l).rstrip() for l in text_of(folder, name).split("\n")]
    if name.startswith("music/"):           # the pieces can be in another order, and lines in another shape
        text = re.sub(r"\n(?=== |\w+:)", "\n\n", "\n".join(l for l in lines if l))
        return sorted(" ".join(p.split()) for p in text.split("\n\n"))
    return "\n".join(lines).strip()


def renumbered(m):
    """doors are numbered anew without gaps, so their numbers do not count here: one_round looks at them.
    Of the other things only the name counts, and not whether the type is enemy or item"""
    size, layers, objects = m
    return size, layers, [("door", x, y) if k == "door" else (n, x, y) for k, n, x, y in objects] if objects else objects


def compare(a, b):
    out = []
    for file in sorted(glob.glob(path(a, "**/*.*"), recursive=True)):
        name = os.path.relpath(file, a).replace("\\", "/")
        if "/pictures/" in name:
            continue
        x, y = content(a, name), content(b, name)
        if name.endswith(".tmx"):
            x, y = renumbered(x), renumbered(y)
        if x != y:
            out.append(name)
    return out


def one_round(seed, original, out):
    """-> messages, size of the program ROM"""
    rnd = random.Random(seed)
    with tempfile.TemporaryDirectory() as tmp:
        a, b = path(tmp, "a"), path(tmp, "b")
        shutil.copytree(original, a)
        edit(a, rnd)
        rom = Rom()
        assets.pack(rom, a, for_windows=True)
        rom.save(out + ".nes")
        assets.unpack(Rom(out + ".nes"), b, draw=False)
        bad = ["seed %d: %s is different" % (seed, n) for n in compare(a, b)]
        # the same files once more must change nothing
        again = Rom(out + ".nes")
        img = Image(again)
        img.for_windows = True
        for m in assets.MODULES:
            m.pack(img, b)
        if bytes(img.prg[:BANKS * BANK]) != again.prg[:BANKS * BANK] or bytes(img.chr) != again.chr:
            bad.append("seed %d: packing it twice changes something" % seed)
        doors = [world.read_doors(Image(r)) for r in (Rom(), rom)]
        if doors[1][:len(doors[0])] != doors[0]:
            bad.append("seed %d: old doors have changed" % seed)
        return bad, rom.prg_banks, len(doors[1]) - len(doors[0]), len(rom.big)


# ---- playing ----
def build(rom, out):
    """links the game anew with this ROM image. -> exe"""
    cmake = path(ROOT, "build/cmake")
    env = dict(os.environ, PATH=os.pathsep.join([r"C:\msys64\ucrt64\bin", os.environ["PATH"]]))
    from rom import emit_rom_c
    emit_rom_c(Rom(rom), out + "_rom.c")
    subprocess.run([sys.executable, path(ROOT, "tools/scenery.py"), out + "_scenery.c", rom], check=True)
    for c in ("_rom", "_scenery"):
        subprocess.run(["cc", "-O1", "-c", out + c + ".c", "-o", out + c + ".o"], check=True, env=env)
    text = subprocess.run(["ninja", "-C", cmake, "-t", "commands", "meta-fight.exe"], check=True, env=env, capture_output=True, text=True).stdout
    line = re.search(r'cd \. && (.*?)(?: && cd \.)?"?$', text.strip().split("\n")[-1])[1]
    line = re.sub(r"\S*rom_data\.c\.obj", lambda m: out.replace("\\", "/") + "_rom.o", line)
    line = re.sub(r"\S*scenery\.c\.obj", lambda m: out.replace("\\", "/") + "_scenery.o", line)
    line = re.sub(r"-o \S*meta-fight\.exe", lambda m: "-o " + out.replace("\\", "/") + ".exe", line)
    line = re.sub(r"-Wl,--out-implib,\S+", "", line)
    subprocess.run(line, check=True, env=env, cwd=cmake)
    return out + ".exe"


def play(seed, out, rnd, jobs):
    """some areas with the C code against the original, others in the wide picture"""
    env, bad = dict(os.environ, MAP_ROM=out + ".nes"), []
    big = list(Rom(out + ".nes").big)       # these the original code cannot play
    areas = rnd.sample([n for n in range(16) if n not in big], 6)
    areas = areas[:3] + (big + areas[3:])[:3]
    for part, mode in ((areas[:3], ["--steps"]), (areas[3:], ["--wide", "426"])):
        p = subprocess.run([sys.executable, path(ROOT, "tools/explore.py"), "--exe", out + ".exe", "--seeds", "1", "--frames", "500",
                            "--jobs", str(jobs), "--areas", ",".join(map(str, part))] + mode, env=env, capture_output=True, text=True)
        lines = (p.stdout + p.stderr).strip().split("\n")
        print("seed %d, areas %s, %s: %s" % (seed, part, mode[0], lines[-1]), flush=True)
        if p.returncode or any(l.startswith(("CRASH", "DIFFERS")) for l in lines):
            bad += ["seed %d: %s" % (seed, l) for l in lines[:6]]
    return bad


def junk(out):
    """the original game with junk in the unused places must pass all recorded cases"""
    rom, rnd = Rom(), random.Random(1)
    prg = bytearray(rom.prg)
    for bank, a, b in [(bank, a, b) for bank, holes in UNUSED.items() for a, b in holes]:
        at = bank * BANK - (0xC000 if bank == 7 else 0x8000)
        prg[at + a:at + b] = bytes(rnd.randrange(256) for _ in range(b - a))
        print("bank %d: junk in %04X-%04X" % (bank, a, b - 1))
    rom.replace(prg, rom.chr)
    rom.save(out + ".nes")
    exe = build(out + ".nes", out)
    return subprocess.run([sys.executable, path(ROOT, "tools/regress.py"), "--exe", exe, "--diff", "--jobs", str(max(1, os.cpu_count() // 2))]).returncode


# file, what is there, what a careless hand makes of it (None: the file is gone)
MISTAKES = [
    ("texts.txt", "CONTINUE", "CONTINUE THIS GAME NOW PLEASE"), ("texts.txt", "REST", "R\u00c4ST"), ("texts.txt", "== rest", "== rust"),
    ("texts.txt", "DIRECTOR", "DIRECTOR OF EVERYTHING"), ("enemies.yaml", "energy: 4,", "energy: 400,"), ("enemies.yaml", "damage: 8,", "damage: much,"),
    ("enemies.yaml", "leaves: energy", "leaves: gold"), ("enemies.yaml", "enemy: hopper", "enemy: hoper"), ("enemies.yaml", "chance: 96}", "chance: 96"),
    ("map/area1_side.tmx", 'name="start"', 'name="begin"'), ("map/area1_side.tmx", 'width="128"', 'width="127"'),
    ("map/area1_side.tmx", 'name="eye"', 'name="eyes"'), ("map/area1_side.tmx", 'name="door ', 'name="door x'),
    ("map/area1_side.tmx", 'type="door" x="', 'type="door" x="9'), ("map/area1_side.tmx", "</map>", ""), ("map/area1_side.tmx", None, None),
    ("map/areas.yaml", "graphics: ", "graphics: 9"), ("map/blocks/area1_side.yaml", "is: ", "is: wet, was: "), ("map/blocks/area1_side.tmx", None, None),
    ("music/06_area_1.txt", "volume ", "loudness "), ("music/06_area_1.txt", "== song 06", "== song 07"), ("music/06_area_1.txt", "  again 06", "  again nowhere"),
    ("music/06_area_1.txt", ":12", ":1200"), ("music/06_area_1.txt", "track 0", "track 9"), ("music/effects.txt", None, None),
    ("colors.yaml", "0x", "0xF"), ("graphics/03.png", None, None), ("graphics/03.png", "PNG", "GIF")]


def mistakes(folder):
    """each must stop with a message that names the file"""
    bad = 0
    for name, old, new in MISTAKES:
        with tempfile.TemporaryDirectory() as tmp:
            a = path(tmp, "assets")
            shutil.copytree(folder, a)
            if old is None:
                os.remove(path(a, name))
            else:
                with open(path(a, name), "rb") as f:
                    data = f.read()
                assert old.encode() in data, (name, old)
                with open(path(a, name), "wb") as f:
                    # the last place: the first one can be in the explanations at the beginning
                    f.write(new.encode().join(data.rsplit(old.encode(), 1) if name[-3:] != "tmx" else data.split(old.encode(), 1)))
            try:
                assets.pack_or_stop(Rom(), a, True)
                message = "NOTHING HAPPENS"
            except SystemExit as e:
                message = str(e).strip().replace(a, "").replace("\\", "/").lstrip(":/ ")
            except Exception as e:      # noqa: BLE001: that is what must not happen
                message = "CRASH: %r" % e
            wrong = message.startswith(("NOTHING", "CRASH")) or name.split("/")[-1].split(".")[0] not in message
            bad += wrong
            print("%s%s, %r -> %r:\n    %s" % ("BAD: " if wrong else "", name, old, new, message))
    print("%d mistakes, %d without a clear message" % (len(MISTAKES), bad))
    return bad > 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rounds", type=int, default=16)
    ap.add_argument("--seed0", type=int, default=0)
    ap.add_argument("--play", action="store_true")
    ap.add_argument("--junk", action="store_true")
    ap.add_argument("--mistakes", action="store_true")
    ap.add_argument("--jobs", type=int, default=max(1, os.cpu_count() - 1), help="for --play")
    a = ap.parse_args()
    folder = path(ROOT, "build/edits")
    os.makedirs(folder, exist_ok=True)
    if a.junk:
        return junk(path(folder, "junk"))
    seeds, bad = range(a.seed0, a.seed0 + a.rounds), []
    with tempfile.TemporaryDirectory() as tmp:
        original = path(tmp, "original")
        assets.unpack(Rom(), original, draw=False)
        if a.mistakes:
            return mistakes(original)
        with concurrent.futures.ProcessPoolExecutor(min(len(seeds), max(1, os.cpu_count() - 2))) as pool:
            jobs = {s: pool.submit(one_round, s, original, path(folder, str(s))) for s in seeds}
            for s, j in jobs.items():
                messages, banks, doors, big = j.result()
                bad += messages
                print("seed %d: %d banks, %d maps only for Windows, %d more doors, %s" % (s, banks, big, doors, "; ".join(messages) or "the same after unpacking"), flush=True)
    if a.play:
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            list(pool.map(lambda s: build(path(folder, "%d.nes" % s), path(folder, str(s))), seeds))
        for s in seeds:
            bad += play(s, path(folder, str(s)), random.Random(s), a.jobs)
    print("\n".join(bad) if bad else "%d rounds, all well" % len(seeds))
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
