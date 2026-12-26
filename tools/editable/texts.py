"""texts.txt: the menus and the credits."""
import re

from .common import FIXED, Mistake, read_text, write

# name: where its address is, how many letters fit into each line, what it is
TEXTS = {"choice of the area": (0xDEE4, [24, 24, 24], "only shown with --developer"),
         "entering": (0xE0CA, [23, 18], "the number of the area comes right behind it"),
         "continue": (0xE184, [21, 21], "after the last life"),
         "rest": (0xE219, [5], "the number of lives stands 5 letters further on"),
         "data full": (0xE9DD, [20], "in the editor of the developers")}
CREDITS, CREDIT_WIDTH = 0xE769, 18
NEXT_LINE, END = 0x2F, 0xFF
LETTERS = " !0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
CREDIT_LETTERS = LETTERS + "-."

HEAD = """# The menus and the credits. The game has only these letters: 0-9 A-Z and !, the credits also - and .
#
# Each text has a fixed number of lines. [space] is a space at the end of a line, where one cannot see it.
# The other texts are pictures: the title and the story are in screens/.
"""


def shown(line):
    return re.sub(r" +$", lambda m: "[space]" * len(m[0]), line)


def read(img, name):
    """-> lines, address, bytes in use"""
    a = start = img.word(FIXED, TEXTS[name][0])
    out = []
    for _ in TEXTS[name][1]:
        line = ""
        while img.byte(FIXED, a):
            line += chr(img.byte(FIXED, a))
            a += 1
        a += 1
        out.append(line)
    return out, start, a - start


def read_credits(img):
    a = start = img.word(FIXED, CREDITS)
    out = bytearray()
    while img.byte(FIXED, a) != END:
        out.append(img.byte(FIXED, a))
        a += 1
    return out.decode("ascii").split(chr(NEXT_LINE)), start, a + 1 - start


def unpack(img, folder):
    text = [HEAD]
    for name, (_, _, about) in TEXTS.items():
        text.append("\n== %s\n# %s\n%s\n" % (name, about, "\n".join(map(shown, read(img, name)[0]))))
    lines = read_credits(img)[0]
    text.append("\n== credits\n# up to %d letters in each line; as many lines as you like\n%s\n" % (
        CREDIT_WIDTH, "\n".join("" if l == " " else shown(l) for l in lines)))
    write(folder, "texts.txt", "".join(text))


def encoded(line, letters, most, where):
    line = line.replace("[space]", " ")
    for c in line:
        if c not in letters:
            raise Mistake("%s: the game has no %r%s" % (where, c, ", only capitals" if c.isalpha() else ""))
    if len(line) > most:
        raise Mistake("%s: %r has %d letters, there is room for %d" % (where, line, len(line), most))
    return line.encode("ascii")


def pack(img, folder):
    parts, current = {}, None
    for number, line in enumerate(read_text(folder, "texts.txt").split("\n"), 1):
        where = "texts.txt, line %d" % number
        if line.startswith("== "):
            name = line[3:].strip()
            if name not in TEXTS and name != "credits" or name in parts:
                raise Mistake("%s: %r %s" % (where, name, "is there twice" if name in parts else "is not a text of the game"))
            current = parts[name] = []
        elif not line.startswith("#"):
            if current is not None:
                current.append((line.rstrip(), where))
            elif line.strip():
                raise Mistake("%s: this belongs to no text" % where)
    new, was, pointer = {}, {}, {}
    for name, (at, widths, _) in TEXTS.items():
        lines = [l for l in parts.get(name, []) if l[0]]
        if len(lines) != len(widths):
            raise Mistake("texts.txt: %r must have %d line%s" % (name, len(widths), "s" * (len(widths) > 1)))
        data = b"".join(encoded(l, LETTERS, most, where) + b"\0" for (l, where), most in zip(lines, widths))
        old, a, size = read(img, name)
        if data != img.read(FIXED, a, size):
            new[name], was[name], pointer[name] = data, (a, size), at
    lines = parts.get("credits", [])
    while lines and not lines[-1][0]:       # the empty line at the end of the file
        lines.pop()
    lines = [encoded(l, CREDIT_LETTERS, CREDIT_WIDTH, where) or b" " for l, where in lines]
    old, a, size = read_credits(img)
    # they end with empty lines
    data = bytes([NEXT_LINE]).join(lines + [b" "] * (len(old) - len("\n".join(old).rstrip().split("\n")))) + bytes([END])
    if data != img.read(FIXED, a, size):
        new["credits"], was["credits"], pointer["credits"] = data, (a, size), CREDITS
    at = img.arrange(FIXED, {n: len(d) for n, d in new.items()}, was)
    if isinstance(at, int):
        raise Mistake("texts.txt: no room, the texts are %d letters too long together" % at)
    for name, a in at.items():
        img.put(FIXED, a, new[name])
        img.put_word(FIXED, pointer[name], a)


def check(img):
    return 0
