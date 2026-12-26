"""Plays every screen of the map with random buttons, to find code that static analysis cannot.

  python tools/explore.py [--seeds N] [--frames N] [--seed0 N] [--areas 0,8] [--diff | --verify | --steps | --wide N]

Without --diff the interpreter runs and merges what it executes into tests/coverage.txt.
With --diff recompiled code and interpreter must give the same log in every run.
With --verify every call of a C function in src/ is compared with the original.
With --steps whole runs of the C code and the original must be the same, see regress.py.
Needs build/play/stage.state, see the README.
"""
import argparse
import concurrent.futures
import functools
import os
import random
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import regress  # noqa: E402
import rooms  # noqa: E402
from rom import ROOT  # noqa: E402

START = 1200            # frame of the save state
SETTLED = 200           # frames until the new room is there


def buttons(rng, frames, top):
    """walking, jumping, shooting, doors (up, down), special weapons (down + B), the menu (start), in and out of the tank (select)"""
    lines, n = ["%d ." % (START + SETTLED)], 0
    while n < frames:
        move = rng.choice(["R", "R", "R", "L", "L", "L", "", "U", "D", "U", "D"] if top else ["R", "R", "R", "L", "L", "L", "", "U", "D", "RU", "LU"])
        for _ in range(rng.randint(1, 5)):
            press = rng.choice(["", "A", "A", "B", "B", "AB", "s" if rng.random() < .15 else "", "S" if rng.random() < .05 else ""])
            for k, b in ((rng.randint(2, 40), move + press), (rng.randint(1, 10), move)):
                lines.append("%d %s" % (k, b or "."))
                n += k
    return "\n".join(lines) + "\n"


LIMIT = 30              # seconds for one run; longer = the game hangs


def call(cmd):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=LIMIT)
    except subprocess.TimeoutExpired as e:
        return subprocess.CompletedProcess(cmd, 1, "", "HANGS after %d s: %s" % (LIMIT, " ".join(cmd)))


@functools.lru_cache(None)
def spots(area, sx, sy):
    return rooms.standing(area_of(area), sx, sy) or [(sx * 16 + 10, sy * 16 + 10)]


@functools.lru_cache(None)
def area_of(number):
    return rooms.Area(rooms.Rom(), number)


def run(exe, spot, seed, frames, folder, diff, wide, verify, steps):
    area, (sx, sy) = spot
    rng = random.Random("%d %d %d %d" % (area, sx, sy, seed))
    base = os.path.join(folder, "%d_%d%d_%d" % (area, sx, sy, seed))
    x, y = rng.choice(spots(area, sx, sy))
    with open(base + ".txt", "w") as f:
        f.write(buttons(rng, frames, area < 8))
    cmd = [exe, "--headless", "--load", os.path.join(ROOT, "build", "play", "stage.state"), "--frames", str(START + SETTLED + frames),
           "--replay", base + ".txt", "-v"] + rooms.warp(area, x, y, START + 5, rng.random() < .3).split()
    at = "@%d-%d" % (START + SETTLED, START + SETTLED)
    cmd += ["--poke", "3FC=%X" % rng.choice([0, 0xFF, 0xFF, rng.randrange(256)]) + at, "--poke", "92=%X" % rng.randrange(256) + at, "--poke", "C3=FF" + at]
    for item in range(0x6F0, 0x6F3):        # ammunition
        cmd += ["--poke", "%X=%X" % (item, rng.choice([0, 9, 99])) + at]
    if rng.random() < .75:
        cmd += ["--poke", "40D=FF@%d-999999" % (START + SETTLED)]         # health
    if rng.random() < .12:
        cmd += ["--poke", "B7=5" + at, "--poke", "15=40" + at]      # the boss of the area
    out = {}
    if wide:
        p = call(cmd + ["--smooth", "--wide-check", "--width", str(wide)])
        out["err"] = p.stderr if p.returncode else None
        m = re.search(r"rooms: (\d+) frames, (\d+) late, (\d+) of", p.stderr)
        out["wide"] = tuple(map(int, m.groups())) if m else (0, 0, 0)
    elif verify:
        p = call(cmd + ["--verify", "--scramble", "--verify-waits", "200"])
        out["err"] = p.stderr if p.returncode and "\nverify " not in p.stderr else None
        out["verify"] = p.stderr
    elif steps:
        logs = []
        for mode in ([], ["--original"]):
            logs.append(base + ("o" if mode else "c") + ".steps")
            p = call(cmd + mode + ["--smooth", "--steps", logs[-1]])
            out["err"] = p.stderr if p.returncode else out.get("err")
        out["differs"], _ = regress.steps_differ(*logs)
        for l in logs:
            os.remove(l)
    elif diff:
        logs = []
        for mode in ("--original", "--interp"):
            p = call(cmd + [mode, "--ramlog", base + mode + ".log"])
            logs.append(open(base + mode + ".log").read())
            os.remove(base + mode + ".log")
            out["err"] = p.stderr if p.returncode else out.get("err")
            if mode == "--original":
                out["misses"] = re.findall(r"  fallback (\d+:\w+)", p.stderr)
        if logs[0] != logs[1]:
            a, b = (l.splitlines() for l in logs)
            out["differs"] = next((x.split()[0] for x, y in zip(a, b) if x != y), "length")
    else:
        p = call(cmd + ["--interp", "--coverage", base + ".cov"])
        out["err"] = p.stderr if p.returncode else None
        if os.path.exists(base + ".cov"):
            out["cov"] = set(open(base + ".cov").read().splitlines())
            os.remove(base + ".cov")
    os.remove(base + ".txt")
    return spot, seed, out


def merge(lines):
    path = os.path.join(ROOT, "tests", "coverage.txt")
    old = set(open(path).read().splitlines()) if os.path.exists(path) else set()
    lines |= old
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(sorted(lines, key=lambda l: (int(l.split()[1]), l.split()[2], l.split()[0]))) + "\n")
    print("coverage: %d lines, %d new" % (len(lines), len(lines) - len(old)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=os.path.join(ROOT, "build", "cmake", "meta-fight.exe"))
    ap.add_argument("--seeds", type=int, default=2)
    ap.add_argument("--seed0", type=int, default=0)
    ap.add_argument("--frames", type=int, default=2500)
    ap.add_argument("--areas", default="", help="for example 0,8")
    ap.add_argument("--jobs", type=int, default=max(1, os.cpu_count() - 1))
    ap.add_argument("--diff", action="store_true")
    ap.add_argument("--verify", action="store_true")
    ap.add_argument("--steps", action="store_true")
    ap.add_argument("--wide", type=int, help="play in a smooth picture of this width, report slow frames and wrong pictures")
    ap.add_argument("--merge", nargs="*", help="only add these coverage files")
    a = ap.parse_args()
    if a.merge:
        merge({l for p in a.merge for l in open(p).read().splitlines()})
        return
    which = [(n, screen) for n, room in rooms.used_rooms() for screen in room if not a.areas or str(n) in a.areas.split(",")]
    cov, misses, bad, wide, total = set(), {}, 0, [], {}
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        jobs = [pool.submit(run, a.exe, r, a.seed0 + s, a.frames, folder, a.diff, a.wide, a.verify, a.steps) for r in which for s in range(a.seeds)]
        for j in concurrent.futures.as_completed(jobs):
            room, seed, out = j.result()
            if out.get("err"):
                print("CRASH %s seed %d: %s" % (room, seed, " / ".join(out["err"].strip().splitlines()[-6:])))
                bad += 1
            if out.get("differs"):
                print("DIFFERS %s seed %d from %s" % (room, seed, out["differs"]))
                bad += 1
            if a.verify:
                wrong = regress.verify_stats(out["verify"], total)
                bad += bool(wrong)
                for l in wrong:
                    print("%s/%d %s" % (room, seed, l))
            if a.wide:
                wide.append(out["wide"] + (room, seed))
            cov |= out.get("cov", set())
            for m in out.get("misses", ()):
                misses[m] = misses.get(m, 0) + 1
    if a.steps:
        print("%d runs, %d bad" % (len(jobs), bad))
    elif a.verify:
        print("%d runs, %d bad" % (len(jobs), bad))
        regress.print_stats(total)
    elif a.wide:
        print("%d runs, %d bad: %d frames in rooms, %d late, %d pictures differ" % ((len(jobs), bad) + tuple(sum(w[i] for w in wide) for i in range(3))))
        for i, what in ((1, "late"), (2, "different")):
            print("most %s:" % what, *("%s/%d:%d" % (w[3], w[4], w[i]) for w in sorted(wide, key=lambda w: -w[i])[:12] if w[i]))
    elif a.diff:
        print("%d runs, %d bad, %d places fell back to the interpreter" % (len(jobs), bad, len(misses)))
        print(*sorted(misses, key=misses.get, reverse=True)[:40])
    else:
        merge(cov)
        print("%d runs, %d bad" % (len(jobs), bad))
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
