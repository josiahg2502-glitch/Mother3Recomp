"""Draw the start screens' lettering and logos as outlines: src/hd2d/opening_data.hpp.

The game shows these pages at 240x160. Here every line of text is set again in the
Lato that recomp-ui brings along (c) 2010-2015 Lukasz Dziedzic, SIL Open Font License
1.1, and the logos are the shapes in shapes.py. Everything stands in the original's
own pixels, so that the game can draw it at any size over the same spot.
Usage: python tools/opening/make_opening.py
"""
from pathlib import Path

import shapes
from outline import Font, drawn, flat

ROOT = Path(__file__).resolve().parents[2]
FONTS = ROOT / "recomp-ui/assets/common/fonts"
OUT = ROOT / "src/hd2d/opening_data.hpp"


marks, index, pages = [], {}, {}


def mark(key, outline, scale):
    if key not in index:
        index[key] = len(marks)
        marks.append(flat(outline, scale))
    return index[key]


def shape(page, ink, path):
    pages.setdefault(page, []).append((ink, mark(path, drawn(path), 100), 0.0, 0.0, .01, .01, 0.0))


def text(page, ink, words, font, left, right, base, cap, *, size=None, slant=0.0, justify=False, center=None, narrow=1.0):
    """A line between left and right (or around center), its capitals cap pixels high."""
    f = fonts[font]
    em = cap / f.cap
    wide = em * narrow
    parts = words.split(" ")
    if center is not None:
        width = f.reach(words) * wide
        left, right = center - width / 2, center + width / 2
    if justify:
        track, gap = 0.0, (right - left - sum(f.reach(p) for p in parts) * wide) / (len(parts) - 1)
    else:
        track = (right - left - f.reach(words) * wide) / max(1, len(words) - 1)
        gap = f.reach(" ") * wide + 2 * track
    x = left
    for part in parts:
        for i, c in enumerate(part):
            g = mark((font, c), f.outline(c), 1)
            pages.setdefault(page, []).append((ink, g, x, base, wide / 1000, em / 1000, slant))
            x += (f.reach(part[i:i + 2]) - f.reach(part[i + 1:i + 2]) if i + 1 < len(part) else f.reach(c)) * wide
            if i + 1 < len(part):
                x += track
        x += gap


def kana(page, ink, words, left, right, middle):
    """Japanese: every letter in a square of its own."""
    em = (right - left) / len(words)
    for i, c in enumerate(words):
        if c != "\u3000":
            if c not in others:
                others[c] = fonts["plain"].reach(c), flat(fonts["plain"].outline(c), 1)
            if ("more", c) not in index:
                index["more", c] = len(marks)
                marks.append(others[c][1])
            pages.setdefault(page, []).append((ink, index["more", c], left + em * (i + .5 - others[c][0] / 2), middle + .38 * em, em / 1000, em / 1000, 0.0))


def cyrillic(page, ink, words, left, base, cap, *, heavy=False, slant=0.0, center=None):
    """A line of Open Sans, from left on or around center. Returns where it ends."""
    lato = fonts["bold" if heavy else "plain"]
    find = lambda c: bolder[c] if heavy and c in bolder else others[c] if c in others else (lato.reach(c), flat(lato.outline(c), 1))
    em = cap / .714
    if center is not None:
        left = center - sum(find(c)[0] for c in words) * em / 2
    for c in words:
        wide, m = find(c)
        if c != " ":
            k = "heavy" if heavy else "more", c
            if k not in index:
                index[k] = len(marks)
                marks.append(m)
            pages.setdefault(page, []).append((ink, index[k], left, base, em / 1000, em / 1000, slant))
        left += wide * em
    return left


bolder, others = {}, {}
for row in (ROOT / "tools/opening/letters.txt").read_text(encoding="utf-8").splitlines():
    if row[0] not in "#*":
        c, wide, *m = row.split()
        others[chr(int(c, 16))] = float(wide), [int(v) for v in m]
    elif row[0] == "*":
        c, wide, *m = row[1:].split()
        bolder[chr(int(c, 16))] = float(wide), [int(v) for v in m]
fonts = {"bold": Font(FONTS / "LatoLatin-Bold.ttf"), "plain": Font(FONTS / "LatoLatin-Regular.ttf")}
shapes.lay(shape, text)
shapes.languages(shape, text, kana, lambda words, font, cap: fonts[font].reach(words) * cap / fonts[font].cap, cyrillic)
letters = [(mark(("plain", c), fonts["plain"].outline(c), 1), fonts["plain"].reach(c)) for c in map(chr, range(32, 127))]
# The game's own table: ASCII but for quotation marks, a bullet, the four letters of the PSI and a note.
OWN = {0x23: "\u00b7", 0x3C: "\u201c", 0x3E: "\u201d", 0x5C: "\u00df", 0x5E: "\u03a9", 0x7B: "[", 0x7D: "]", 0x7F: "\u00df"}
SIGNS = {0x40: (shapes.DIAMOND, .4), 0x5B: (shapes.ALPHA, .56), 0x5D: (shapes.GAMMA, .5), 0x7C: (shapes.NOTE, .52)}
own = [(mark(SIGNS[c][0], drawn(SIGNS[c][0]), 1), SIGNS[c][1]) if c in SIGNS else
       (mark(("plain", OWN.get(c, chr(c))), fonts["plain"].outline(OWN.get(c, chr(c))), 1), fonts["plain"].reach(OWN.get(c, chr(c)))) for c in range(32, 128)]
bolds = [(mark(("bold", c), fonts["bold"].outline(c), 1), fonts["bold"].reach(c)) for c in map(chr, range(32, 127))]
# What the other languages have beside these, see make_letters.py.
more, heavy = [], []
for row in (ROOT / "tools/opening/letters.txt").read_text(encoding="utf-8").splitlines():
    if row[0] != "#":
        c, wide, *m = row.split()
        (heavy if c[0] == "*" else more).append((int(c.strip("*"), 16), len(marks), float(wide)))
        marks.append([int(v) for v in m])

lines = [
    "#pragma once",
    "// Generated by tools/opening/make_opening.py: do not edit.",
    "// The lettering is set in Lato, (c) 2010-2015 Lukasz Dziedzic, SIL Open Font License 1.1.",
    "// Cyrillic is Open Sans, (c) 2010-2011 Google Corporation, Apache License 2.0; Japanese is",
    "// Noto Sans JP, (c) 2014, 2015 Adobe Systems Incorporated, SIL Open Font License 1.1.",
    "#include <cstdint>",
    "",
    "namespace opening {",
    "struct Placed { std::uint8_t ink; std::uint16_t mark; float x, y, wide, high, slant; };",
    "// 0 move, 1 line, 2 curve with one handle, 3 curve with two.",
    "inline constexpr std::int16_t strokes[] = {",
]
starts, numbers = [0], []
for m in marks:
    numbers += m
    starts.append(len(numbers))
for i in range(0, len(numbers), 24):
    lines.append("    " + ",".join(map(str, numbers[i:i + 24])) + ",")
lines += ["};", "inline constexpr std::uint32_t starts[] = {"]
for i in range(0, len(starts), 20):
    lines.append("    " + ",".join(map(str, starts[i:i + 20])) + ",")
lines.append("};")
num = lambda v: f"{v:.5g}" + ("f" if "." in f"{v:.5g}" or "e" in f"{v:.5g}" else ".f")
for name, placed in pages.items():
    lines.append(f"inline constexpr Placed {name}[] = {{")
    lines += ["    {" + f"{ink}, {g}, " + ", ".join(map(num, rest)) + "}," for ink, g, *rest in placed]
    lines.append("};")
lines.append("// Every letter from space on, for lines only the running game knows: its outline and its width in ems.")
lines.append("struct Letter { std::uint16_t mark; float wide; };")
lines.append(f"inline constexpr float capital = {num(fonts['plain'].cap)};")
lines.append("inline constexpr Letter letters[95] = {")
lines += ["    {" + f"{m}, {num(w)}" + "}," for m, w in letters]
lines.append("};")
lines.append("// The letters by their number in the game.")
lines.append("inline constexpr Letter own[96] = {")
lines += ["    {" + f"{m}, {num(w)}" + "}," for m, w in own]
lines.append("};")
lines.append("inline constexpr Letter bold[95] = {")
lines += ["    {" + f"{m}, {num(w)}" + "}," for m, w in bolds]
lines.append("};")
lines.append("// Accented, Cyrillic and Japanese letters, by their code.")
lines.append("struct More { char16_t c; Letter letter; };")
lines.append("inline constexpr More more[] = {")
lines += [f"    {{0x{c:x}, {{{m}, {num(w)}}}}}," for c, m, w in more]
lines.append("};")
lines.append("inline constexpr More heavy[] = {")
lines += [f"    {{0x{c:x}, {{{m}, {num(w)}}}}}," for c, m, w in heavy]
lines.append("};")
lines.append("}  // namespace opening")
OUT.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
print(f"{len(marks)} marks, {len(numbers)} numbers, " + ", ".join(f"{k} {len(v)}" for k, v in pages.items()))
