"""Draw the program's own pictures: icon, cover, corner mark and handheld.

Everything here is drawn by this file. Nothing comes from the game, its logo or a console maker.
Usage: python tools/make_logo_art.py
"""
import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
IMG = ROOT / "assets/img"
LINE = (58, 30, 22)
PETAL = [(176, 92, 20), (226, 142, 24), (250, 192, 38), (255, 228, 96), (255, 246, 170)]
SEED = [(62, 32, 24), (92, 50, 30), (128, 74, 38), (168, 106, 54)]
GREEN = [(24, 70, 44), (38, 104, 54), (70, 146, 66), (124, 190, 84)]


def flower(n, petals):
    """A sunflower on a grid of n by n pixels, light from the upper left."""
    im = Image.new("RGBA", (n, n))
    px, c, sub = im.load(), (n - 1) / 2, 5
    disc, reach = n * .165, n * .49

    def petal(dx, dy, turn, far, wide):
        """How far along a petal a point is and how far beside its middle, or None."""
        r, a = math.hypot(dx, dy), math.atan2(dy, dx)
        step = 2 * math.pi / petals
        k = round((a - turn) / step)
        off = a - turn - k * step
        along, side = r * math.cos(off), r * math.sin(off)
        t = (along - disc * .6) / (far - disc * .6)
        if not 0 <= t <= 1:
            return None
        half = wide * math.sin(math.pi * min(1, t * .8 + .2)) ** .75
        return (t, side / half, k * step + turn) if abs(side) <= half else None

    def at(x, y):
        dx, dy = x - c, y - c
        r = math.hypot(dx, dy)
        if r <= disc:
            return "disc", 0, 0, 0
        for layer, turn, far in (("front", -math.pi / 2, reach), ("back", -math.pi / 2 + math.pi / petals, reach * .88)):
            q = petal(dx, dy, turn, far - 1, n * .98 / petals * (1 if layer == "front" else .8))
            if q:
                return layer, *q
        return None

    for y in range(n):
        for x in range(n):
            seen = {}
            for j in range(sub):
                for i in range(sub):
                    q = at(x + (i + .5) / sub - .5, y + (j + .5) / sub - .5)
                    if q:
                        seen.setdefault(q[0], []).append(q)
            if sum(map(len, seen.values())) * 2 < sub * sub:
                continue
            kind, hits = max(seen.items(), key=lambda s: len(s[1]))
            if kind == "disc":
                light = -((x - c) + (y - c)) / disc
                tone = 1 + (light > .55) - (light < -.75) + ((x + y) % 2 and light > -.3)
                px[x, y] = (*SEED[max(0, min(3, tone))], 255)
                continue
            _, t, side, turn = hits[len(hits) // 2]
            facing = math.cos(turn + 3 * math.pi / 4)                    # 1: points to the light
            tone = 2.3 + .9 * facing + (t > .6) * .4 - (t < .3) * .8
            px[x, y] = (*PETAL[round(.3 + .5 * facing) if kind == "back" else max(1, min(4, round(tone)))], 255)
    edge = [(x, y) for y in range(n) for x in range(n) if not px[x, y][3]
            and any(0 <= x + i < n and 0 <= y + j < n and px[x + i, y + j][3] for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1)))]
    for p in edge:
        px[p] = (*LINE, 255)
    # Every front petal has a darker rim on the side away from the light.
    for y in range(n):
        for x in range(n):
            q = at(x, y)
            if q and q[0] == "front" and px[x, y][3] and q[2] * math.sin(q[3] + 3 * math.pi / 4) < -.5:
                px[x, y] = (*PETAL[1], 255)
    # A dark ring parts the seeds from the petals.
    for y in range(n):
        for x in range(n):
            if disc <= math.hypot(x - c, y - c) < disc + .9:
                px[x, y] = (*LINE, 255)
    return im


def large(im, k):
    return im.resize((im.width * k, im.height * k), Image.NEAREST)


def cover():
    """A sunflower on a hill at dusk, with the name in plain letters."""
    w, h = 100, 150
    im = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(im)
    sky = [(38, 44, 92), (58, 62, 118), (92, 82, 140), (142, 102, 148), (196, 126, 138), (236, 160, 120), (250, 198, 126)]
    for y in range(h):
        d.line((0, y, w, y), sky[min(len(sky) - 1, y * len(sky) // 118)])
    for x, y in ((7, 5), (30, 5), (52, 4), (93, 6), (6, 27), (17, 38), (84, 41), (94, 27)):
        d.point((x, y), (255, 244, 214))
    for x in range(w):
        far, near = 112 - int(7 * math.sin(x / 17 + .6)), 124 - int(5 * math.sin(x / 23 + 2.4))
        d.line((x, far, x, h), GREEN[0]); d.point((x, far), GREEN[1])
        d.line((x, near, x, h), GREEN[1]); d.point((x, near), GREEN[3]); d.point((x, near + 1), GREEN[2])
    for i in range(70):
        x, y = i * 37 % w, 130 + i * 11 % 19
        d.line((x, y, x, y + 1), GREEN[2 if i % 3 else 0])
    # Stem and two leaves.
    d.rectangle((48, 82, 52, 131), LINE); d.rectangle((49, 82, 51, 131), GREEN[1]); d.line((49, 82, 49, 131), GREEN[3])
    for s, y in ((-1, 112), (1, 104)):
        for i in range(17):
            x, up, half = 50 + s * (i + 3), y - i // 3, round(4.5 * math.sin(math.pi * (i + 1) / 18))
            d.line((x, up - half - 1, x, up + half + 1), LINE)
            d.line((x, up - half, x, up + half), GREEN[1]); d.line((x, up - half, x, up), GREEN[2])
            d.point((x, up - half), GREEN[3])
    head = flower(54, 10)
    im.alpha_composite(head, (23, 42))
    im = large(im, 4)
    d = ImageDraw.Draw(im)
    fonts = ROOT / "recomp-ui/assets/common/fonts"
    for text, size, y, face in (("MOTHER 3", 62, 52, "Bold"), ("HD Remaster", 34, 124, "Regular"), ("An unofficial fan project", 20, 558, "Regular")):
        font = ImageFont.truetype(str(fonts / f"LatoLatin-{face}.ttf"), size)
        x = (400 - d.textlength(text, font)) / 2
        d.text((x, y + 2), text, (20, 20, 40), font, anchor="lm"); d.text((x, y), text, (255, 246, 226), font, anchor="lm")
    return im


def handheld():
    """Some handheld with a cross, two buttons, two shoulder buttons and a screen."""
    k = 4
    im = Image.new("RGBA", (320 * k, 209 * k))
    d = ImageDraw.Draw(im)
    def box(x0, y0, x1, y1, r, c): d.rounded_rectangle((x0 * k, y0 * k, x1 * k, y1 * k), r * k, c)
    def dot(x, y, r, c): d.ellipse(((x - r) * k, (y - r) * k, (x + r) * k, (y + r) * k), c)
    dark, low, body, high = (36, 42, 60), (66, 84, 112), (92, 116, 150), (136, 162, 194)
    for x0, x1 in ((22, 92), (228, 298)):
        box(x0, 22, x1, 60, 14, dark); box(x0 + 3, 25, x1 - 3, 60, 11, (196, 200, 208))
    box(6, 34, 314, 186, 48, dark); box(9, 37, 311, 183, 45, low); box(9, 37, 309, 179, 44, high); box(12, 40, 311, 180, 43, body)
    box(84, 50, 236, 170, 12, dark); box(97, 61, 223, 148, 3, (120, 134, 126)); box(97, 61, 223, 63, 1, (84, 96, 92))
    for a, b, c in ((1.5, 1.5, low), (0, 0, dark)):
        box(38 + a, 88 + b, 74 + a, 102 + b, 3, c); box(49 + a, 77 + b, 63 + a, 113 + b, 3, c)
    box(40, 90, 72, 100, 2, (206, 210, 218)); box(51, 79, 61, 111, 2, (206, 210, 218)); dot(56, 95, 3, (172, 178, 190))
    for x, y in ((252, 106), (282, 88)):
        dot(x + 1.5, y + 1.5, 11, low); dot(x, y, 11, dark); dot(x, y, 9, (206, 210, 218)); dot(x - 1, y - 1, 7, (226, 228, 234))
    for y in (130, 146):
        dot(66, y, 5, dark); dot(66, y, 3.6, (206, 210, 218))
    for i in range(5):
        box(252 + i * 7, 138, 254.5 + i * 7, 158, 1, dark)
    dot(160, 159, 2, (120, 220, 130))
    return im.resize((320, 209), Image.LANCZOS)


def main():
    f16, f24, f32 = flower(16, 6), flower(24, 8), flower(32, 8)
    sizes = [f16, f24, f32, large(f24, 2), large(f32, 2), large(f32, 4), large(f32, 8)]
    sizes[-1].save(ROOT / "Mother 3.ico", sizes=[i.size for i in sizes], append_images=sizes[:-1])
    sizes[-1].save(IMG / "icon.png", optimize=True)
    mark = Image.new("RGBA", (496, 355))
    mark.alpha_composite(large(f32, 11), (72, 1))
    mark.save(IMG / "brand_mark.tga")
    cover().save(IMG / "boxart_mother3.tga")
    handheld().save(IMG / "pad_gba.tga")
    for name, n in (("mdpi", 108), ("hdpi", 162), ("xhdpi", 216), ("xxhdpi", 324), ("xxxhdpi", 432)):
        im = Image.new("RGBA", (n, n))
        part = large(f32, n // 54)
        im.alpha_composite(part, ((n - part.width) // 2,) * 2)
        im.save(ROOT / f"android/app/src/main/res/mipmap-{name}/ic_launcher_foreground.png", optimize=True)


if __name__ == "__main__":
    main()
