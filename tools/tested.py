"""Which lines of the C code in src/ do the tests never execute?

  python tools/tested.py            build with counters, run the tests, list the lines
  python tools/tested.py --list     only list them again (after the runs above or your own
                                    with build/cov/meta-fight.exe)

Lines reached by --verify have been compared with the original on every call. Code that
waits for frames is compared in whole runs (regress.py --steps).
"""
import glob
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "cov")
EXE = os.path.join(BUILD, "meta-fight.exe")
RUNS = os.path.join(BUILD, "runs")     # counters: a folder for each process, or all together


def run_tests():
    subprocess.run(["cmake", "-S", ROOT, "-B", BUILD, "-G", "Ninja", "-DTEST_COVERAGE=ON"], check=True, stdout=subprocess.DEVNULL)
    subprocess.run(["cmake", "--build", BUILD], check=True, stdout=subprocess.DEVNULL)
    shutil.rmtree(RUNS, ignore_errors=True)
    tool = lambda name, *args: subprocess.Popen([sys.executable, os.path.join(ROOT, "tools", name), "--exe", EXE, *args],
                                                stdout=subprocess.PIPE, text=True)
    jobs = str(max(1, (os.cpu_count() or 4) // 3))
    runs = [tool("regress.py", "--verify", "--jobs", jobs), tool("regress.py", "--steps", "--jobs", jobs),
            tool("explore.py", "--verify", "--crowd", "--seeds", "2", "--seed0", "2", "--frames", "500", "--jobs", jobs)]
    for r in runs:
        out = r.communicate()[0]
        print(r.args[1].rsplit(os.sep, 1)[-1], *r.args[4:5], "ok" if r.returncode == 0 else "FAILED\n" + out[-800:])


def add_up():
    """Put the counters of all processes together, two folders at a time."""
    level = [os.path.join(RUNS, d) for d in os.listdir(RUNS)]
    n = 0
    while len(level) > 1:
        jobs, rest = [], level[len(level) & ~1:]
        for a, b in zip(level[::2], level[1::2]):
            n += 1
            to = os.path.join(RUNS, "sum%d_%d" % (os.getpid(), n))
            jobs.append((subprocess.Popen(["gcov-tool", "merge", a, b, "-o", to], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL), a, b, to))
            if len(jobs) % 8 == 0:
                jobs[-8][0].wait()
        for p, a, b, to in jobs:
            if p.wait():
                sys.exit("gcov-tool cannot add %s and %s" % (a, b))
            shutil.rmtree(a)
            shutil.rmtree(b)
            rest.append(to)
        level = rest
    objects = os.path.join(BUILD, "CMakeFiles", "meta-fight.dir", "src")
    for g in glob.glob(os.path.join(objects, "*.gcda")):
        os.remove(g)
    for g in glob.glob(os.path.join(level[0], "**", "*.gcda"), recursive=True):
        shutil.copy(g, objects)


def report():
    total = missed = 0
    add_up()
    os.chdir(BUILD)
    for g in sorted(glob.glob(os.path.join(BUILD, "CMakeFiles", "meta-fight.dir", "src", "*.gcda"))):
        subprocess.run(["gcov", "-r", "-s", ROOT.replace(os.sep, "/"), os.path.relpath(g, BUILD).replace(os.sep, "/")], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for p in sorted(glob.glob(os.path.join(BUILD, "*.c.gcov"))):
        lines, bad, func = open(p, encoding="utf-8", errors="replace").read().splitlines(), [], ""
        for l in lines:
            m = re.match(r"\s*([^:]+):\s*(\d+):(.*)", l)
            if not m or m.group(1) == "-":
                if m and re.match(r"(static |void |int |u8 |ENTRY)", m.group(3)):
                    func = m.group(3)
                continue
            total += 1
            if re.match(r"(static |void |int |u8 |ENTRY)", m.group(3)):
                func = m.group(3)
            if "#####" in m.group(1):
                bad.append((int(m.group(2)), m.group(3), func))
        missed += len(bad)
        if bad:
            print("\n%s: %d lines never executed" % (os.path.basename(p)[:-5], len(bad)))
            for n, text, f in bad:
                print("  %4d %s" % (n, text.rstrip()))
        os.remove(p)
    print("\n%d of %d lines executed" % (total - missed, total))


if __name__ == "__main__":
    if "--list" not in sys.argv:
        run_tests()
    report()
