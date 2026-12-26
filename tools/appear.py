#!/usr/bin/env python3
"""Do enemies appear suddenly in the middle of the wide picture? They should come in at its edges.

  python tools/appear.py [--width N] [--step N] [--seed N] [--original] [--jobs N]

Plays rooms with random buttons and looks for objects that are first drawn well inside the picture and
not beside another one (from which a shot or an item may come). What is left are mostly shots and
explosions (age 1 or 2: frames since they exist), enemies that climb out of the ground, and rooms that
were just entered.
"""
import argparse
import collections
import concurrent.futures
import os
import random
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import explore  # noqa: E402
import rooms  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FRAMES = 900
FIRST_ENEMY = 8
INSIDE = 18             # pixels
HIDDEN = 8              # frames it was not drawn: less is a kind of blinking
BESIDE = 40             # pixels
NEW_ROOM = 25           # frames after a room was entered


def play(spot, a, folder):
    area, (sx, sy) = spot
    base = os.path.join(folder, "%d_%d%d" % (area, sx, sy))
    rng = random.Random("%s %d" % (spot, a.seed))
    x, y = rng.choice(explore.spots(area, sx, sy))
    with open(base + ".txt", "w") as f:
        f.write(explore.buttons(rng, FRAMES, area < 8))
    begin = explore.START + explore.SETTLED
    cmd = [os.path.join(ROOT, "build", "cmake", "meta-fight.exe"), "--headless", "--smooth", "--width", str(a.width), "--load",
           os.path.join(ROOT, "build", "play", "stage.state"), "--frames", str(begin + FRAMES), "--replay", base + ".txt",
           "--sprite-log", base + ".log"] + ["--original"] * a.original
    for poke in "40D=FF", "3FC=FF", "99=%X" % rng.choice([0, 255]):         # health, equipment
        cmd += ["--poke", "%s@%d-%d" % (poke, begin, begin + FRAMES)]
    p = subprocess.run(cmd + rooms.warp(area, x, y, explore.START + 5).split(), capture_output=True, text=True)
    if p.returncode:
        sys.exit("%s: exit code %d\n%s" % (spot, p.returncode, p.stderr[-500:]))
    known, found, empty = {}, [], 0
    for line in open(base + ".log"):
        frame, *objects = line.split()
        frame, now = int(frame), {}
        for o in objects:
            slot, kind, counts, place = o.split(":")
            now[int(slot)] = (kind, int(counts.split("/")[0])) + tuple(map(int, place.split(",")))
        if not any(slot >= FIRST_ENEMY for slot in now):
            empty = frame
        for slot, (kind, drawn, inside, left, top) in now.items():
            if slot < FIRST_ENEMY:
                continue
            old = known.get(slot)
            if not old or old["last"] != frame - 1:
                old = known[slot] = {"born": frame, "drawn": -99}
            if drawn and frame - old["drawn"] > HIDDEN and inside > INSIDE and frame > begin + 60 and frame - empty > NEW_ROOM:
                others = [abs(o[3] - left) + abs(o[4] - top) for s, o in now.items() if s != slot and o[1]]
                if min(others, default=999) > BESIDE:
                    found.append((kind, frame, frame - old["born"], left, top))
            if drawn:
                old["drawn"] = frame
            old["last"] = frame
    os.remove(base + ".log")
    return spot, found


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--width", type=int, default=426)
    ap.add_argument("--step", type=int, default=2, help="every n-th room")
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--original", action="store_true")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    a = ap.parse_args()
    which = [(n, screen) for n, room in rooms.used_rooms() for screen in room][::a.step]
    kinds = collections.defaultdict(list)
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        for spot, found in pool.map(lambda s: play(s, a, folder), which):
            for kind, *rest in found:
                kinds["above" if spot[0] < 8 else "side", kind].append((spot, rest))
    late = sum(1 for l in kinds.values() for _, (_, age, _, _) in l if age > 2)
    print("%d rooms, %d sudden appearances, %d of them not newly created" % (len(which), sum(map(len, kinds.values())), late))
    for (view, kind), l in sorted(kinds.items(), key=lambda k: -len(k[1])):
        print("  %-5s %s %4d " % (view, kind, len(l)), "; ".join("%d (%d,%d) frame %d age %d at %d,%d" % ((s[0],) + s[1] + tuple(r)) for s, r in l[:3]))


if __name__ == "__main__":
    main()
