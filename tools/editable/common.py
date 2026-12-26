"""ROM image that can be changed, and small helpers for YAML files."""
import json
import os
import re

import yaml

BANK, FIXED = 0x4000, 7
BANKS, MORE_BANKS = 8, 16       # of the original, and the most that the MMC1 can have
FILLER = 0xFF

# Room without a use. The end of bank 2 is an old copy of code from bank 3, that of bank 0 the rest of an old
# table; the others are filler. The last bytes of each bank belong to the start of the console.
UNUSED = {0: [(0xBD70, 0xBFE0)], 1: [(0xBF81, 0xBFE0)], 2: [(0xB4D3, 0xBFE0)], 4: [(0xBCE7, 0xBFE0)],
          5: [(0xBCE7, 0xBFE0)], 7: [(0xFB42, 0xFFE0)]}


class Mistake(Exception):
    """something in the files that cannot work; the text is for the person who edits them"""


class Image:
    def __init__(self, rom):
        self.prg, self.chr, self.big = bytearray(rom.prg), bytearray(rom.chr), dict(rom.big)
        self.for_windows = False        # maps can go into `big`
        self.free = {b: list(holes) for b, holes in UNUSED.items()}

    @staticmethod
    def at(bank, addr):
        assert addr >= 0x8000
        return (FIXED if addr >= 0xC000 else bank) * BANK + (addr & 0x3FFF)

    def read(self, bank, addr, n):
        a = self.at(bank, addr)
        return bytes(self.prg[a:a + n])

    def byte(self, bank, addr):
        return self.prg[self.at(bank, addr)]

    def word(self, bank, addr):
        return self.byte(bank, addr) | self.byte(bank, addr + 1) << 8

    def put(self, bank, addr, data):
        a = self.at(bank, addr)
        self.prg[a:a + len(data)] = data

    def put_word(self, bank, addr, value):
        self.put(bank, addr, value.to_bytes(2, "little"))

    def arrange(self, bank, sizes, was):
        """as arrange() below; the room that is left can be used by the next one"""
        out = arrange(sizes, was, self.free.get(bank, []))
        if not isinstance(out, int):
            old = [(a, a + n) for a, n in was.values()] + self.free.get(bank, [])
            self.free[bank] = subtract(old, [(out[k], out[k] + n) for k, n in sizes.items()])
        return out

    def more_banks(self):
        """twice the size: banks 8-14 are empty, and the last one, which is always there, is the old last one"""
        if len(self.prg) == BANKS * BANK:
            self.prg += bytes([FILLER]) * ((MORE_BANKS - BANKS) * BANK)

    def finished(self):
        """-> the program ROM"""
        if len(self.prg) > BANKS * BANK:
            self.prg[-BANK:] = self.prg[FIXED * BANK:(FIXED + 1) * BANK]
        return bytes(self.prg)


# ---- YAML ----
PLAIN = re.compile(r"^[A-Za-z][A-Za-z0-9 .'!-]*$")
WORDS = {"yes", "no", "on", "off", "true", "false", "null", "y", "n"}


def scalar(v):
    if isinstance(v, bool):
        return "yes" if v else "no"
    if isinstance(v, (int, float)):
        return str(v)
    if isinstance(v, (list, tuple)):
        return "[" + ", ".join(scalar(x) for x in v) + "]"
    if isinstance(v, dict):
        return "{" + ", ".join("%s: %s" % (k, scalar(x)) for k, x in v.items()) + "}"
    if PLAIN.match(v) and v.lower() not in WORDS and not v.endswith(" "):
        return v
    return json.dumps(v, ensure_ascii=False)


def entry(d, notes={}):
    """a list entry in YAML; notes: field -> comment"""
    lines = []
    for k, v in d.items():
        line = "%s: %s" % (k, scalar(v))
        if notes.get(k):
            line = "%-28s # %s" % (line, notes[k])
        lines.append(("- " if not lines else "  ") + line)
    return "\n".join(lines) + "\n"


def write(folder, name, text):
    path = os.path.join(folder, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def load(folder, name):
    path = os.path.join(folder, name)
    try:
        with open(path, encoding="utf-8-sig") as f:
            return yaml.load(f, getattr(yaml, "CSafeLoader", yaml.SafeLoader))
    except yaml.YAMLError as e:
        raise Mistake("%s: %s" % (name, e))


def read_text(folder, name):
    with open(os.path.join(folder, name), encoding="utf-8-sig") as f:
        return f.read()


class Record:
    """one entry of a YAML file: takes its fields out, with checks"""

    def __init__(self, fields, where):
        if not isinstance(fields, dict):
            raise Mistake("%s: not a list of fields" % where)
        self.fields, self.where = dict(fields), where

    def mistake(self, text):
        raise Mistake("%s: %s" % (self.where, text))

    def take(self, name, default=None):
        if name not in self.fields and default is None:
            self.mistake("%s is missing" % name)
        return self.fields.pop(name, default)

    def number(self, name, most, default=None):
        v = self.take(name, default)
        if isinstance(v, bool) or not isinstance(v, int) or not 0 <= v <= most:
            self.mistake("%s is %r, but must be a number from 0 to %d" % (name, v, most))
        return v

    def numbers(self, name, count, most, least=0):
        v = self.take(name)
        if not isinstance(v, list) or len(v) != count or any(isinstance(x, bool) or not isinstance(x, int) or not least <= x <= most for x in v):
            self.mistake("%s must be %d numbers from %d to %d" % (name, count, least, most))
        return v

    def flags(self, name, names):
        v = self.take(name, [])
        bits = 0
        for x in v if isinstance(v, list) else [v]:
            if x not in names:
                self.mistake("%s: %r is not one of %s" % (name, x, ", ".join(n for n in names)))
            bits |= names[x]
        return bits

    def choice(self, name, names, default=None):
        v = self.take(name, default)
        if v not in names:
            self.mistake("%s: %r is not one of %s" % (name, v, ", ".join(str(n) for n in names)))
        return names.index(v)

    def done(self):
        if self.fields:
            self.mistake("unknown: %s" % ", ".join(map(str, self.fields)))


def records(folder, name, key, top=None):
    """-> [(number, Record)] of a YAML file, every number once"""
    data = load(folder, name)
    if top:
        data = (data or {}).get(top)
    seen, out = set(), []
    for d in data or []:
        r = Record(d, name)
        n = r.number(key, 0xFFFF)
        r.where = "%s, %s %s" % (name, key, n)
        if n in seen:
            r.mistake("is there twice")
        seen.add(n)
        out.append((n, r))
    return out


# ---- room in a bank ----
def arrange(sizes, was, free):
    """finds places. sizes: name -> bytes; was: name -> (address, bytes) that it had; free: more room, (from, to)
    -> name -> address, or how many bytes are missing.
    Everything stays where it was if it fits there, the rest goes where there is room. If the room is in too many
    pieces, all of it is arranged anew."""
    for keep in (True, False):
        out = {n: was[n][0] for n, size in sizes.items() if keep and n in was and size <= was[n][1]}
        holes = sorted([was[n] for n in was if n not in out] + [(a, b - a) for a, b in free])
        joined = []
        for a, n in holes:
            if joined and joined[-1][0] + joined[-1][1] == a:
                joined[-1][1] += n
            elif n:
                joined.append([a, n])
        for name in sorted((n for n in sizes if n not in out), key=lambda n: -sizes[n]):
            fits = [h for h in joined if h[1] >= sizes[name]]
            if not fits:
                break
            h = min(fits, key=lambda h: h[1])       # the smallest that is large enough
            out[name] = h[0]
            h[0] += sizes[name]
            h[1] -= sizes[name]
        else:
            return out
    return max(1, sum(sizes.values()) - sum(n for _, n in was.values()) - sum(b - a for a, b in free))


def subtract(ranges, taken):
    """ranges without those that are taken, joined where they touch"""
    out = []
    for a, b in sorted(ranges):
        if out and a <= out[-1][1]:
            out[-1] = out[-1][0], max(b, out[-1][1])
        elif a < b:
            out.append((a, b))
    for x, y in sorted(taken):
        rest = []
        for a, b in out:
            rest += [r for r in ((a, min(b, x)), (max(a, y), b)) if r[0] < r[1]]
        out = rest
    return out
