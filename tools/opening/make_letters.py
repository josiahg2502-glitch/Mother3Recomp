"""Collect the letters that the translations and the Japanese original need beside ASCII.

Reads the cartridges for the shapes of their letters and two fonts for the outlines:
  Open Sans Regular, Semibold (c) 2010-2011 Google Corporation, Apache License 2.0: Cyrillic
  Noto Sans JP Medium (c) 2014, 2015 Adobe Systems Incorporated, with Reserved Font
  Name 'Source', SIL Open Font License 1.1: kana and kanji
Accented Latin letters come from Lato, like the rest. Writes
  tools/opening/letters.txt      outlines, for make_opening.py
  src/hd2d/glyph_data.hpp        which letter a shape of pixels is
Usage: python tools/opening/make_letters.py OpenSans.ttf OpenSansSemibold.ttf NotoSansJP.ttf en.gba es.gba pt.gba de.gba it.gba ru.gba ja.gba
The Japanese cartridge has to be the last.
"""
import json
import struct
import sys
from pathlib import Path

from outline import Font, flat, write

ROOT = Path(__file__).resolve().parents[2]
FONTS = ROOT / "recomp-ui/assets/common/fonts"
MAIN, SMALL, TEXTS = 0xCE39F8, 0xD0B012, 0xD1EE78
SEED, PRIME = 14695981039346656037, 1099511628211

LATIN = dict(enumerate("¡¿ÀÁÂÃÄÅÆÇÈÉÊËÌÍÎÏÑŒÒÓÔÕÖØÙÚÛÜÝŸàáâãäåæçèéêëìíîïñœòóôõöøùúûüýÿ", 0x60))
SPANISH = {0x01: "!", **dict(enumerate("0123456789", 0x10)), 0x1C: "«", 0x1E: "»", 0x20: "•", 0x60: "¡",
           0x62: "Á", 0x63: "É", 0x64: "Í", 0x65: "Ó", 0x66: "Ú", 0x67: "Ñ", 0x68: "Ü", 0x6B: ".",
           **dict(enumerate("abcdefghijklmnopqrstuvwxyzáéíóúñüáéíóúñüTYFP", 0x6C)), 0x99: "(", 0x9A: "¿", 0x9B: "°", 0x9D: "V", 0x9F: "•"}
GERMAN = {0x1C: "„", 0x1E: "“", 0x5D: "ö", 0x67: "ß", 0x9B: "ü"}
FRENCH = {0x1C: "«", 0x1E: "»", 0x64: "Â", 0x65: "—", 0x67: "-", 0x70: "Î", 0x71: "Ï", 0x72: "Ñ", 0x73: "Œ", 0x74: "à", 0x76: "Ô", 0x7A: "Ù", 0x7C: "Û",
          **dict(zip(range(0x69, 0x6E), "ÇÈÉÊË")), 0x62: "À", 0x85: "°", 0x9A: "û", 0x9C: "ü",
          # Narrow ones, for long words; those of two or three letters are taken apart in sheet.hpp.
          0x60: "e", 0x7F: "W", 0x97: "m", 0x99: "r", 0x63: "\ue000", 0x8D: "\ue000", 0x68: "\ue001", 0x6E: "\ue002", 0x6F: "\ue003", 0x93: "\ue004",
          **{c: LATIN[c] for c in (0x80, 0x82, 0x84, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x8B, 0x8E, 0x8F, 0x90, 0x91, 0x94, 0x96, 0x98)}}
RUSSIAN = {0xAC: "—", 0x1D: "Я", 0x5B: "Э", 0x5D: "Ю", 0x5F: "э", 0x60: "ю", 0x61: "я",
           **dict(enumerate("АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬабвгдеёжзийклмнопрстуфхцчшщъыь", 0x62))}
RUSSIAN = {c: RUSSIAN[c] for c in RUSSIAN}


def key(columns):
    ink = [i for i, c in enumerate(columns) if c]
    if not ink:
        return None
    h = SEED
    for c in columns[ink[0]:ink[-1] + 1]:
        h = (h ^ c) * PRIME % 2 ** 64
    return h


def main_glyph(rom, slot, rows):
    g = rom[MAIN + 32 * slot:MAIN + 32 * slot + 32]
    bit = lambda x, y: g[2 * y + (x >> 3) if rows else (y >> 3) * 16 + (x >> 3) * 8 + (y & 7)] >> (7 - (x & 7)) & 1
    return key([sum(bit(x, y) << y for y in range(16)) for x in range(16)])


def small_glyph(rom, slot):
    g = rom[SMALL + 10 * slot:SMALL + 10 * slot + 8]
    return key([sum((g[y] >> (7 - x) & 1) << y for y in range(8)) for x in range(8)])


def plain(slot):
    """The letters that every Western version has where ASCII has them; l and the last are like I."""
    c = slot + 32
    return chr(c) if 33 <= c < 128 and c not in (0x5F, ord("l")) else None


def collect(names):
    roms = [Path(n).read_bytes() for n in names]
    english = roms[0]
    main, small, wanted = {}, {}, set()
    for slot in range(0xF0):
        if plain(slot):
            main.setdefault(main_glyph(english, slot, False), plain(slot))
            small.setdefault(small_glyph(english, slot), plain(slot))
    russian = {}
    every = list(zip(roms, (LATIN, SPANISH, LATIN, GERMAN, LATIN, FRENCH, RUSSIAN)))
    # Some keep the rows of a letter one after the other.
    order = [sum(main_glyph(rom, s, True) in main for s in range(1, 95)) > sum(main_glyph(rom, s, False) in main for s in range(1, 95)) for rom in roms]
    # A few of the plain letters are drawn in another way in some.
    for (rom, signs), rows in zip(every, order):
        for slot in range(0xF0):
            if plain(slot) and slot not in signs:
                main.setdefault(main_glyph(rom, slot, rows), plain(slot))
                small.setdefault(small_glyph(rom, slot), plain(slot))
    for (rom, signs), rows in zip(every, order):
        for slot, letter in signs.items():
            for table, k in ((main, main_glyph(rom, slot, rows)), (small, small_glyph(rom, slot))):
                if k is None:
                    continue
                if signs is RUSSIAN and table.get(k, letter) != letter:
                    russian.setdefault(table[k], letter)
                table.setdefault(k, letter)
    main.pop(None, None)
    small.pop(None, None)
    wanted |= {c for c in [*main.values(), *small.values(), *russian.values()] if ord(c) > 127 and not 0xE000 <= ord(c) < 0xE010}
    return main, small, russian, wanted, roms[-1]


def japanese(rom):
    """The cartridge names every letter by its Shift-JIS code; the ones its lines use, and where they stand in that list."""
    letters, narrow, last, n = {}, set(), 0, 0
    while (code := rom[MAIN + 22 * n] << 8 | rom[MAIN + 22 * n + 1]) > last:
        last = code
        if any(rom[MAIN + 22 * n + 2:MAIN + 22 * n + 22]):
            letters[n] = code, bytes([code >> 8, code & 255]).decode("cp932")
        elif code == 0x81ED:
            narrow.add(n)  # where a word may begin on the next line
        n += 1
    kana = lambda c: 0x3040 <= ord(c) < 0x3100
    used, run = set(), ""
    for a, e in ((0xD10000, 0xD32000), (0x1360000, 0x1440000), (0x1C8F5A2, 0x1C92000)):
        for v, in struct.iter_unpack("<H", rom[a:e]):
            if v in letters:
                run += letters[v][1]
                continue
            if v in narrow:
                continue
            if len(run) > 3 and 2 * sum(map(kana, run)) >= len(run) and len(set(run)) > 2:
                used |= set(run)
            run = ""
    # Who speaks stands on a tab, whatever the name is written with.
    u16, u32 = lambda a: struct.unpack_from("<H", rom, a)[0], lambda a: struct.unpack_from("<I", rom, a)[0]
    for i in (5, 7):
        at = TEXTS + u32(TEXTS + 4 + 4 * i)
        used |= {letters[v][1] for v in struct.unpack_from(f"<{u16(at) * u16(at + 2)}H", rom, at + 4) if v in letters}
    out = {}
    for code, c in letters.values():
        o = ord(c)
        if c == "\uff5c":
            continue  # the same stroke as an I
        if code < 0x8397 and o not in range(0x2460, 0x2474) or c in "①②③αβγΩ" or (o >= 0x4E00 and c in used):
            out.setdefault(c, code)
    return {code: c for c, code in out.items()}


if __name__ == "__main__":
    cyrillic, heavy, kanji, *names = sys.argv[1:]
    main, small, russian, wanted, last = collect(names)
    kana = japanese(last)
    fonts = [Font(FONTS / "LatoLatin-Regular.ttf"), Font(cyrillic), Font(kanji)]
    lines = ["# Generated by make_letters.py: do not edit. Letter, width, outline in thousandths of the em.",
             "# Latin: Lato, (c) 2010-2015 Lukasz Dziedzic, SIL OFL 1.1. Cyrillic: Open Sans, (c) 2010-2011 Google Corporation,",
             "# Apache License 2.0. Japanese: Noto Sans JP, (c) 2014, 2015 Adobe Systems Incorporated, SIL OFL 1.1."]
    # The Japanese warning and the titles of the chapters are pictures, whose words the cartridge does not name.
    japan = set(kana.values()) | set("警告健康安全取扱説明書使用大切内容第泥棒塔原")
    # And what the menus of this port say in each language.
    said = json.loads((ROOT / "tools/ui_text.json").read_text(encoding="utf-8"))
    menu = {l: set() for l in ("ja", "es", "pt_BR", "de", "it", "ru", "fr")}
    for e in said["entries"] + said["composed_patterns"]:
        for l in menu:
            menu[l] |= {c for c in json.dumps(e[l], ensure_ascii=False) if ord(c) > 127}
    kanji_too = {c for c in menu.pop("ja") | set("日本語") if not fonts[0].index(c)}
    wanted |= {c for c in set().union(*menu.values()) if fonts[0].index(c) or 0x400 <= ord(c) < 0x500}
    japan |= kanji_too
    for c in sorted(wanted | japan):
        font = fonts[2 if c in japan and c not in wanted else 1 if 0x400 <= ord(c) < 0x500 else 0]
        if not font.index(c):
            sys.exit(f"no outline for {c!r} {ord(c):#x}")
        lines.append(f"{ord(c):x} {font.reach(c):.4g} " + " ".join(map(str, flat(font.outline(c), 1))))
    # Capitals for the small bold words of the menus.
    bold = Font(FONTS / "LatoLatin-Bold.ttf"), Font(heavy)
    for c in "¡ÀÁÂÃÄÇÈÉÊËÌÍÎÏÑÒÓÔÕÖÙÚÛÜŒЁАБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ":
        font = bold[ord(c) >= 0x400]
        lines.append(f"*{ord(c):x} {font.reach(c):.4g} " + " ".join(map(str, flat(font.outline(c), 1))))
    (ROOT / "tools/opening/letters.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    # The same letters as fonts, for the pages that the menus' library writes.
    lato = Font(FONTS / "LatoLatin-Regular.ttf")
    (ROOT / "assets/fonts").mkdir(exist_ok=True)
    for name, font, letters in (("M3Cyrillic", fonts[1], [c for c in wanted if 0x400 <= ord(c) < 0x500]), ("M3Japanese", fonts[2], sorted(set(kana.values()) | kanji_too))):
        write(ROOT / f"assets/fonts/{name}.ttf", name, font, letters, lato)
    out = ["#pragma once", "// Generated by tools/opening/make_letters.py: do not edit.",
           "// Which letter a shape of pixels is, see sheet.hpp. Below 128 they are numbered as in the English game.",
           "#include <cstdint>", "", "namespace glyph {", "struct Known { std::uint64_t key; char16_t c; };"]
    for name, table in (("large", main), ("small", small)):
        out.append(f"inline constexpr Known {name}[] = {{")
        row = [f"{{0x{k:016x}ull,0x{ord(c):x}}}" for k, c in table.items()]
        out += ["    " + ",".join(row[i:i + 5]) + "," for i in range(0, len(row), 5)] + ["};"]
    out += ["// Russian letters that look like these.", "struct Like { char16_t latin, cyrillic; };", "inline constexpr Like likes[] = {"]
    row = [f"{{0x{ord(a):x},0x{ord(b):x}}}" for a, b in sorted(russian.items())]
    out += ["    " + ",".join(row[i:i + 10]) + "," for i in range(0, len(row), 10)] + ["};"]
    out += ["// The Japanese letters by their Shift-JIS code.", "struct Code { std::uint16_t code; char16_t c; };", "inline constexpr Code codes[] = {"]
    row = [f"{{0x{a:x},0x{ord(b):x}}}" for a, b in sorted(kana.items())]
    out += ["    " + ",".join(row[i:i + 10]) + "," for i in range(0, len(row), 10)] + ["};", "}  // namespace glyph"]
    (ROOT / "src/hd2d/glyph_data.hpp").write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    print(len(main), len(small), len(wanted), len(kana), "alike:", "".join(a + b + " " for a, b in sorted(russian.items())))
