#!/usr/bin/env python3
r"""Turns painting-program brushes into Sketching picture brushes.

    python brushconvert.py <file or folder> ... [--mine | --out <the mod's folder>] [--size 14] [--spacing 1]
                           [--scatter 0.3] [--angle 0] [--invert | --no-invert]

Reads:
    .abr   Photoshop brushes (the sampled brushes in versions 6 and later; the brush settings are not
           read: set Spacing / Scatter / ... in the ini it writes)
    .gbr   GIMP brushes
    .png .jpg .bmp ...   any picture (dark shape on light, or a shape on transparency)

Writes, with --mine: your own brush folder (Documents\My Games\Skyrim Special Edition\Sketching\Brushes),
    <name>.png and 95_Imported.ini side by side. Works while the game runs: press Reload in the Sketch tab.
Or, under --out (default: the current folder; for a mod):
    Textures/Sketching/Brushes/<name>.png             the tip: white, its shape in the alpha channel
    SKSE/Plugins/Sketching/Brushes/95_Imported.ini    a [section] per tip (added to; edit it freely)

Needs Pillow (pip install pillow). Only brushes you own or may use: the pictures go into your mod.
"""
import argparse
import os
import re
import struct
import sys

try:
    from PIL import Image
except ImportError:
    sys.exit("Pillow is needed: pip install pillow")


def u8(b, o): return b[o], o + 1
def u16(b, o): return struct.unpack_from(">H", b, o)[0], o + 2
def u32(b, o): return struct.unpack_from(">I", b, o)[0], o + 4
def i32(b, o): return struct.unpack_from(">i", b, o)[0], o + 4


def packbits(data, o, size):
    out = bytearray()
    while len(out) < size and o < len(data):
        n = data[o]; o += 1
        if n > 127:
            n = 256 - n
            out += bytes([data[o]]) * (n + 1); o += 1
        else:
            out += data[o:o + n + 1]; o += n + 1
    return bytes(out[:size]), o


def read_abr(path):
    """[(name, Image 'L')] - the sampled brushes of an .abr (version 6+; 1/2 a best effort)."""
    data = open(path, "rb").read()
    version, o = u16(data, 0)
    sub, o = u16(data, o)
    tips = []
    base = os.path.splitext(os.path.basename(path))[0]
    if version in (1, 2):
        count = sub
        for i in range(count):
            kind, o = u16(data, o)
            size, o = u32(data, o)
            end = o + size
            if kind == 2:  # sampled
                o += 4 + 2  # misc, spacing
                if version == 2:
                    n, o = u32(data, o); o += n * 2  # a UTF-16 name
                o += 1  # antialiasing
                o += 8  # bounds (short)
                top, o = i32(data, o); left, o = i32(data, o); bottom, o = i32(data, o); right, o = i32(data, o)
                depth, o = u16(data, o); comp, o = u8(data, o)
                img = sample(data, o, right - left, bottom - top, depth, comp)
                if img:
                    tips.append(("%s_%d" % (base, i + 1), img))
            o = end
        return tips
    # version 6, 7, 10: sections "8BIM" + key + length
    while o + 12 <= len(data):
        if data[o:o + 4] != b"8BIM":
            break
        key = data[o + 4:o + 8].decode("latin-1"); o += 8
        length, o = u32(data, o)
        end = o + length
        if key == "samp":
            n = 0
            while o + 4 <= end:
                size, o = u32(data, o)
                padded = size + (-size % 4)
                nxt = o + padded
                p = o + (47 if sub == 1 else 301)
                top, p = i32(data, p); left, p = i32(data, p); bottom, p = i32(data, p); right, p = i32(data, p)
                depth, p = u16(data, p); comp, p = u8(data, p)
                n += 1
                img = sample(data, p, right - left, bottom - top, depth, comp)
                if img:
                    tips.append(("%s_%d" % (base, n), img))
                o = nxt
        o = end + (-length % 2 if False else 0)
    return tips


def sample(data, o, w, h, depth, comp):
    if w <= 0 or h <= 0 or w > 5000 or h > 5000:
        return None
    bpp = max(1, depth // 8)
    if comp == 0:
        raw = data[o:o + w * h * bpp]
    else:
        rows = []
        for _ in range(h):
            n, o = u16(data, o); rows.append(n)
        raw = bytearray()
        for n in rows:
            row, _ = packbits(data, o, w * bpp)
            raw += row; o += n
        raw = bytes(raw)
    if bpp == 2:
        raw = raw[::2]  # 16 bits: the high bytes
    if len(raw) < w * h:
        return None
    return Image.frombytes("L", (w, h), raw[:w * h])


def read_gbr(path):
    data = open(path, "rb").read()
    header, o = u32(data, 0)
    version, o = u32(data, o)
    w, o = u32(data, o); h, o = u32(data, o); bpp, o = u32(data, o)
    name = data[28 if version == 2 else 20:header].split(b"\0")[0].decode("utf-8", "replace") or os.path.splitext(os.path.basename(path))[0]
    body = data[header:header + w * h * bpp]
    if bpp == 1:
        img = Image.frombytes("L", (w, h), body)
    else:
        img = Image.frombytes("RGBA", (w, h), body).getchannel("A")
    return [(name, img)]


def read_picture(path):
    img = Image.open(path)
    if img.mode in ("RGBA", "LA") and img.getchannel("A").getextrema()[0] < 250:
        alpha = img.getchannel("A")
        return [(os.path.splitext(os.path.basename(path))[0], alpha)]
    return [(os.path.splitext(os.path.basename(path))[0], img.convert("L"))]


def to_tip(mask, invert, size):
    if invert is None:
        # a light background (the corners): the dark is the shape
        px = [mask.getpixel(p) for p in ((0, 0), (mask.width - 1, 0), (0, mask.height - 1), (mask.width - 1, mask.height - 1))]
        invert = sum(px) / 4 > 127
    if invert:
        mask = mask.point(lambda v: 255 - v)
    box = mask.getbbox()
    if box:
        mask = mask.crop(box)
    side = max(mask.size)
    square = Image.new("L", (side, side), 0)
    square.paste(mask, ((side - mask.width) // 2, (side - mask.height) // 2))
    if side > size:
        square = square.resize((size, size), Image.LANCZOS)
    tip = Image.new("RGBA", square.size, (255, 255, 255, 0))
    tip.putalpha(square)
    return tip


def my_folder():
    r"""Documents\My Games\Skyrim Special Edition\Sketching\Brushes (Documents where Windows keeps it, OneDrive too)"""
    docs = None
    if os.name == "nt":
        import ctypes
        buf = ctypes.create_unicode_buffer(260)
        if ctypes.windll.shell32.SHGetFolderPathW(None, 5, None, 0, buf) == 0:  # CSIDL_PERSONAL
            docs = buf.value
    docs = docs or os.path.join(os.path.expanduser("~"), "Documents")
    return os.path.join(docs, "My Games", "Skyrim Special Edition", "Sketching", "Brushes")


def ident(name):
    s = re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")
    return ("img_" + s)[:40] or "img_brush"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inputs", nargs="+")
    ap.add_argument("--out", default=".")
    ap.add_argument("--mine", action="store_true", help="into your own brush folder (seen by the game while it runs)")
    ap.add_argument("--size", type=float, default=14, help="the brush's starting size in page pixels")
    ap.add_argument("--spacing", type=float, default=1.0)
    ap.add_argument("--scatter", type=float, default=0.3)
    ap.add_argument("--angle", type=float, default=0, help="random turn (degrees)")
    ap.add_argument("--pixels", type=int, default=256, help="largest tip picture side")
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--invert", dest="invert", action="store_true", default=None)
    g.add_argument("--no-invert", dest="invert", action="store_false")
    a = ap.parse_args()

    files = []
    for p in a.inputs:
        if os.path.isdir(p):
            files += [os.path.join(p, f) for f in sorted(os.listdir(p))]
        else:
            files.append(p)
    if a.mine:
        tex = my_folder()
        ini = os.path.join(tex, "95_Imported.ini")
    else:
        tex = os.path.join(a.out, "Textures", "Sketching", "Brushes")
        ini = os.path.join(a.out, "SKSE", "Plugins", "Sketching", "Brushes", "95_Imported.ini")
    os.makedirs(tex, exist_ok=True)
    os.makedirs(os.path.dirname(ini), exist_ok=True)
    existing = open(ini, encoding="utf-8").read() if os.path.exists(ini) else "; brushes made by tools/brushconvert.py\n"
    added = 0
    for f in files:
        ext = os.path.splitext(f)[1].lower()
        try:
            tips = read_abr(f) if ext == ".abr" else read_gbr(f) if ext == ".gbr" else read_picture(f) if ext in (".png", ".jpg", ".jpeg", ".bmp", ".tga", ".tif", ".tiff") else []
        except Exception as e:  # a file not as expected
            print("skipped %s: %s" % (f, e))
            continue
        if not tips:
            print("no brush found in %s" % f)
        for name, mask in tips:
            tip = to_tip(mask, a.invert, a.pixels)
            sid = ident(name)
            while "[%s]" % sid in existing:
                sid += "_"
            tip.save(os.path.join(tex, sid + ".png"))
            image = "%s.png" % sid if a.mine else "Textures/Sketching/Brushes/%s.png" % sid
            existing += ("\n[%s]\nName=%s\nKind=image\nIcon=12,4 16,8 12,20 8,8 12,4\nImage=%s\nSize=%g\n"
                         "Spacing=%g\nScatter=%g\nSizeJitter=0.2\nAngleJitter=%g\n") % (sid, name[:40], image, a.size, a.spacing, a.scatter, a.angle)
            added += 1
            print("%s -> %s.png (%dx%d)" % (name, sid, tip.width, tip.height))
    open(ini, "w", encoding="utf-8").write(existing)
    print("%d brush(es) added to %s" % (added, ini))
    if a.mine:
        print("In the game: the Sketch tab's Reload button.")


if __name__ == "__main__":
    main()
