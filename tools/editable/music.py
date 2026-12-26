"""music/: the songs and the sound effects as text.

Each has up to 9 tracks; a track is a list of notes and commands, see src/sound.c for the format in the ROM. Here such
lists are pieces: they go on up to a command that leads elsewhere (end, return, forever).
"""
import os
import re

from .common import Mistake, read_text, write

BANK, SONGS, COUNT, HIGHEST = 5, 0xBC3F, 0x54, 0x60
VOICES = ["pulse1", "pulse2", "triangle", "noise"]
TRACKS = 9
NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
FIRST_NOISE = 0x51              # from here on the table of pitches has what the noise needs: 15-0

SONG_NAMES = {
    0x01: "entering an area", 0x02: "area 3", 0x04: "area 2", 0x05: "area 6", 0x06: "area 1", 0x07: "area 5", 0x08: "a boss comes",
    0x09: "most bosses", 0x13: "area 4", 0x17: "ending", 0x2A: "bosses of areas 1, 4, 7", 0x2B: "area 8", 0x37: "last boss",
    0x3A: "a part for the tank is found", 0x3D: "a life is lost", 0x49: "the pilot drowns", 0x4A: "the tank explodes", 0x51: "the pilot dies"}
EFFECT_NAMES = {
    0x03: "the base sinks", 0x0A: "a boss explodes", 0x0B: "...with this", 0x0C: "a boss is hit", 0x0D: "a hard part of a boss is hit",
    0x0E: "claw boss shoots", 0x10: "jumping boss is hit where it is hard", 0x11: "boss with the balls is hit", 0x12: "boss jumps",
    0x14: "jumping boss is hit", 0x15: "jumping boss spits", 0x16: "its tongue", 0x18: "pause, weapons", 0x19: "another weapon",
    0x1A: "shot, seen from above", 0x1B: "stronger shot", 0x1C: "wave shot", 0x1D: "an enemy is destroyed", 0x1E: "the pilot is hurt, seen from above",
    0x1F: "first gun of the tank", 0x20: "a bomb", 0x21: "second gun", 0x22: "third gun", 0x23: "an enemy shoots", 0x24: "an enemy flies in",
    0x25: "an enemy throws", 0x27: "that bursts", 0x28: "explosion", 0x29: "an enemy jumps", 0x2C: "a little energy", 0x2D: "the tank lands",
    0x2E: "the tank jumps", 0x2F: "missile", 0x30: "the tank hovers", 0x31: "the guard is hit", 0x32: "the guard is destroyed",
    0x33: "the pilot is hurt", 0x34: "the pilot shoots", 0x35: "grenade", 0x36: "an enemy is hit", 0x38: "door", 0x39: "door in the same area",
    0x3B: "the pilot jumps", 0x3C: "the tank is hurt", 0x3E: "in or out of the tank", 0x3F: "much energy", 0x40: "ammunition", 0x41: "gate",
    0x42: "hopper", 0x43: "crawler flies", 0x44: "a lock opens", 0x45: "floater", 0x46: "jellyfish", 0x47: "soldier", 0x48: "jumper, seen from above",
    0x4B: "the last boss is hit", 0x4C: "hider", 0x4D: "thunder", 0x4E: "the face in the story turns", 0x4F: "strongest wave shot", 0x50: "sword"}
EFFECTS = "music/effects.txt"

HEAD = """# %s
#
# == song NN           its number, hexadecimal. The game knows the numbers 01-53.
# track T VOICE V S NAME   up to 9 tracks. T: 0-8. The effects use 4-8: if two tracks want the same voice, the higher
#                      number is heard, and the other one goes on silently. VOICE: pulse1, pulse2, triangle, noise.
#                      V, S: volume and sweep at the beginning, as below. NAME: the piece that it plays.
# In pieces, which begin with NAME:
#   C4:12 F#3:6 -:24   notes and pauses (-), and how many 60ths of a second they last (1-255, or 256).
#                      The triangle sounds an octave lower. n0:4 ... n15:4 are for the noise: n0 is the highest one.
#   volume V           2 digits, hexadecimal. The first one is the tone: 1 or 3 the thinnest, 5 or 7 thin, 9 or B full; the
#                      second one the volume, 0-F. With 0, 4 or 8 in front the NES lets the note fade away by itself, and
#                      the second digit tells how slowly. Triangle: 00-7F how long it is heard, FF: as long as the note.
#   sweep S            the pitch slides, hexadecimal, as in the register $4001 of the NES. 08 or 88: it does not
#   curve NAME         the volume of each note follows a curve
#   fade N             the volume becomes 1 less every N + 1 frames, or 1 more if the tone is 2, 3, 6, 7, A, B, E or F
#   curve none         none of the two
#   ...keep            behind curve or fade: it goes on over the next notes and does not begin anew
#   slur, no_slur      notes without a new beginning
#   vibrato D F        up and down by D (0-15), a step every F frames; "vibrato jumps D F": without steps between. vibrato 0 0 = off
#   detune N           all notes a little lower (N more than 0) or higher
#   again NAME N       go back to NAME, N times (0 = forever). again_outer NAME N: the same around another again
#   forever NAME       go back again and again
#   play NAME          play that piece up to its return, then go on here. At most 3 inside of each other
#   return, end
#   cue                a sign for the game, which waits for it in some scenes: keep it
# == curve NAME        volumes for each frame as above, hexadecimal. | = when it is over it goes on from here
#
# Names of pieces and curves are only names. All files together have one set of them. If files are renamed, that does
# not matter: every .txt in this folder is read.
"""


# ---- reading the ROM ----
class Sound:
    """all pieces and curves with their addresses"""

    def __init__(self, img):
        self.img = img
        self.byte, self.word = (lambda a: img.byte(BANK, a)), (lambda a: img.word(BANK, a))
        self.songs, self.code, self.curves = {}, {}, {}     # code: address -> (command, bytes, does it go on?)
        self.names, self.owner = {}, {}                     # address -> name, song
        self.noise = set()
        self.same = {n: next(m for m in range(COUNT) if self.pointer(m) == self.pointer(n)) for n in range(COUNT)}
        for n in range(1, COUNT):
            self.songs[n] = self.tracks(self.pointer(n))
            for t, flags, volume, sweep, start in self.songs[n]:
                self.name(start, n, "%s%s" % (VOICES[flags & 3], "" if t < 4 else "_%d" % t))
                self.follow(start, n, flags & 3 == 3)

    def pointer(self, n):
        return self.word(SONGS + 2 * n)

    def tracks(self, a):
        out = []
        while not self.byte(a) & 0x80:
            out.append((self.byte(a), self.byte(a + 1), self.byte(a + 2), self.byte(a + 3), self.word(a + 4)))
            a += 6
        return out

    def name(self, a, song, what, count=False):
        if a not in self.names:
            name = "%02X_%s" % (song, what)
            if count or name in self.names.values():
                k = 1
                while name + str(k) in self.names.values():
                    k += 1
                name += str(k)
            self.names[a] = name
        return self.names[a]

    def follow(self, start, song, noise):
        todo = [start]
        while todo:
            a = todo.pop()
            while a not in self.code:
                c = self.byte(a)
                size, goes_on = 2, True
                self.owner[a] = song
                if noise:
                    self.noise.add(a)
                if c >> 4 == 0xB:
                    size, goes_on = 4, self.byte(a + 1) != 0
                    self.name(self.word(a + 2), song, "loop", True)
                    todo.append(self.word(a + 2))
                elif c >> 4 == 0xC:
                    size = 1
                    if c == 0xC2:
                        size = 2 if self.byte(a + 1) & 0x90 else 4
                        if size == 4:
                            self.curve(self.word(a + 2), song)
                elif c >> 4 == 0xD:
                    size = 2 if c & 1 else 3
                elif c >> 4 == 0xE:
                    size, goes_on = (1, False) if c & 1 else (3, True)
                    if goes_on:
                        self.name(self.word(a + 1), song, "part", True)
                        todo.append(self.word(a + 1))
                elif c >> 4 == 0xF:
                    size, goes_on = 1, False
                self.code[a] = size, goes_on
                a += size
                if not goes_on:
                    break

    def curve(self, a, song):
        if a in self.curves:
            return
        start = a
        while self.byte(a):
            a += 1
        values = self.img.read(BANK, start, a - start)
        back = self.byte(a + 2) if self.byte(a + 1) & 0x80 else None
        self.curves[start] = values, back, a + (2 if back is None else 3) - start
        self.name(start, song, "curve", True)
        self.owner[start] = song

    def pieces(self):
        """-> [(address, bytes)]"""
        out, last = [], None
        for a in sorted(self.code):
            if a != last:
                out.append([a, 0])
            size, goes_on = self.code[a]
            out[-1][1] += size
            last = a + size if goes_on else None
        return out


def note_name(n):
    if n >= FIRST_NOISE:
        return "n%d" % (n - FIRST_NOISE) if n <= HIGHEST else "x%02X" % n
    return NOTES[n % 12] + str(2 + n // 12)


def piece_lines(s, start, size):
    out, line, a = [], [], start

    def flush():
        if line:
            out.append("  " + " ".join(line))
            line.clear()

    def add(text):
        flush()
        out.append("  " + text)
    while a < start + size:
        if a in s.names:
            flush()
            out.append(s.names[a] + ":")
        c, v = s.byte(a), s.byte(a + 1)
        if c < 0xA0:
            line.append("%s:%d" % ("-" if c == 0x80 else note_name(c) if c < 0x80 else "r%02X" % c, v or 256))
            if len(line) == 16:
                flush()
        elif c >> 4 == 0xA:
            add("%s %02X" % ("sweep" if c & 1 else "volume", v))
        elif c >> 4 == 0xB:
            target = s.names[s.word(a + 2)]
            add("forever " + target if not v and c & 1 else "%s %s %d" % ("again_outer" if c & 1 else "again", target, v))
        elif c == 0xC2:
            keep = " keep" if v & 0x40 else ""
            add("curve none" if v & 0x80 else "fade %d%s" % (v & 15, keep) if v & 0x10 else "curve %s%s" % (s.names[s.word(a + 2)], keep))
        elif c >> 4 == 0xC:
            add("cue" if c == 0xC3 else "slur" if c & 1 else "no_slur")
        elif c >> 4 == 0xD:
            add("detune %d" % (v - 256 if v > 127 else v) if c & 1 else "vibrato %s%d %d" % ("jumps " if v & 0x10 else "", v & 15, s.byte(a + 2)))
        elif c >> 4 == 0xE:
            add("return" if c & 1 else "play " + s.names[s.word(a + 1)])
        else:
            add("end")
        a += s.code[a][0]
    flush()
    return out


def file_name(n):
    return "music/%02X_%s.txt" % (n, re.sub(r"\W+", "_", SONG_NAMES[n])) if n in SONG_NAMES else EFFECTS


def unpack(img, folder):
    s = Sound(img)
    files = {}
    for n in range(1, COUNT):
        out = files.setdefault(file_name(n), [HEAD % ("%s%s" % (SONG_NAMES[n][0].upper(), SONG_NAMES[n][1:]) if n in SONG_NAMES else "The sound effects")])
        about = EFFECT_NAMES.get(n, "" if n in SONG_NAMES else "not used")
        out.append("\n== song %02X%s\n" % (n, "      # " + about if about else ""))
        for t, flags, volume, sweep, start in s.songs[n]:
            out.append("track %d %s %02X %02X %s\n" % (t, VOICES[flags & 3], volume, sweep, s.names[start]))
        for a, size in s.pieces():
            if s.owner[a] == n:
                out.append("\n%s\n" % "\n".join(piece_lines(s, a, size)))
        for a, (values, back, _) in sorted(s.curves.items()):
            if s.owner[a] == n:
                words = ["%02X" % v for v in values]
                if back is not None:
                    words.insert(back, "|")
                out.append("\n== curve %s\n  %s\n" % (s.names[a], " ".join(words)))
    for name, text in files.items():
        write(folder, name, "".join(text))


# ---- back into the ROM ----
def note_byte(t):
    m = re.match(r"^([A-G]#?)(\d)$", t)
    if t == "-":
        return 0x80
    if m and m[1] in NOTES:
        n = NOTES.index(m[1]) + 12 * (int(m[2]) - 2)
        return n if 0 <= n < FIRST_NOISE else None
    m = re.match(r"^n(\d+)$", t)
    if m:
        n = FIRST_NOISE + int(m[1])
        return n if n <= HIGHEST else None
    m = re.match(r"^([xr])([0-9A-F]{2})$", t)
    if m:
        n = int(m[2], 16)
        return n if n < (0x80 if m[1] == "x" else 0xA0) and (m[1] == "x" or n >= 0x80) else None
    return None


class Piece:
    def __init__(self, where):
        self.names, self.data, self.links, self.where = {}, bytearray(), [], where     # names: name -> place in it; links: (place, name, where)

    def link(self, name, where):
        self.links.append((len(self.data), name, where))
        self.data += b"\0\0"


ENDS = {"end", "return", "forever"}


def number(t, least, most, where, base=10):
    try:
        n = int(t, base)
    except ValueError:
        n = None
    if n is None or not least <= n <= most:
        raise Mistake("%s: %r must be a number from %s to %s" % ((where, t) + (("%02X" % least, "%02X" % most) if base == 16 else (least, most))))
    return n


def command(p, f, where):
    """adds a line to the piece"""
    what, args = f[0], f[1:]
    keep = 0x40 if args and args[-1] == "keep" and what in ("curve", "fade") else 0
    if keep:
        args = args[:-1]
    count = {"volume": 1, "sweep": 1, "curve": 1, "fade": 1, "again": 2, "again_outer": 2, "forever": 1, "play": 1, "detune": 1,
             "vibrato": 3 if args[:1] == ["jumps"] else 2, "slur": 0, "no_slur": 0, "cue": 0, "return": 0, "end": 0}.get(what)
    if count is None:
        for t in f:
            m = re.match(r"^(\S+):(\d+)$", t)
            n = note_byte(m[1]) if m else None
            if n is None:
                raise Mistake("%s: %r is no command, and no note like C4:12" % (where, t))
            if not 1 <= int(m[2]) <= 256:
                raise Mistake("%s: %r: a note lasts 1 to 256 frames" % (where, t))
            p.data += bytes([n, int(m[2]) & 255])
        return
    if len(args) != count:
        raise Mistake("%s: %s needs %d values" % (where, what, count))
    d = p.data
    if what in ("volume", "sweep"):
        d += bytes([0xA0 + (what == "sweep"), number(args[0], 0, 255, where, 16)])
    elif what == "curve" and args[0] == "none":
        d += b"\xC2\x80"
    elif what == "curve":
        d += bytes([0xC2, keep])
        p.link(args[0], where)
    elif what == "fade":
        d += bytes([0xC2, 0x10 | keep | number(args[0], 0, 15, where)])
    elif what in ("again", "again_outer"):
        d += bytes([0xB0 + (what != "again"), number(args[1], 0, 255, where)])
        p.link(args[0], where)
    elif what == "forever":
        d += b"\xB1\0"
        p.link(args[0], where)
    elif what == "play":
        d.append(0xE0)
        p.link(args[0], where)
    elif what == "detune":
        d += bytes([0xD1, number(args[0], -128, 127, where) & 255])
    elif what == "vibrato":
        d += bytes([0xD0, number(args[-2], 0, 15, where) | (0x10 if count == 3 else 0), number(args[-1], 0, 255, where)])
    else:
        d.append({"slur": 0xC1, "no_slur": 0xC0, "cue": 0xC3, "return": 0xE1, "end": 0xFF}[what])


def curve_bytes(words, where):
    back, values = None, bytearray()
    for w in words:
        if w == "|":
            if back is not None:
                raise Mistake("%s: only one | is possible" % where)
            back = len(values)
        else:
            values.append(number(w, 1, 255, where, 16))
    if not values or back == len(values) or len(values) > 250:
        raise Mistake("%s: a curve has 1 to 250 values, and at least one behind the |" % where)
    return bytes(values) + (b"\0\0" if back is None else bytes([0, 0xFF, back]))


def parse(folder):
    """-> songs: number -> ([(track, voice, volume, sweep, piece)], where), pieces, curves: name -> (bytes, where)"""
    songs, pieces, curves, seen = {}, [], {}, {}
    files = sorted(f for f in os.listdir(os.path.join(folder, "music")) if f.lower().endswith(".txt"))
    for file in files:
        name, song, curve, piece = "music/" + file, None, None, None

        def close(where):
            if piece is not None:
                raise Mistake("%s: the piece in front of this does not end: it needs end, return or forever" % where)

        def new_name(n, where):
            if not re.match(r"^\w+$", n) or n == "none":
                raise Mistake("%s: %r cannot be a name, use letters, digits and _" % (where, n))
            if n in seen:
                raise Mistake("%s: %s is there already, see %s" % (where, n, seen[n]))
            seen[n] = where
        for k, line in enumerate(read_text(folder, name).split("\n"), 1):
            where = "%s, line %d" % (name, k)
            line = re.sub(r"(^|\s)# .*|^#.*", "", line).strip()
            f = line.split()
            if not f:
                continue
            if f[0] == "==":
                close(where)
                curve = None
                if len(f) == 3 and f[1] == "song":
                    n = number(f[2], 1, COUNT - 1, where, 16)
                    if n in songs:
                        raise Mistake("%s: song %02X is there already, see %s" % (where, n, songs[n][1]))
                    song = songs[n] = ([], where)
                elif len(f) == 3 and f[1] == "curve":
                    new_name(f[2], where)
                    curve = curves[f[2]] = ([], where)
                else:
                    raise Mistake("%s: cannot read %r" % (where, line))
            elif curve is not None:
                curve[0].extend(f)
            elif f[0] == "track":
                if song is None or piece is not None or len(f) != 6 or f[2] not in VOICES:
                    raise Mistake("%s: a track must be behind == song, like: track 0 pulse1 8F 88 NAME" % where)
                t = number(f[1], 0, TRACKS - 1, where)
                if any(t == x[0] for x in song[0]):
                    raise Mistake("%s: track %d is there twice" % (where, t))
                song[0].append((t, VOICES.index(f[2]), number(f[3], 0, 255, where, 16), number(f[4], 0, 255, where, 16), f[5], where))
            elif len(f) == 1 and f[0].endswith(":"):
                new_name(f[0][:-1], where)
                if piece is None:
                    piece = Piece(where)
                piece.names[f[0][:-1]] = len(piece.data)
            elif piece is None:
                raise Mistake("%s: nothing leads here, a piece must begin with NAME:" % where)
            else:
                command(piece, f, where)
                if f[0] in ENDS or f[0] in ("again", "again_outer") and f[2:] == ["0"]:
                    pieces.append(piece)
                    piece = None
        close("%s, at its end" % name)
    return songs, pieces, {n: (curve_bytes(w, where), where) for n, (w, where) in curves.items()}


def pack(img, folder):
    songs, pieces, curves = parse(folder)
    old = Sound(img)
    was, sizes = {}, {}
    for a, size in old.pieces():
        was[old.names[a]] = a, size
    for a, (_, _, size) in old.curves.items():
        was[old.names[a]] = a, size
    for n in range(1, COUNT):
        if n not in songs:
            raise Mistake("music: song %02X is missing, it was in %s. For silence: a track with a piece that only has end" % (n, file_name(n)))
        was[n] = old.pointer(n), 6 * len(old.songs[n]) + 1
        if not songs[n][0]:
            raise Mistake("%s: song %02X has no track" % (songs[n][1], n))
        sizes[n] = 6 * len(songs[n][0]) + 1
    first = {}
    for p in pieces:
        name = next(iter(p.names))
        first[name] = p
        sizes[name] = len(p.data)
    sizes.update((n, len(d)) for n, (d, _) in curves.items())
    at = img.arrange(BANK, sizes, was)
    if isinstance(at, int):
        raise Mistake("music: no room, all songs and effects together are %d bytes too long. A note has 2 bytes; what is "
                      "there more than once can be played with again or play" % at)
    where_is = {}
    for name, p in first.items():
        for n, k in p.names.items():
            where_is[n] = at[name] + k

    def address(name, known, what, where):
        if name not in known:
            raise Mistake("%s: there is no %s %s" % (where, what, name))
        return known[name].to_bytes(2, "little")
    curve_at = {n: at[n] for n in curves}
    for name, p in first.items():
        for k, target, where in p.links:
            is_curve = k >= 2 and p.data[k - 2] == 0xC2 and target in curves
            p.data[k:k + 2] = address(target, curve_at if is_curve else where_is, "curve or piece", where)
        img.put(BANK, at[name], p.data)
    for n, (d, _) in curves.items():
        img.put(BANK, at[n], d)
    for n, (tracks, _) in songs.items():
        img.put(BANK, at[n], b"".join(bytes([t, voice, volume, sweep]) + address(start, where_is, "piece", where)
                                      for t, voice, volume, sweep, start, where in tracks) + b"\xFF")
        img.put_word(BANK, SONGS + 2 * n, at[n])
    img.put_word(BANK, SONGS, at[old.same[0] or 6])             # number 0 is never played


def check(img):
    s = Sound(img)
    used = sum(n for _, n in s.pieces()) + sum(c[2] for c in s.curves.values())
    if any(s.byte(a) & 0x0F and s.byte(a) >> 4 in (0xE, 0xF) and s.byte(a) not in (0xE1, 0xFF) for a in s.code):
        print("music: unknown commands")
        return 1
    if used < 10000:
        print("music: only %d bytes found" % used)
        return 1
    return 0
