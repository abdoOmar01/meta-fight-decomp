"""Reads and writes PNG files, so that building the game needs no other package."""
import os
import struct
import zlib

from .common import Mistake

SIGNATURE = b"\x89PNG\r\n\x1a\n"
GRAY, RGB, INDEXED, GRAY_ALPHA, RGB_ALPHA = 0, 2, 3, 4, 6
CHANNELS = {GRAY: 1, RGB: 3, INDEXED: 1, GRAY_ALPHA: 2, RGB_ALPHA: 4}


def save(folder, name, width, rows, palette):
    """rows: bytes with a number in the palette for each pixel; palette: colours of 3 numbers, or 4 with the opacity"""
    bits = 2 if len(palette) <= 4 else 8

    def pack(row):
        row = row + bytes(-len(row) % 4)
        return bytes(row[i] << 6 | row[i + 1] << 4 | row[i + 2] << 2 | row[i + 3] for i in range(0, len(row), 4))
    data = b"".join(b"\0" + (pack(r) if bits == 2 else bytes(r)) for r in rows)
    chunks = [(b"IHDR", struct.pack(">IIBBBBB", width, len(rows), bits, INDEXED, 0, 0, 0)),
              (b"PLTE", b"".join(bytes(c[:3]) for c in palette))]
    if any(len(c) > 3 for c in palette):
        chunks.append((b"tRNS", bytes(c[3] if len(c) > 3 else 255 for c in palette)))
    chunks += [(b"IDAT", zlib.compress(data, 9)), (b"IEND", b"")]
    path = os.path.join(folder, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(SIGNATURE)
        for kind, d in chunks:
            f.write(struct.pack(">I", len(d)) + kind + d + struct.pack(">I", zlib.crc32(kind + d)))


def unfilter(data, stride, step, height, where):
    out, last, k = [], bytearray(stride), 0
    if len(data) < (stride + 1) * height:
        raise Mistake("%s: the file is damaged" % where)
    for _ in range(height):
        kind, row = data[k], bytearray(data[k + 1:k + 1 + stride])
        k += stride + 1
        if kind == 1:
            for i in range(step, stride):
                row[i] = row[i] + row[i - step] & 255
        elif kind == 2:
            for i in range(stride):
                row[i] = row[i] + last[i] & 255
        elif kind == 3:
            for i in range(stride):
                row[i] = row[i] + ((row[i - step] if i >= step else 0) + last[i] >> 1) & 255
        elif kind == 4:
            for i in range(stride):
                a, b, c = (row[i - step], last[i], last[i - step]) if i >= step else (0, last[i], 0)
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                row[i] = row[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c) & 255
        elif kind:
            raise Mistake("%s: the file is damaged" % where)
        out.append(row)
        last = row
    return out


def load(folder, name):
    """-> width, height, all pixels as (red, green, blue), row after row"""
    with open(os.path.join(folder, name), "rb") as f:
        data = f.read()
    if data[:8] != SIGNATURE:
        raise Mistake("%s: this is not a PNG file" % name)
    k, packed, palette, head = 8, [], b"", None
    while k + 12 <= len(data):
        n, kind = struct.unpack(">I4s", data[k:k + 8])
        body = data[k + 8:k + 8 + n]
        k += n + 12
        if kind == b"IHDR":
            head = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = body
        elif kind == b"IDAT":
            packed.append(body)
    if not head:
        raise Mistake("%s: the file is damaged" % name)
    width, height, bits, colour, _, _, interlaced = head
    if interlaced or colour not in CHANNELS:
        raise Mistake("%s: save it without interlacing" % name)
    count = CHANNELS[colour]
    try:
        raw = zlib.decompress(b"".join(packed))
    except zlib.error:
        raise Mistake("%s: the file is damaged" % name)
    rows = unfilter(raw, (width * count * bits + 7) // 8, max(1, count * bits // 8), height, name)
    most, out = (1 << bits) - 1, []
    colours = [tuple(palette[i:i + 3]) for i in range(0, len(palette), 3)]
    for row in rows:
        if bits == 16:
            v = row[::2]
        elif bits == 8:
            v = row
        else:
            v = [row[i * bits >> 3] >> (8 - bits - (i * bits & 7)) & most for i in range(width)]
        if colour == INDEXED:
            try:
                out += [colours[i] for i in v]
            except IndexError:
                raise Mistake("%s: the file is damaged" % name)
        elif count >= 3:
            out += zip(v[0::count], v[1::count], v[2::count])
        else:
            scale = 255 // most if bits < 8 else 1
            out += [(x * scale,) * 3 for x in v[::count]]
    return width, height, out
