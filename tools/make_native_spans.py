#!/usr/bin/env python3
"""Fingerprint every recompiled routine, so that other translations can use the ones they left alone.

Usage: make_native_spans.py <English v1.3 ROM> <generated folder>

Writes <generated folder>/native_spans.cpp: for each routine the cartridge bytes its instructions
came from, as ranges, and a CRC of them. It holds no game data. The game checks a loaded ROM against
it (src/m3_native.cpp) and interprets only the routines that differ, and those that jump straight into
one that does.
"""
import re
import sys
import tomllib
import zlib
from pathlib import Path


def sections(root: Path):
    """Code the game copies to RAM: (runtime start, end, cartridge start)."""
    out = []

    def walk(node):
        if isinstance(node, dict):
            if "runtime_start" in node and "source_start" in node:
                size = node.get("size") or node["runtime_end"] - node["runtime_start"]
                out.append((node["runtime_start"], node["runtime_start"] + size, node["source_start"]))
            for value in node.values():
                walk(value)
        elif isinstance(node, list):
            for value in node:
                walk(value)

    walk(tomllib.loads((root / "game.toml").read_text(encoding="utf-8")))
    return out


def main() -> int:
    rom = Path(sys.argv[1]).read_bytes()
    folder = Path(sys.argv[2])
    copied = sections(Path(__file__).resolve().parent.parent)
    line = re.compile(r"^\s+/\* ([0-9A-F]{8})  [0-9a-f]{8} ([TA]) ")
    name = re.compile(r"^void (gf_\w+)\(void\) *\{")
    jump = re.compile(r"TAIL_CALL\((gf_\w+)\)|(?:^|[\s;{])(gf_\w+)\(\)")
    found, skipped = [], 0  # [name, spans, names it enters without the dispatcher]

    def source(at: int):
        if at >= 0x08000000:
            return at - 0x08000000
        for start, end, cart in copied:
            if start <= at < end:
                return cart - 0x08000000 + at - start
        return None

    for path in sorted(folder.glob("recompiled_*.cpp")):
        with path.open(encoding="utf-8") as text:
            for row in text:
                if row.startswith("void gf_"):
                    if m := name.match(row):
                        found.append([m[1], [], set()])
                elif "/*" in row:
                    if m := line.match(row):
                        found[-1][1].append((int(m[1], 16), 4 if m[2] == "A" else 2))
                elif "gf_" in row and found:
                    for m in jump.finditer(row):
                        found[-1][2].add(m[1] or m[2])

    number = {row[0]: i for i, row in enumerate(found)}
    words = [len(found)]
    for _, spans, jumps in found:
        merged = []
        for a, n in sorted(set(spans)):
            if merged and a <= merged[-1][0] + merged[-1][1]:
                merged[-1][1] = max(merged[-1][1], a + n - merged[-1][0])
            else:
                merged.append([a, n])
        if not merged or any(source(a) is None for a, _ in merged):
            skipped += 1  # never native in another version
            merged = []
        crc = 0
        for a, n in merged:
            crc = zlib.crc32(rom[source(a):source(a) + n], crc)
        words += [len(merged), len(jumps), crc]
        for a, n in merged:
            words += [a, source(a), n]
        words += sorted(number[j] for j in jumps)
    rows = ",\n".join(",".join(f"0x{w:x}u" for w in words[i:i + 16]) for i in range(0, len(words), 16))
    (folder / "native_spans.cpp").write_text(
        "// Written by tools/make_native_spans.py. The number of routines, then per routine: ranges, jumps, CRC, (address, cartridge offset, bytes)..., numbers of the routines jumped to.\n"
        "#include <cstdint>\n"
        f"extern const std::uint32_t kNativeSpans[] = {{\n{rows}}};\n"
        f"extern const unsigned kNativeSpanWords = {len(words)};\n", encoding="utf-8")
    print(f"{len(found)} routines fingerprinted, {skipped} of them never native, {len(words) * 4 >> 10} KB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
