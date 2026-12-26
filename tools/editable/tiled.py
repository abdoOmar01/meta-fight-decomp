"""Reads and writes the files of Tiled (https://www.mapeditor.org/)."""
import base64
import gzip
import os
import re
import xml.etree.ElementTree as ET
import zlib

from .common import Mistake, write

HEAD = '<?xml version="1.0" encoding="UTF-8"?>\n'


def save_tileset(folder, name, image, tile, columns, count, down=0, names=None):
    """the picture lies beside it; down: the tiles are drawn that much lower; names: number -> text"""
    rows = (count + columns - 1) // columns
    text = [HEAD, '<tileset version="1.10" name="%s" tilewidth="%d" tileheight="%d" tilecount="%d" columns="%d">\n' % (
        os.path.splitext(os.path.basename(name))[0], tile, tile, count, columns)]
    if down:
        text.append(' <tileoffset x="0" y="%d"/>\n' % down)
    text.append(' <image source="%s" width="%d" height="%d"/>\n' % (image, columns * tile, rows * tile))
    for n, t in sorted((names or {}).items()):
        text.append(' <tile id="%d" type="%s"/>\n' % (n, t))
    write(folder, name, "".join(text) + "</tileset>\n")


def save_map(folder, name, size, tile, tilesets, layers, objects=()):
    """tilesets: (first number, file); layers: (name, rows, more attributes); objects: (layer, colour, [(kind, name, x, y)]),
    places in tiles"""
    w, h = size
    root = ET.Element("map", version="1.10", orientation="orthogonal", renderorder="right-down", width=str(w), height=str(h),
                      tilewidth=str(tile), tileheight=str(tile), infinite="0", nextlayerid=str(len(layers) + len(objects) + 1),
                      nextobjectid=str(sum(len(o[2]) for o in objects) + 1))
    for first, source in tilesets:
        ET.SubElement(root, "tileset", firstgid=str(first), source=source)
    for i, (layer, rows, more) in enumerate(layers):
        e = ET.SubElement(root, "layer", id=str(i + 1), name=layer, width=str(w), height=str(h), **more)
        ET.SubElement(e, "data", encoding="csv").text = "\n" + ",\n".join(",".join(map(str, r)) for r in rows) + "\n"
    number = 0
    for i, (layer, colour, things) in enumerate(objects):
        group = ET.SubElement(root, "objectgroup", id=str(len(layers) + i + 1), name=layer, color=colour, draworder="index")
        for kind, what, x, y in things:
            number += 1
            e = ET.SubElement(group, "object", id=str(number), name=what, type=kind, x=str(x * tile), y=str(y * tile),
                              width=str(tile), height=str(tile))
            e.tail = "\n  "
        if things:
            group.text, group[-1].tail = "\n  ", "\n "
    for i, e in enumerate(root):
        e.tail = "\n" if i == len(root) - 1 else "\n "
    root.text = "\n "
    write(folder, name, HEAD + ET.tostring(root, encoding="unicode") + "\n")


class Map:
    def __init__(self, folder, name):
        self.name = name
        try:
            root = ET.parse(os.path.join(folder, name)).getroot()
        except ET.ParseError as e:
            raise Mistake("%s: %s" % (name, e))
        if root.get("infinite") == "1":
            raise Mistake("%s: switch off Map > Map Properties > Infinite" % name)
        self.size = int(root.get("width")), int(root.get("height"))
        self.tile_size = int(root.get("tilewidth"))
        self.tilesets = []
        for t in root.findall("tileset"):
            if not t.get("source"):
                raise Mistake("%s: the tileset %r must stay a file of its own" % (name, t.get("name")))
            self.tilesets.append((int(t.get("firstgid")), os.path.basename(t.get("source").replace("\\", "/"))))
        self.tilesets.sort()
        if root.find("group") is not None:
            raise Mistake("%s: groups of layers are not possible" % name)
        self.layers = {e.get("name"): self.numbers(e) for e in root.findall("layer")}
        self.groups = root.findall("objectgroup")

    def must_be(self, size):
        if self.size != size:
            raise Mistake("%s: the size must stay %d x %d" % ((self.name,) + size))
        return self

    def numbers(self, layer):
        data = layer.find("data")
        kind, packed = data.get("encoding"), data.get("compression")
        if kind == "csv":
            n = [int(x) for x in data.text.replace("\n", "").split(",") if x.strip()]
        elif kind == "base64" and packed in (None, "", "zlib", "gzip"):
            raw = base64.b64decode(data.text.strip())
            raw = zlib.decompress(raw) if packed == "zlib" else gzip.decompress(raw) if packed == "gzip" else raw
            n = [int.from_bytes(raw[i:i + 4], "little") for i in range(0, len(raw), 4)]
        else:
            raise Mistake("%s: set the map's tile layer format to CSV" % self.name)
        w, h = self.size
        if len(n) != w * h:
            raise Mistake("%s, layer %s: %d tiles instead of %d" % (self.name, layer.get("name"), len(n), w * h))
        return [n[i:i + w] for i in range(0, w * h, w)]

    def tiles(self, layer, source, empty=False):
        """-> rows of the numbers in the tileset with this file name; empty: None can be there, too"""
        if layer not in self.layers:
            raise Mistake("%s: the layer %r is missing" % (self.name, layer))
        out = []
        for y, row in enumerate(self.layers[layer]):
            line = []
            for x, gid in enumerate(row):
                where = "%s, layer %s, column %d, row %d" % (self.name, layer, x, y)
                n = None
                if gid >> 28:
                    raise Mistake("%s: the tile is mirrored or turned, the game cannot do that" % where)
                if gid:
                    first, file = max((t for t in self.tilesets if t[0] <= gid), default=(0, None))
                    if file != source:
                        raise Mistake("%s: the tile is from %s, but only %s belongs here" % (where, file, source))
                    n = gid - first
                elif not empty:
                    raise Mistake("%s: there is no tile" % where)
                line.append(n)
            out.append(line)
        return out

    def objects(self):
        """-> [(kind, name, column, row)] of all object layers, in the order of the file"""
        out = []
        for group in self.groups:
            dx, dy = (float(group.get(k, 0)) for k in ("offsetx", "offsety"))
            for e in group.findall("object"):
                x, y = float(e.get("x", 0)) + dx, float(e.get("y", 0)) + dy
                w, h = float(e.get("width", 0)), float(e.get("height", 0))
                if e.get("gid"):
                    y -= h
                t = self.tile_size
                # with its middle in the block
                x, y = (int((v + size / 2 if size else v) // t) for v, size in ((x, w), (y, h)))
                name = re.sub(r"\s+", " ", e.get("name") or "").strip()
                out.append((e.get("type") or e.get("class") or "", name, x, y))
        return out
