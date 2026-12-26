"""Regression suite: replays tests/cases.yaml and checks the per-frame logs.

  python tools/regress.py            compare recompiled build against golden logs
  python tools/regress.py --diff     also run the reference interpreter and
                                     require identical logs (strongest check)
  python tools/regress.py --verify   check every C function in src/ against the
                                     original on each call; the frame logs must
                                     still match the golden ones
  python tools/regress.py --play     play as the user does (C code, smooth, wide);
                                     every frame must show what the original code
                                     shows, at most 3 frames apart
  python tools/regress.py --steps    play with the C code and with the original, where clock and
                                     random numbers depend only on the steps the game has taken:
                                     memory and picture must be the same in each step
  python tools/regress.py --update   rewrite golden logs (after verifying --diff)

Golden logs catch regressions in the runtime (PPU/APU/IO) that both execution
modes would share; --diff catches recompiler/override errors.
Cases (and both modes of each) run in parallel, one process per core.
"""
import argparse
import concurrent.futures
import glob
import json
import os
import re
import subprocess
import sys
import tempfile

import yaml

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rooms  # noqa: E402
from rom import ROOT  # noqa: E402
TESTS = os.path.join(ROOT, "tests")
PLAY_FROM = 950         # frame in which --play begins, before the first `place` and `pokes`


def verify_stats(stderr, total):
    """add up the per-function lines of --verify; -> first mismatches"""
    for l in stderr.splitlines():
        w = l.split()
        if l.startswith("verify "):
            t = total.setdefault(w[1].rstrip(":"), [0, 0, 0])
            for i, k in enumerate((2, 4, 6)):
                t[i] += int(w[k])
            t[0] += int(w[8])       # compared with time running
    return [l for l in stderr.splitlines() if l.startswith("MISMATCH")][:6]


def c_functions():
    text = "".join(open(p, encoding="utf-8").read() for p in glob.glob(os.path.join(ROOT, "src", "*.c")))
    return set(re.findall(r"^(?:ENTRY|OBJECT)\((f_\d+_[0-9A-F]{4})", text, re.M))


def print_stats(total):
    """also keeps the counts for tools/progress.py --tested"""
    path = os.path.join(ROOT, "build", "verified.json")
    seen = json.load(open(path)) if os.path.exists(path) else {}
    for f, t in total.items():
        seen[f] = "compared" if t[0] or seen.get(f) == "compared" else "only run"
    json.dump(seen, open(path, "w"), indent=1, sort_keys=True)
    never = sorted(f for f, t in total.items() if not t[0])
    print("%d C functions called, %d calls compared, %d mismatches" % (
        len(total), sum(t[0] for t in total.values()), sum(t[2] for t in total.values())))
    if never:
        print("called but never compared (they wait for too long):", *never)


def run(exe, case, log, interp=False, coverage=None, mode="--original"):
    cmd = [exe, "--headless", "--frames", str(case["frames"]),
           "--replay", os.path.join(TESTS, case["replay"]), "--ramlog", log, "-v"]
    if case.get("load"):
        cmd += ["--load", case["load"]]
    if case.get("place"):       # area x y frame: go on there from a checkpoint
        cmd += rooms.warp(*map(int, case["place"].split())).split()
    for p in case.get("pokes", []):
        cmd += ["--poke", p]
    cmd += case.get("args", "").split()
    cmd += ["--interp"] if interp else mode.split()
    if interp:
        if coverage:
            cmd += ["--coverage", coverage]
    p = subprocess.run(cmd, capture_output=True, text=True)
    fallback = [l for l in p.stderr.splitlines() if l.startswith("dispatch calls")]
    return p.returncode, p.stderr, fallback[0] if fallback else ""


def first_diff(a, b, skip_ram=False):
    la, lb = open(a).read().splitlines(), open(b).read().splitlines()
    if skip_ram:        # --verify leaves rubbish in dead variables: only cycles and picture count
        la, lb = ([l.split()[:1] + l.split()[2:] for l in x] for x in (la, lb))
    for i, (x, y) in enumerate(zip(la, lb)):
        if x != y:
            return "frame %d: %s | %s" % (i + 1, x, y)
    if len(la) != len(lb):
        return "length %d vs %d" % (len(la), len(lb))
    return None


def picture_diff(log, golden, shift=3):
    """The C code takes no emulated time, so it may be a little ahead.
    -> frames whose picture the original does not show around the same time"""
    a, b = ([l.split()[3] for l in open(p)] for p in (log, golden))
    bad = [i + 1 for i, h in enumerate(a[:len(b) - shift]) if h not in b[max(0, i - shift):i + shift + 1]]
    return "%d of %d pictures not in the original, from frame %d" % (len(bad), len(a), bad[0]) if bad else None


def steps_differ(a, b):
    """logs of --steps -> what is different, and how many steps there were"""
    la, lb = open(a).read().splitlines(), open(b).read().splitlines()
    n = min(len(la), len(lb))
    for x, y in zip(la, lb):
        if x != y:
            return "step %s: %s" % (x.split()[0], "memory" if x.split()[1:2] != y.split()[1:2] else "picture"), n
    return None, n


def compare_steps(exe, cases, tmp, pool):
    def one(case):
        logs = [os.path.join(tmp, case["name"] + k) for k in (".c.steps", ".o.steps")]
        for log, mode in zip(logs, ("", "--original")):
            rc, err, _ = run(exe, dict(case, args=case.get("args", "") + " --smooth --steps " + log), os.devnull, mode=mode)
            if rc:
                return "CRASH rc=%d %s" % (rc, err[-500:]), 0
        return steps_differ(*logs)
    failed = 0
    for case, (bad, n) in zip(cases, pool.map(one, cases)):
        print("%-14s %5d steps %s" % (case["name"], n, "DIFFER from " + bad if bad else "identical"))
        failed += bool(bad)
    print("FAILED: %d" % failed if failed else "all passed")
    sys.exit(1 if failed else 0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=os.path.join(ROOT, "build", "cmake", "meta-fight.exe"))
    ap.add_argument("--diff", action="store_true")
    ap.add_argument("--update", action="store_true")
    ap.add_argument("--verify", action="store_true")
    ap.add_argument("--play", action="store_true", help="play with the C code and compare the pictures only")
    ap.add_argument("--steps", action="store_true", help="whole runs of the C code and the original, step by step")
    ap.add_argument("--coverage", action="store_true",
                    help="merge code executed by the interpreter runs into tests/coverage.txt (implies --diff)")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    ap.add_argument("only", nargs="*")
    args = ap.parse_args()

    args.exe = os.path.abspath(args.exe)
    cases = yaml.safe_load(open(os.path.join(TESTS, "cases.yaml")))["cases"]
    tmp = tempfile.mkdtemp(prefix="mfreg")
    golden_dir = os.path.join(TESTS, "golden")
    os.makedirs(golden_dir, exist_ok=True)
    failed, total = 0, {}
    args.diff |= args.coverage
    if args.only:
        cases = [c for c in cases if c["name"] in args.only]
    pool = concurrent.futures.ThreadPoolExecutor(args.jobs)
    if args.play:           # both begin at the same moment, or the frame counter would be in another phase
        states = {c["replay"]: os.path.join(tmp, "%d.state" % i) for i, c in enumerate(cases)}
        list(pool.map(lambda r: run(args.exe, {"replay": r, "frames": PLAY_FROM + 4, "args": "--save-at %d %s" % (PLAY_FROM, states[r])},
                                    os.path.join(tmp, "x%d.log" % list(states).index(r))), states))
        cases = [dict(c, load=states[c["replay"]], args="--width 428 --smooth --log-shown", pokes=c.get("pokes", []) + ["13=5A"]) for c in cases if c.get("play", True)]
    if args.steps:
        return compare_steps(args.exe, cases, tmp, pool)
    jobs, covs = [], []
    for case in cases:
        base = os.path.join(tmp, case["name"])
        a = pool.submit(run, args.exe, case, base + ".log", mode="--verify --scramble --verify-waits 1000" if args.verify else "" if args.play else "--original")
        b = None
        if args.diff:
            cov = base + ".cov" if args.coverage else None
            covs += [cov] if cov else []
            b = pool.submit(run, args.exe, case, base + ".interp.log", True, cov)
        if args.play:
            b = pool.submit(run, args.exe, case, base + ".original.log")
        jobs.append((case, a, b))
    for case, a, b in jobs:
        log = os.path.join(tmp, case["name"] + ".log")
        rc, err, stats = a.result()
        status = []
        if args.verify:
            bad = verify_stats(err, total)
            print(*bad, sep="\n", end="\n" if bad else "")
            if bad:
                failed += 1
                rc = 0
        if rc != 0:
            print("%-14s CRASH rc=%d\n%s" % (case["name"], rc, err[-1500:]))
            failed += 1
            continue
        if args.diff:
            ilog = os.path.join(tmp, case["name"] + ".interp.log")
            rc2, err2, _ = b.result()
            d = first_diff(log, ilog) if rc2 == 0 else "interpreter crashed"
            status.append("interp: " + ("identical" if not d else "DIVERGED " + d))
            failed += bool(d)
        golden = os.path.join(golden_dir, case["name"] + ".log")
        if args.play:
            b.result()
            d = picture_diff(log, os.path.join(tmp, case["name"] + ".original.log"))
            status.append("original: " + ("match" if not d else "MISMATCH " + d))
            failed += bool(d)
        elif args.update:
            with open(log) as src, open(golden, "w", newline="\n") as dst:
                dst.write(src.read())
            status.append("golden: updated")
        elif os.path.exists(golden):
            d = first_diff(log, golden, args.verify)
            status.append("golden: " + ("match" if not d else "MISMATCH " + d))
            failed += bool(d)
        else:
            status.append("golden: missing (run --update)")
        print("%-14s %s   [%s]" % (case["name"], "; ".join(status), stats.replace("dispatch calls: ", "dispatch ")))
    if args.verify:
        print_stats(total)
    if covs:
        path = os.path.join(TESTS, "coverage.txt")
        lines = set()
        for p in [path] + covs:
            if os.path.exists(p):
                lines |= set(open(p).read().split("\n")) - {""}
        before = len(open(path).read().splitlines()) if os.path.exists(path) else 0
        key = lambda l: (int(l.split()[1]), l.split()[2], l.split()[0])
        with open(path, "w", newline="\n") as f:
            f.write("\n".join(sorted(lines, key=key)) + "\n")
        print("coverage: %d lines, %d new" % (len(lines), len(lines) - before))
    print("FAILED: %d" % failed if failed else "all passed")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
