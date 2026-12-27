# Paints everything flat in the street on one sheet: road paint, manholes, potholes, traffic
# signs, street names, hand-lettered boards, fruit on trays, adverts, posters and murals.
# Every name on it is invented. Writes SourceArt/Textures/T_Street_D.png (colour + alpha).
#   py Scripts/make_street_art.py
import math
import os
import random

try:
    import numpy as np
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
except ImportError:      # inside Unreal, where only the table below is wanted
    np = None

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "SourceArt", "Textures")
SHEET = 4096
FONTS = "C:/Windows/Fonts/"

# name: x, y, w, h on the sheet, in pixels. street_kit.py reads this table too.
CELLS = {
    # on the road, 512 to a tile
    "zebra": (0, 0, 1024, 512), "ahead": (1024, 0, 256, 512), "left": (1280, 0, 256, 512), "right": (1536, 0, 256, 512), "taxi": (1792, 0, 512, 512), "stopline": (2304, 0, 1024, 128),
    "bay": (2304, 128, 512, 256), "manhole": (3328, 0, 256, 256), "drain": (3584, 0, 256, 128), "oil": (3584, 128, 512, 384), "hole": (0, 512, 512, 512), "patch": (512, 512, 512, 512),
    "cracks": (1024, 512, 512, 512), "litter1": (1536, 512, 512, 512), "litter2": (2048, 512, 512, 512), "leaves": (2560, 512, 512, 512), "wet": (3072, 512, 512, 512), "chalk": (3584, 512, 512, 512),
    # signs
    "stop": (0, 1024, 256, 256), "yield": (256, 1024, 256, 256), "sixty": (512, 1024, 256, 256), "nostop": (768, 1024, 256, 256), "noentry": (1024, 1024, 256, 256), "oneway": (1280, 1024, 512, 192),
    "ranksign": (1792, 1024, 256, 256), "busstop": (2048, 1024, 256, 256), "camera": (2304, 1024, 256, 384), "armed": (2560, 1024, 256, 384), "forsale": (2816, 1024, 384, 384), "roadworks": (3200, 1024, 256, 256),
    "tyres": (3456, 1024, 640, 256),
    # what is sold on a corner
    "tomato": (0, 1408, 256, 256), "banana": (256, 1408, 256, 256), "orange": (512, 1408, 256, 256), "avo": (768, 1408, 256, 256), "onion": (1024, 1408, 256, 256), "crisps": (1280, 1408, 256, 256),
    "sweets": (1536, 1408, 256, 256), "phones": (1792, 1408, 256, 256), "caps": (2048, 1408, 256, 256), "shoes": (2304, 1408, 256, 256), "mielie": (2560, 1408, 256, 256), "cloth": (2816, 1408, 256, 256),
    "fruitboard": (3072, 1408, 512, 256), "airtime": (3584, 1408, 512, 256), "hair": (0, 1664, 512, 384), "shoeboard": (512, 1664, 512, 256), "kota": (1024, 1664, 512, 256), "prices": (1536, 1664, 256, 384),
    # paper: the headline board has its words written by the game
    "headline": (1792, 1664, 256, 384), "healer1": (2048, 1664, 256, 384), "healer2": (2304, 1664, 256, 384), "party1": (2560, 1664, 256, 384), "party2": (2816, 1664, 256, 384), "gig": (3072, 1664, 256, 384),
    "missing": (3328, 1664, 256, 384), "paste": (3584, 1664, 512, 384),
    # adverts, tall and wide
    "ad1": (0, 2048, 384, 640), "ad2": (384, 2048, 384, 640), "ad3": (768, 2048, 384, 640), "ad4": (1152, 2048, 384, 640), "big1": (1536, 2048, 1280, 640), "big2": (2816, 2048, 1280, 640),
    "big3": (0, 2688, 1280, 640), "big4": (1280, 2688, 1280, 640), "tag1": (2560, 2688, 768, 320), "tag2": (2560, 3008, 768, 320), "tag3": (3328, 2688, 768, 320), "tag4": (3328, 3008, 768, 320),
    "mural1": (0, 3328, 768, 768), "mural2": (768, 3328, 768, 768), "mural3": (1536, 3328, 768, 768), "mural4": (2304, 3328, 768, 768),
    # street names, white on green: rows of the two lists in RANDCity.cpp, down first
    "names": (3072, 3328, 1024, 768),
}
DOWN = ["Crown Street", "Goch Street", "Miriam Street", "Ntemi Street", "Sauer Street", "Simmonds Street", "Loveday Street", "Rissik Street", "Eloff Street", "End Street", "Sivewright Avenue", "Berea Road"]


def font(name, size):
    return ImageFont.truetype(FONTS + name, size)


def put(d, xy, text, name, size, ink, width=None, anchor="mm", spacing=4):
    """Text no wider than width."""
    f = font(name, size)
    while width and size > 8 and max(d.textlength(t, font=f) for t in text.split("\n")) > width:
        size -= 2
        f = font(name, size)
    d.multiline_text(xy, text, font=f, fill=ink, anchor=anchor, align="center", spacing=spacing)


def noise(w, h, seed, beta=1.6, lo=1.0):
    rng = np.random.default_rng(seed)
    fy, fx = np.meshgrid(np.fft.fftfreq(h) * h, np.fft.fftfreq(w) * w, indexing="ij")
    f = np.hypot(fx, fy)
    out = np.fft.ifft2(np.fft.fft2(rng.standard_normal((h, w))) * np.where(f >= lo, 1 / np.maximum(f, 1) ** beta, 0)).real
    return (out - out.mean()) / (out.std() + 1e-9)


def worn(im, seed, much=0.5, grain=0.6):
    """Paint that tyres have been over: holes in the alpha."""
    a = np.asarray(im).astype(np.float32).copy()
    n = noise(im.width, im.height, seed, 1.1, 4) * grain + noise(im.width, im.height, seed + 1, 1.8, 1) * 0.8
    a[..., 3] *= np.clip(1.5 - much * 1.4 - n * 0.75, 0, 1)
    return Image.fromarray(a.astype(np.uint8), "RGBA")


def dirty(im, seed, much=0.35):
    """Weather on a board: streaks and blotches, darker towards the bottom."""
    a = np.asarray(im).astype(np.float32).copy()
    n = np.clip(noise(im.width, im.height, seed, 1.6, 1) * 0.5 + 0.5, 0, 1)
    down = np.linspace(0.6, 1.1, im.height)[:, None]
    a[..., :3] *= (1 - much * n * down)[..., None]
    return Image.fromarray(a.astype(np.uint8), "RGBA")


def blank(w, h, fill=(0, 0, 0, 0)):
    return Image.new("RGBA", (w, h), fill)


WHITE, YELLOW = (206, 203, 192, 255), (214, 160, 40, 255)


def road(name, w, h):
    im = blank(w, h)
    d = ImageDraw.Draw(im)
    if name == "zebra":
        for k in range(8):
            d.rectangle((k * w / 8 + 14, 10, k * w / 8 + w / 8 - 34, h - 10), fill=WHITE)
        return worn(im, 1, 0.62)
    if name in ("ahead", "left", "right"):
        d.rectangle((w / 2 - 20, h * 0.34, w / 2 + 20, h - 20), fill=WHITE)
        if name == "ahead":
            d.polygon([(w / 2, 14), (w / 2 - 78, h * 0.36), (w / 2 + 78, h * 0.36)], fill=WHITE)
        else:
            s = -1 if name == "left" else 1
            d.rectangle((min(w / 2, w / 2 + s * 60), h * 0.24, max(w / 2, w / 2 + s * 60) + 0, h * 0.34), fill=WHITE)
            d.rectangle((w / 2 - 20, h * 0.24, w / 2 + 20, h * 0.40), fill=WHITE)
            d.polygon([(w / 2 + s * 118, h * 0.29), (w / 2 + s * 46, h * 0.13), (w / 2 + s * 46, h * 0.45)], fill=WHITE)
        return worn(im, 3 + len(name), 0.6)
    if name == "taxi":
        put(d, (w / 2, h / 2), "TAXI", "arialbd.ttf", 190, YELLOW, w - 30)
        im = im.resize((w, int(h * 1.9)), Image.LANCZOS).crop((0, int(h * 0.45), w, int(h * 0.45) + h))
        return worn(im, 9, 0.55)
    if name == "stopline":
        d.rectangle((8, 24, w - 8, h - 24), fill=WHITE)
        return worn(im, 11, 0.55)
    if name == "bay":           # one end of a parking bay, drawn as a T
        d.rectangle((w - 34, 0, w - 14, h), fill=WHITE)
        d.rectangle((w - 150, 8, w, 26), fill=WHITE)
        return worn(im, 12, 0.6)
    if name == "manhole":
        d.ellipse((10, 10, w - 10, h - 10), fill=(52, 50, 48, 255))
        d.ellipse((24, 24, w - 24, h - 24), fill=(82, 79, 74, 255))
        for i in range(-6, 7):
            for j in range(-6, 7):
                x, y = w / 2 + i * 17, h / 2 + j * 17
                if math.hypot(x - w / 2, y - h / 2) < w / 2 - 34:
                    d.rectangle((x - 5, y - 5, x + 5, y + 5), fill=(60, 57, 53, 255) if (i + j) % 2 else (104, 100, 94, 255))
        put(d, (w / 2, h / 2), "RIOOL\nSEWER", "arialbd.ttf", 26, (44, 42, 40, 255))
        return dirty(im, 13, 0.3)
    if name == "drain":
        d.rectangle((4, 4, w - 4, h - 4), fill=(74, 71, 66, 255))
        for k in range(11):
            d.rectangle((16 + k * 21, 14, 26 + k * 21, h - 14), fill=(12, 12, 12, 255))
        return im
    n1, n2 = noise(w, h, 20 + len(name) * 7, 1.7), noise(w, h, 21 + len(name) * 7, 1.0, 6)
    y, x = np.mgrid[0:h, 0:w]
    r = np.hypot((x - w / 2) / (w / 2), (y - h / 2) / (h / 2)) + 0.13 * n1 + 0.03 * n2
    a = np.zeros((h, w, 4), np.float32)
    if name == "oil":
        a[..., :3] = 14
        a[..., 3] = 235 * np.clip((0.78 - r) * 2.6, 0, 1) * np.clip(0.8 + 0.3 * n1, 0, 1)
    elif name == "hole":        # broken tar, a rim of stones, earth in the middle
        edge = np.clip((0.80 - r) * 14, 0, 1)
        deep = np.clip((0.60 - r) * 6, 0, 1)
        c = np.array((58, 55, 51)) * (1 - deep[..., None]) + np.array((96, 72, 48)) * deep[..., None]
        a[..., :3] = c * (0.72 + 0.16 * n2[..., None]) * (1 - 0.55 * np.exp(-((r - 0.70) / 0.05) ** 2))[..., None]
        a[..., 3] = 255 * edge
    elif name == "patch":       # somebody came and fixed it, squarely
        inside = (np.abs(x - w / 2) < w * 0.44 + 5 * n2) & (np.abs(y - h / 2) < h * 0.40 + 5 * n2)
        seam = np.clip(1 - np.minimum(np.abs(np.abs(x - w / 2) - w * 0.44), np.abs(np.abs(y - h / 2) - h * 0.40)) / 9, 0, 1)
        a[..., :3] = (40 + 5 * n2 + 3 * n1)[..., None] * (1 - 0.6 * seam[..., None])
        a[..., 3] = 255 * inside
    elif name == "cracks":
        rng = random.Random(5)
        d2 = ImageDraw.Draw(im)
        todo = [(w / 2, h / 2, rng.uniform(0, 6.28), 9) for _ in range(5)]
        while todo:
            px, py, q, wide = todo.pop()
            for _ in range(26):
                nx, ny = px + math.cos(q) * 13, py + math.sin(q) * 13
                if not (8 < nx < w - 8 and 8 < ny < h - 8):
                    break
                d2.line((px, py, nx, ny), fill=(24, 23, 22, 255), width=max(1, int(wide)))
                px, py, q = nx, ny, q + rng.gauss(0, 0.32)
                wide *= 0.965
                if rng.random() < 0.10 and wide > 2.5:
                    todo.append((px, py, q + rng.choice((-1, 1)) * rng.uniform(0.6, 1.3), wide * 0.7))
        return im
    elif name in ("litter1", "litter2", "leaves"):
        rng = random.Random(6 + len(name) + (name == "litter2"))
        for _ in range(200 if name == "leaves" else 34):
            px, py, q = rng.gauss(w / 2, w * 0.18), rng.gauss(h / 2, h * 0.18), rng.uniform(0, 6.28)
            if not (24 < px < w - 24 and 24 < py < h - 24):
                continue
            if name == "leaves":
                l, c = rng.uniform(8, 17), rng.choice(((126, 88, 38), (152, 118, 52), (104, 64, 32), (92, 96, 44)))
                pts = [(px + math.cos(q + t) * l * k, py + math.sin(q + t) * l * k) for t, k in ((0, 1.2), (0.7, 0.6), (3.14, 1.0), (-0.7, 0.6))]
            else:
                l, c = rng.uniform(6, 20), rng.choice(((222, 220, 212), (206, 40, 32), (232, 190, 48), (40, 90, 160), (190, 186, 176), (70, 130, 70), (150, 120, 84)))
                pts = [(px + math.cos(q + t) * l * rng.uniform(0.6, 1.3), py + math.sin(q + t) * l * rng.uniform(0.6, 1.3)) for t in (0.4, 1.9, 3.5, 5.2)]
            d.polygon(pts, fill=c + (255,))
        return im
    elif name == "wet":
        a[..., :3] = 22
        a[..., 3] = 190 * np.clip((0.75 - r) * 4, 0, 1)
    elif name == "chalk":       # a morabaraba board somebody scratched on the pavement
        for k in (40, 120, 200):
            d.rectangle((k, k, w - k, h - k), outline=(224, 220, 208, 230), width=6)
        for p, q in (((40, 40), (200, 200)), ((w - 40, 40), (w - 200, 200)), ((40, h - 40), (200, h - 200)), ((w - 40, h - 40), (w - 200, h - 200)), ((w / 2, 40), (w / 2, 200)), ((w / 2, h - 40), (w / 2, h - 200)), ((40, h / 2), (200, h / 2)), ((w - 40, h / 2), (w - 200, h / 2))):
            d.line((*p, *q), fill=(224, 220, 208, 230), width=6)
        return worn(im, 31, 0.4)
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGBA")


def signs(name, w, h):
    im = blank(w, h)
    d = ImageDraw.Draw(im)
    c, m = w / 2, h / 2
    if name == "stop":
        for r, col in ((124, (236, 234, 226, 255)), (112, (168, 20, 22, 255))):
            d.polygon([(c + r * math.cos(math.pi / 8 + k * math.pi / 4), m + r * math.sin(math.pi / 8 + k * math.pi / 4)) for k in range(8)], fill=col)
        put(d, (c, m), "STOP", "arialbd.ttf", 82, (240, 238, 230, 255), 190)
    elif name == "yield":
        d.polygon([(8, 30), (w - 8, 30), (c, h - 12)], fill=(178, 22, 24, 255))
        d.polygon([(54, 56), (w - 54, 56), (c, h - 64)], fill=(238, 236, 228, 255))
    elif name in ("sixty", "nostop", "noentry", "roadworks"):
        d.ellipse((8, 8, w - 8, h - 8), fill=(178, 22, 24, 255))
        if name == "sixty":
            d.ellipse((38, 38, w - 38, h - 38), fill=(240, 238, 230, 255))
            put(d, (c, m + 2), "60", "arialbd.ttf", 118, (22, 22, 22, 255))
        elif name == "nostop":
            d.ellipse((34, 34, w - 34, h - 34), fill=(28, 60, 140, 255))
            for s in (-1, 1):
                d.line((c - 74, m - 74 * s, c + 74, m + 74 * s), fill=(178, 22, 24, 255), width=24)
        elif name == "noentry":
            d.rectangle((44, m - 20, w - 44, m + 20), fill=(240, 238, 230, 255))
        else:
            im = blank(w, h)
            d = ImageDraw.Draw(im)
            d.polygon([(c, 6), (w - 4, h - 12), (4, h - 12)], fill=(178, 22, 24, 255))
            d.polygon([(c, 58), (w - 44, h - 36), (44, h - 36)], fill=(236, 178, 40, 255))
            d.ellipse((c + 2, 92, c + 26, 116), fill=(20, 20, 20, 255))
            d.line((c + 10, 118, c - 8, 168, c + 14, 212), fill=(20, 20, 20, 255), width=14)
            d.line((c - 8, 168, c - 30, 212), fill=(20, 20, 20, 255), width=14)
            d.line((c + 6, 130, c - 34, 160, c - 58, 206), fill=(20, 20, 20, 255), width=8)
    elif name == "oneway":
        d.rectangle((4, 4, w - 4, h - 4), fill=(20, 20, 22, 255), outline=(236, 234, 226, 255), width=6)
        d.polygon([(w - 24, m), (w - 120, 22), (w - 120, m - 26), (30, m - 26), (30, m + 26), (w - 120, m + 26), (w - 120, h - 22)], fill=(236, 234, 226, 255))
        put(d, (w * 0.38, m), "ONE WAY", "arialbd.ttf", 40, (20, 20, 22, 255))
    elif name in ("ranksign", "busstop"):
        d.rounded_rectangle((6, 6, w - 6, h - 6), 18, fill=(24, 62, 146, 255), outline=(236, 234, 226, 255), width=8)
        if name == "ranksign":
            put(d, (c, m - 34), "T", "arialbd.ttf", 150, (236, 234, 226, 255))
            put(d, (c, h - 46), "RANK", "arialbd.ttf", 46, (236, 234, 226, 255))
        else:
            d.rounded_rectangle((46, 52, w - 46, 170), 14, fill=(236, 234, 226, 255))
            for k in range(3):
                d.rectangle((62 + k * 46, 72, 98 + k * 46, 112), fill=(24, 62, 146, 255))
            for x in (72, w - 98):
                d.ellipse((x, 154, x + 28, 182), fill=(20, 20, 22, 255))
            put(d, (c, h - 42), "BUS", "arialbd.ttf", 46, (236, 234, 226, 255))
    elif name == "camera":
        d.rectangle((0, 0, w, h), fill=(236, 186, 34, 255))
        put(d, (c, 70), "CCTV", "arialbd.ttf", 76, (20, 20, 20, 255))
        d.rounded_rectangle((52, 138, 178, 206), 8, fill=(20, 20, 20, 255))
        d.polygon([(178, 154), (212, 138), (212, 206), (178, 190)], fill=(20, 20, 20, 255))
        put(d, (c, 292), "YOU ARE\nBEING WATCHED", "arialbd.ttf", 34, (20, 20, 20, 255), w - 20)
    elif name == "armed":
        d.rectangle((0, 0, w, h), fill=(196, 32, 28, 255))
        put(d, (c, 78), "ARMED\nRESPONSE", "arialbd.ttf", 48, (244, 240, 230, 255), w - 24)
        d.polygon([(c, 150), (c + 62, 176), (c + 50, 262), (c, 304), (c - 50, 262), (c - 62, 176)], fill=(244, 240, 230, 255))
        put(d, (c, 224), "VRS", "ariblk.ttf", 44, (196, 32, 28, 255))
        put(d, (c, 344), "Venter Reaction\nServices", "arialbd.ttf", 26, (244, 240, 230, 255), w - 20)
    elif name == "forsale":
        d.rectangle((0, 0, w, h), fill=(238, 236, 228, 255))
        d.rectangle((0, 0, w, 100), fill=(26, 74, 60, 255))
        put(d, (c, 50), "HOOGERS EIENDOMME", "arialbd.ttf", 34, (238, 236, 228, 255), w - 24)
        put(d, (c, 196), "FOR SALE\nTE KOOP", "ariblk.ttf", 62, (190, 34, 28, 255), w - 30)
        put(d, (c, 330), "Annelie 083 555 0142", "arialbd.ttf", 30, (26, 74, 60, 255), w - 24)
    elif name == "tyres":
        d.rectangle((0, 0, w, h), fill=(236, 200, 44, 255))
        put(d, (c, 82), "TYRES  *  EXHAUSTS", "ariblk.ttf", 58, (24, 24, 24, 255), w - 40)
        put(d, (c, 182), "puncture R80   balancing R60   no credit", "arialbi.ttf", 34, (150, 24, 20, 255), w - 40)
    return dirty(im, 40 + len(name), 0.28)


def goods(name, w, h):
    """Looking down on a tray."""
    rng = random.Random(len(name) * 31 + ord(name[0]))
    im = blank(w, h, (70, 52, 36, 255) if name not in ("cloth", "caps", "shoes", "phones") else (54, 60, 74, 255))
    d = ImageDraw.Draw(im)

    def ball(x, y, r, col):
        for k in range(5):
            t = k / 5
            d.ellipse((x - r * (1 - t) - r * 0.15 * t, y - r * (1 - t) - r * 0.2 * t, x + r * (1 - t) - r * 0.15 * t, y + r * (1 - t) - r * 0.2 * t), fill=tuple(int(min(255, c * (0.62 + 0.55 * t))) for c in col) + (255,))
    if name in ("tomato", "orange", "avo", "onion"):
        col, r = {"tomato": ((200, 40, 26), 19), "orange": ((236, 134, 24), 21), "avo": ((62, 78, 34), 20), "onion": ((176, 112, 62), 18)}[name]
        for px in range(4):                              # little pyramids, as they are sold: five for ten rand
            for py in range(4):
                x, y = 34 + px * 62, 34 + py * 62
                for dx, dy in ((-14, -14), (14, -14), (-14, 14), (14, 14), (0, 0)):
                    ball(x + dx + rng.uniform(-2, 2), y + dy + rng.uniform(-2, 2), r, tuple(c * rng.uniform(0.85, 1.12) for c in col))
    elif name == "banana":
        for k in range(10):
            x, y, q = rng.uniform(40, w - 40), 24 + k * 23, rng.uniform(-0.5, 0.5)
            for j in range(6):
                a = q + (j - 2.5) * 0.17
                c = rng.uniform(0.85, 1.08)
                pts = [(x + math.cos(a + t) * 46 * 1.0, y + 34 - math.sin(a + 1.2 + t * 0.5) * 34 + t * 26) for t in (-0.75, -0.4, 0, 0.4, 0.75)]
                d.line(pts, fill=(int(226 * c), int(184 * c), int(50 * c), 255), width=15, joint="curve")
                d.line(pts, fill=(int(246 * c), int(212 * c), int(92 * c), 255), width=5, joint="curve")
    elif name == "mielie":
        for k in range(26):
            x, y, q = rng.uniform(20, w - 20), rng.uniform(10, h - 10), rng.uniform(-0.35, 0.35)
            d.line((x - 44 * math.cos(q), y - 44 * math.sin(q), x + 44 * math.cos(q), y + 44 * math.sin(q)), fill=(96, 128, 52, 255), width=24)
            d.line((x - 14 * math.cos(q), y - 14 * math.sin(q), x + 46 * math.cos(q), y + 46 * math.sin(q)), fill=(228, 190, 82, 255), width=15)
    elif name in ("crisps", "sweets"):
        n = 5 if name == "crisps" else 9
        for px in range(n):
            for py in range(n):
                s = w / n
                col = rng.choice(((206, 34, 34), (238, 190, 30), (36, 120, 62), (32, 84, 170), (230, 110, 30), (132, 44, 130)))
                x, y = px * s + rng.uniform(1, 5), py * s + rng.uniform(1, 5)
                d.rounded_rectangle((x, y, x + s - 5, y + s - 5), 4, fill=col + (255,))
                d.ellipse((x + s * 0.2, y + s * 0.3, x + s * 0.7, y + s * 0.62), fill=(246, 240, 222, 255))
    elif name == "phones":
        for px in range(6):
            for py in range(4):
                x, y = 12 + px * 41, 12 + py * 62
                d.rounded_rectangle((x, y, x + 30, y + 52), 5, fill=rng.choice(((18, 18, 20), (190, 190, 194), (160, 36, 40), (30, 60, 120))) + (255,))
                d.rectangle((x + 3, y + 6, x + 27, y + 44), fill=rng.choice(((40, 80, 130), (30, 30, 34), (150, 90, 160), (60, 130, 110))) + (255,))
    elif name in ("caps", "shoes", "cloth"):
        for k in range(24 if name != "cloth" else 14):
            col = rng.choice(((30, 30, 34), (190, 30, 34), (236, 232, 222), (34, 64, 130), (232, 180, 40), (40, 100, 60), (120, 80, 50)))
            if name == "caps":
                x, y = 34 + (k % 5) * 48, 30 + (k // 5) * 48
                ball(x, y, 20, col)
                d.pieslice((x - 22, y + 2, x + 22, y + 38), 0, 180, fill=tuple(int(q * 0.8) for q in col) + (255,))
            elif name == "shoes":
                x, y = 26 + (k % 6) * 41, 36 + (k // 6) * 62
                d.ellipse((x - 11, y - 26, x + 11, y + 26), fill=col + (255,))
                d.ellipse((x - 7, y + 2, x + 7, y + 22), fill=(24, 20, 18, 255))
            else:
                x, y = (k % 2) * w / 2, (k // 2) * h / 7
                d.rectangle((x + 3, y + 2, x + w / 2 - 3, y + h / 7 - 2), fill=col + (255,))
                for j in range(4):
                    d.line((x + 3, y + 7 + j * 8, x + w / 2 - 3, y + 7 + j * 8), fill=tuple(int(q * 0.75) for q in col) + (255,), width=2)
    return dirty(im, 60 + len(name), 0.18)


def boards(name, w, h):
    """Painted by hand on whatever was lying about."""
    base = {"fruitboard": (238, 232, 212), "airtime": (30, 78, 158), "hair": (244, 214, 60), "shoeboard": (92, 60, 40), "kota": (204, 40, 32), "prices": (32, 34, 32)}[name]
    im = blank(w, h, base + (255,))
    d = ImageDraw.Draw(im)
    c = w / 2
    if name == "fruitboard":
        put(d, (c, 66), "FRESH FRUIT", "comicbd.ttf", 72, (182, 34, 28, 255), w - 30)
        put(d, (c, 172), "5 for R10\nbananas  naartjies  avos", "comic.ttf", 38, (30, 90, 44, 255), w - 30)
    elif name == "airtime":
        put(d, (c, 68), "AIRTIME", "ariblk.ttf", 84, (246, 240, 226, 255), w - 30)
        put(d, (c, 180), "electricity  *  data  *  loose draw R3", "comicbd.ttf", 32, (246, 214, 70, 255), w - 24)
    elif name == "hair":
        put(d, (c, 56), "SIS GRACE HAIR SALON", "comicbd.ttf", 48, (150, 24, 60, 255), w - 24)
        rng = random.Random(2)
        for k in range(4):         # the heads on the board, each with another style
            x, y = 74 + k * 122, 196
            hair = [(x - 44, y - 58, x + 44, y + 26), (x - 36, y - 66, x + 36, y + 8), (x - 52, y - 50, x + 52, y + 66), (x - 40, y - 52, x + 40, y + 14)][k]
            d.ellipse(hair, fill=(22, 16, 14, 255))
            d.ellipse((x - 32, y - 40, x + 32, y + 44), fill=((112, 72, 50), (136, 90, 62), (94, 60, 42), (124, 80, 56))[k] + (255,))
            d.pieslice((x - 34, y - 46, x + 34, y + 12), 180, 360, fill=(22, 16, 14, 255))
            for j in range(7 if k in (1, 2) else 0):
                d.line((x - 30 + j * 10, y - 44, x - 36 + j * 12, y + (56 if k == 2 else -4)), fill=(60, 40, 32, 255), width=3)
            d.arc((x - 12, y + 12, x + 12, y + 30), 20, 160, fill=(150, 40, 44, 255), width=4)
            for s in (-12, 12):
                d.ellipse((x + s - 4, y - 6, x + s + 4, y + 2), fill=(24, 20, 20, 255))
        put(d, (c, 326), "braids R250   bonding   dreads   cut R50", "comicbd.ttf", 32, (30, 30, 34, 255), w - 24)
    elif name == "shoeboard":
        put(d, (c, 76), "SHOE  REPAIR", "comicbd.ttf", 66, (244, 222, 160, 255), w - 30)
        put(d, (c, 180), "while you wait.  soles, zips, keys", "comic.ttf", 34, (236, 226, 206, 255), w - 30)
    elif name == "kota":
        put(d, (c, 78), "KOTA   R35", "ariblk.ttf", 84, (250, 226, 80, 255), w - 30)
        put(d, (c, 186), "chips  polony  atchar  russian  +egg R6", "comicbd.ttf", 30, (250, 244, 230, 255), w - 24)
    else:
        put(d, (c, 52), "TODAY", "comicbd.ttf", 48, (240, 236, 226, 255))
        put(d, (c, 220), "pap & wors  R60\nmogodu  R55\nwings  R50\ntea  R12\n\nno credit\ntoday", "comic.ttf", 31, (236, 226, 190, 255), w - 20, spacing=8)
    return dirty(im, 70 + len(name), 0.3)


def paper(name, w, h):
    im = blank(w, h)
    d = ImageDraw.Draw(im)
    c = w / 2
    sheet = {"headline": (240, 238, 230), "healer1": (246, 226, 70), "healer2": (240, 150, 190), "party1": (236, 236, 232), "party2": (232, 236, 230), "gig": (22, 18, 34), "missing": (238, 236, 228)}.get(name, (238, 234, 222))
    if name != "paste":
        d.rectangle((6, 6, w - 6, h - 6), fill=sheet + (255,))
    if name == "headline":
        d.rectangle((6, 6, w - 6, 76), fill=(168, 24, 22, 255))
        put(d, (c, 41), "THE REEF LEDGER", "georgiab.ttf", 34, (244, 240, 230, 255), w - 30)
        d.rectangle((6, h - 44, w - 6, h - 6), fill=(24, 24, 24, 255))
        put(d, (c, h - 25), "OUT TODAY", "arialbd.ttf", 22, (244, 240, 230, 255))
    elif name == "healer1":
        put(d, (c, 62), "PROF KATO", "ariblk.ttf", 42, (150, 20, 20, 255), w - 24)
        put(d, (c, 208), "LOST LOVER\nLOTTO NUMBERS\nCOURT CASES\nLOST TENDERS\nback in 3 days", "arialbd.ttf", 28, (20, 20, 20, 255), w - 20, spacing=8)
        put(d, (c, 344), "071 555 0199", "arialbd.ttf", 32, (150, 20, 20, 255), w - 20)
    elif name == "healer2":
        put(d, (c, 58), "MAMA ZINHLE", "ariblk.ttf", 40, (60, 10, 70, 255), w - 24)
        put(d, (c, 204), "Bad luck\nBad neighbours\nBad boss\n\nPay after results", "arialbd.ttf", 30, (20, 20, 20, 255), w - 20, spacing=8)
        put(d, (c, 344), "061 555 0117", "arialbd.ttf", 32, (60, 10, 70, 255), w - 20)
    elif name in ("party1", "party2"):
        col, title, line = ((190, 28, 34), "VOTE\nMABUZA", "He knows where\neverything is") if name == "party1" else ((20, 104, 60), "FORWARD\nTOGETHER", "Ward 124.\nThis time for real.")
        d.rectangle((6, 6, w - 6, 214), fill=col + (255,))
        d.ellipse((c - 48, 40, c + 48, 142), fill=(96, 62, 44, 255))
        d.pieslice((c - 52, 34, c + 52, 126), 180, 360, fill=(26, 20, 18, 255))
        d.polygon([(c - 86, 214), (c - 60, 150), (c + 60, 150), (c + 86, 214)], fill=(26, 28, 36, 255))
        d.polygon([(c - 16, 150), (c + 16, 150), (c, 206)], fill=(240, 238, 230, 255))
        put(d, (c, 266), title, "ariblk.ttf", 40, col + (255,), w - 24)
        put(d, (c, 344), line, "arialbd.ttf", 22, (24, 24, 24, 255), w - 24)
    elif name == "gig":
        for k in range(9):
            d.arc((c - 40 - k * 22, 120 - k * 22, c + 40 + k * 22, 200 + k * 22), 180, 360, fill=(236, 90 + k * 14, 40, 255), width=7)
        put(d, (c, 246), "KASI SUNDAYS", "ariblk.ttf", 36, (250, 214, 80, 255), w - 24)
        put(d, (c, 318), "amapiano till late\nMaboneng rooftop  R100", "arialbd.ttf", 22, (240, 236, 230, 255), w - 24)
    elif name == "missing":
        put(d, (c, 44), "MISSING", "ariblk.ttf", 48, (176, 20, 20, 255), w - 24)
        d.rectangle((52, 84, w - 52, 226), fill=(150, 146, 138, 255))
        put(d, (c, 155), "R12 million\nclinic", "arialbd.ttf", 26, (40, 38, 36, 255), w - 110)
        put(d, (c, 304), "Last seen: the budget.\nAnswers to: tender\nSCM 114/26", "arialbd.ttf", 22, (24, 24, 24, 255), w - 24, spacing=8)
    else:       # a wall where posters have been pasted and torn off for years
        rng = random.Random(8)
        for _ in range(26):
            x, y, pw, ph = rng.uniform(0, w - 100), rng.uniform(0, h - 130), rng.uniform(70, 150), rng.uniform(100, 180)
            col = rng.choice(((238, 234, 222), (246, 226, 70), (236, 150, 186), (200, 220, 232), (222, 214, 196), (232, 120, 60)))
            pts = [(x + rng.uniform(-6, 6), y), (x + pw, y + rng.uniform(-5, 5)), (x + pw + rng.uniform(-30, 0), y + ph * rng.uniform(0.6, 1)), (x + pw * 0.5, y + ph * rng.uniform(0.7, 1.1)), (x, y + ph * rng.uniform(0.5, 1))]
            d.polygon(pts, fill=tuple(int(q * rng.uniform(0.75, 1)) for q in col) + (255,))
            for k in range(3):
                d.rectangle((x + 10, y + 12 + k * 20, x + pw * rng.uniform(0.5, 0.8), y + 20 + k * 20), fill=(60, 56, 52, 255))
    return dirty(im, 80 + len(name) + (name[-1] == "2"), 0.35)


ADS = {
    "ad1": ((26, 34, 60), (244, 190, 60), "GOUDVELD\nSAVINGS", "Your money.\nOur weekend."), "ad2": ((214, 60, 40), (250, 240, 220), "BHUBESI\nCELLULAR", "Free minutes.\nAfter midnight."),
    "ad3": ((236, 226, 200), (120, 30, 40), "OUMA TRUI\nRUSKS", "Dip first.\nTalk later."), "ad4": ((20, 84, 70), (240, 236, 210), "KHANYISA\nSOLAR", "Stage 6?\nWhat stage 6."),
    "big1": ((30, 30, 34), (236, 180, 40), "SIYAKHA CIVILS", "Building tomorrow. Invoicing today."), "big2": ((190, 34, 30), (248, 240, 226), "MZANSI MATTRESS KING", "Sleep like the committee."),
    "big3": ((12, 62, 110), (240, 240, 236), "PARKTOWN HEIGHTS", "24 units left. Security, sunsets, a wall."), "big4": ((236, 200, 60), (30, 26, 24), "HIGHVELD LONG DISTANCE", "Durban. Polokwane. No questions."),
}


def advert(name, w, h):
    back, ink, title, line = ADS[name]
    im = blank(w, h, back + (255,))
    d = ImageDraw.Draw(im)
    rng = random.Random(name)
    tall = h > w
    # A bold shape or two: sun, hills, blocks. Printed adverts of the cheap kind.
    s = min(w, h)
    d.ellipse((w * 0.5 - s * 0.30, h * 0.16, w * 0.5 + s * 0.30, h * 0.16 + s * 0.60) if tall else (w * 0.70, h * 0.10, w * 0.70 + s * 0.62, h * 0.10 + s * 0.62), fill=tuple(int(back[k] * 0.55 + ink[k] * 0.45) for k in range(3)) + (255,))
    for k in range(7):
        x = (w if tall else w * 0.62) * k / 7 + (0 if tall else w * 0.38)
        top = h * (0.62 if tall else 0.80) - rng.uniform(0.05, 0.30) * s
        d.rectangle((x, top, x + s * 0.13, h * (0.64 if tall else 0.84)), fill=tuple(int(q * 0.6) for q in back) + (255,))
    d.rectangle((0, h * (0.64 if tall else 0.84), w, h), fill=tuple(int(q * 0.7) for q in back) + (255,))
    if tall:
        put(d, (w / 2, h * 0.10), title, "ariblk.ttf", 58, ink + (255,), w - 36)
        put(d, (w / 2, h * 0.80), line, "arialbd.ttf", 46, (246, 242, 230, 255), w - 36, spacing=10)
    else:
        put(d, (w * 0.36, h * 0.34), title, "ariblk.ttf", 110, ink + (255,), w * 0.66)
        put(d, (w * 0.36, h * 0.62), line, "arialbi.ttf", 54, (246, 242, 230, 255) if sum(back) < 500 else (40, 34, 30, 255), w * 0.64)
    return dirty(im, 90 + len(title), 0.22)


def tag(name, w, h):
    """Spray paint: a fat outline round letters nobody can read."""
    rng = random.Random(name + "x")
    inks = [((226, 226, 222), (20, 20, 24)), ((52, 160, 200), (16, 20, 40)), ((236, 90, 60), (30, 14, 14)), ((160, 210, 70), (18, 30, 16))]
    fill, line = inks[int(name[-1]) - 1]
    im = blank(w, h)
    d = ImageDraw.Draw(im)
    word = {"tag1": "KASI", "tag2": "JOZI", "tag3": "EGOLI", "tag4": "2001"}[name]
    n = len(word)
    for grow_, col in ((26, line), (9, fill)):
        rng2 = random.Random(name)
        for i, ch in enumerate(word):
            layer = blank(w, h)
            f = font("ariblk.ttf", 210)
            ImageDraw.Draw(layer).text((w * (i + 0.5) / n, h * 0.52 + rng2.uniform(-14, 14)), ch, font=f, fill=col + (255,), anchor="mm", stroke_width=grow_, stroke_fill=col + (255,))
            layer = layer.rotate(rng2.uniform(-13, 13), center=(w * (i + 0.5) / n, h / 2), resample=Image.BICUBIC)
            im.alpha_composite(layer)
    d = ImageDraw.Draw(im)
    for _ in range(10):        # drips
        x = rng.uniform(40, w - 40)
        d.line((x, h * 0.72, x, h * rng.uniform(0.8, 0.98)), fill=line + (255,), width=5)
    return worn(im, 100 + n, 0.35, 0.3)


def mural(name, w, h):
    """The big painted walls of the east side."""
    rng = random.Random(name)
    im = blank(w, h, (238, 226, 200, 255))
    d = ImageDraw.Draw(im)
    pal = [(24, 24, 28), (206, 52, 40), (238, 176, 44), (32, 98, 150), (40, 130, 92), (240, 236, 224)]
    if name == "mural1":       # bands and stepped triangles in the geometric manner of painted homesteads
        rows = 6
        for r in range(rows):
            y0, s = r * h / rows, h / rows
            d.rectangle((0, y0, w, y0 + s), fill=(240, 236, 224, 255))
            col, col2 = pal[1 + r % 4], pal[1 + (r + 2) % 4]
            for k in range(4):
                x0, q = k * w / 4, w / 4
                d.polygon([(x0 + 8, y0 + s - 8), (x0 + q / 2, y0 + 10), (x0 + q - 8, y0 + s - 8)], fill=col + (255,), outline=(24, 24, 28, 255))
                d.polygon([(x0 + q * 0.28, y0 + s - 8), (x0 + q / 2, y0 + s * 0.42), (x0 + q * 0.72, y0 + s - 8)], fill=col2 + (255,), outline=(24, 24, 28, 255))
            d.rectangle((0, y0, w, y0 + 9), fill=(24, 24, 28, 255))
    elif name == "mural2":     # a face, in flat pieces, looking up
        d.rectangle((0, 0, w, h), fill=(32, 98, 150, 255))
        for k in range(12):
            a = k * math.pi / 6
            d.polygon([(w * 0.52, h * 0.40), (w * 0.52 + math.cos(a) * w, h * 0.40 + math.sin(a) * w), (w * 0.52 + math.cos(a + 0.26) * w, h * 0.40 + math.sin(a + 0.26) * w)], fill=(238, 176, 44, 255))
        d.polygon([(w * 0.20, h), (w * 0.30, h * 0.74), (w * 0.76, h * 0.74), (w * 0.88, h)], fill=(206, 52, 40, 255))
        d.polygon([(w * 0.42, h * 0.80), (w * 0.42, h * 0.58), (w * 0.62, h * 0.58), (w * 0.62, h * 0.80), (w * 0.52, h * 0.86)], fill=(94, 58, 42, 255))
        d.ellipse((w * 0.30, h * 0.14, w * 0.74, h * 0.68), fill=(124, 78, 54, 255))
        d.pieslice((w * 0.30, h * 0.14, w * 0.74, h * 0.68), -90, 90, fill=(150, 98, 68, 255))
        d.ellipse((w * 0.20, h * 0.02, w * 0.84, h * 0.36), fill=(24, 20, 22, 255))
        for k in range(9):
            d.rectangle((w * (0.24 + 0.066 * k), h * 0.18, w * (0.27 + 0.066 * k), h * 0.24), fill=pal[1 + k % 4] + (255,))
        for x in (0.42, 0.60):
            d.ellipse((w * x - 34, h * 0.40 - 15, w * x + 34, h * 0.40 + 15), fill=(240, 236, 224, 255))
            d.ellipse((w * x - 13, h * 0.39 - 15, w * x + 13, h * 0.39 + 13), fill=(24, 20, 22, 255))
            d.arc((w * x - 44, h * 0.33 - 20, w * x + 44, h * 0.33 + 34), 200, 340, fill=(24, 20, 22, 255), width=10)
        d.polygon([(w * 0.51, h * 0.40), (w * 0.47, h * 0.53), (w * 0.55, h * 0.53)], fill=(104, 64, 46, 255))
        d.pieslice((w * 0.42, h * 0.54, w * 0.60, h * 0.62), 0, 180, fill=(170, 50, 54, 255))
        d.pieslice((w * 0.42, h * 0.55, w * 0.60, h * 0.60), 180, 360, fill=(150, 40, 46, 255))
    elif name == "mural3":     # the skyline, the tower and a taxi
        for k in range(8):
            d.rectangle((0, k * h / 12, w, (k + 1) * h / 12 + 2), fill=mix3((60, 30, 90), (244, 150, 60), k / 7) + (255,))
        d.rectangle((0, h * 8 / 12, w, h), fill=(40, 34, 46, 255))
        d.ellipse((w * 0.36, h * 0.30, w * 0.64, h * 0.58), fill=(250, 214, 110, 255))
        x = 0
        while x < w:
            b, t = rng.uniform(40, 96), rng.uniform(0.24, 0.52)
            d.rectangle((x, h * (0.70 - t * 0.6), x + b, h * 0.70), fill=(34, 26, 48, 255))
            for i in range(int(b // 18)):
                for j in range(9):
                    if rng.random() < 0.4:
                        d.rectangle((x + 6 + i * 18, h * (0.70 - t * 0.6) + 10 + j * 22, x + 14 + i * 18, h * (0.70 - t * 0.6) + 20 + j * 22), fill=(246, 196, 90, 255))
            x += b + 4
        d.rectangle((w * 0.72, h * 0.10, w * 0.745, h * 0.70), fill=(28, 22, 40, 255))
        d.rectangle((w * 0.70, h * 0.17, w * 0.765, h * 0.23), fill=(28, 22, 40, 255))
        d.rounded_rectangle((w * 0.14, h * 0.72, w * 0.66, h * 0.90), 26, fill=(240, 236, 224, 255))
        d.rectangle((w * 0.14, h * 0.82, w * 0.66, h * 0.845), fill=(206, 52, 40, 255))
        for k in range(5):
            d.rectangle((w * (0.17 + 0.095 * k), h * 0.745, w * (0.245 + 0.095 * k), h * 0.80), fill=(60, 90, 120, 255))
        for x in (0.24, 0.56):
            d.ellipse((w * x - 32, h * 0.90 - 32, w * x + 32, h * 0.90 + 32), fill=(20, 20, 22, 255))
            d.ellipse((w * x - 13, h * 0.90 - 13, w * x + 13, h * 0.90 + 13), fill=(200, 196, 188, 255))
    else:                      # colour blocks, a pointing hand and two words
        for k in range(7):
            for j in range(7):
                d.rectangle((k * w / 7, j * h / 7, (k + 1) * w / 7, (j + 1) * h / 7), fill=pal[1 + (k * 3 + j * 5 + (k * j) % 3) % 5] + (255,))
        d.rounded_rectangle((w * 0.10, h * 0.30, w * 0.90, h * 0.70), 20, fill=(24, 24, 28, 255))
        put(d, (w / 2, h * 0.42), "NOTHING FOR US", "ariblk.ttf", 72, (240, 236, 224, 255), w * 0.74)
        put(d, (w / 2, h * 0.58), "WITHOUT AN INVOICE", "ariblk.ttf", 72, (238, 176, 44, 255), w * 0.74)
    return dirty(im, 110 + int(name[-1]), 0.30)


def mix3(a, b, t):
    return tuple(int(a[k] + (b[k] - a[k]) * t) for k in range(3))


def names(w, h, lists):
    """One board a row: twelve streets that run north and south on the left, twelve across on the right."""
    im = blank(w, h)
    d = ImageDraw.Draw(im)
    rows = 12
    for side, some in enumerate(lists):
        for i, text in enumerate(some):
            x0, y0, bw, bh = side * w / 2 + 6, i * h / rows + 5, w / 2 - 12, h / rows - 10
            d.rounded_rectangle((x0, y0, x0 + bw, y0 + bh), 8, fill=(20, 72, 48, 255), outline=(232, 230, 220, 255), width=4)
            put(d, (x0 + bw / 2, y0 + bh / 2), text.upper(), "arialbd.ttf", 36, (236, 234, 224, 255), bw - 40)
    return dirty(im, 130, 0.18)


def street_names():
    """As RANDCity.cpp has them: the one place that knows."""
    import re
    src = open(os.path.join(ROOT, "Source", "RAND", "RANDCity.cpp"), encoding="utf-8-sig").read()
    body = src[src.index("FString URANDCity::StreetName"):]
    found = re.findall(r'TEXT\("([^"]+)"\)', body)[:24]
    assert len(found) == 24, found
    return found


def sheet():
    out = Image.new("RGBA", (SHEET, SHEET), (0, 0, 0, 0))
    found = street_names()
    across, down = found[:12], found[12:]
    for name, (x, y, w, h) in CELLS.items():
        if y < 1024:
            im = road(name, w, h)
        elif y < 1408:
            im = signs(name, w, h)
        elif name in ("tomato", "banana", "orange", "avo", "onion", "crisps", "sweets", "phones", "caps", "shoes", "mielie", "cloth"):
            im = goods(name, w, h)
        elif name in ("fruitboard", "airtime", "hair", "shoeboard", "kota", "prices"):
            im = boards(name, w, h)
        elif y < 2048:
            im = paper(name, w, h)
        elif name.startswith(("ad", "big")):
            im = advert(name, w, h)
        elif name.startswith("tag"):
            im = tag(name, w, h)
        elif name.startswith("mural"):
            im = mural(name, w, h)
        else:
            im = names(w, h, (across, down))
        assert im.size == (w, h), (name, im.size)
        out.paste(im, (x, y))
    # Colour under the holes, so shrinking does not draw a dark rim.
    a = np.asarray(out).astype(np.float32)
    rgb, al = a[..., :3] * (a[..., 3:] / 255), a[..., 3] / 255
    f = ImageFilter.GaussianBlur(7)
    soft = np.stack([np.asarray(Image.fromarray(np.clip(rgb[..., k], 0, 255).astype(np.uint8)).filter(f)).astype(np.float32) for k in range(3)], -1)
    we = np.asarray(Image.fromarray((al * 255).astype(np.uint8)).filter(f)).astype(np.float32)[..., None] / 255
    fill = np.where(we > 0.01, soft / np.maximum(we, 0.01), 60)
    a[..., :3] = np.where(al[..., None] > 0.02, a[..., :3], fill)
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGBA")


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    s = sheet()
    s.save(os.path.join(OUT, "T_Street_D.png"))
    print("street art", s.size, len(CELLS), "cells")
