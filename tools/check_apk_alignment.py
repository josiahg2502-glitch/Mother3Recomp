#!/usr/bin/env python3
"""Fails when a 64-bit library in an APK cannot load on 16 KB pages. Usage: check_apk_alignment.py <apk>"""
import struct
import sys
import zipfile

PAGE = 16384
PT_LOAD = 1


def load_alignment(elf):
    """The smallest alignment of the loadable segments of a little-endian ELF64."""
    if elf[:6] != b"\x7fELF\x02\x01":
        raise ValueError("not a little-endian 64-bit ELF file")
    table = struct.unpack_from("<Q", elf, 32)[0]
    size, count = struct.unpack_from("<HH", elf, 54)
    headers = (table + i * size for i in range(count))
    return min(struct.unpack_from("<Q", elf, at + 48)[0]
               for at in headers if struct.unpack_from("<I", elf, at)[0] == PT_LOAD)


def data_offset(apk, entry):
    """Where an entry's bytes start, after its local header."""
    apk.seek(entry.header_offset + 26)
    name, extra = struct.unpack("<HH", apk.read(4))
    return entry.header_offset + 30 + name + extra


def main(apk):
    checked, bad = 0, 0
    with zipfile.ZipFile(apk) as archive:
        for name in sorted(archive.namelist()):
            if not name.endswith(".so") or not name.startswith(("lib/arm64-v8a/", "lib/x86_64/")):
                continue
            align = load_alignment(archive.read(name))
            good = align >= PAGE
            note = ""
            entry = archive.getinfo(name)
            if entry.compress_type == zipfile.ZIP_STORED:
                # Loaded from inside the APK, so its place in the file counts too.
                start = data_offset(archive.fp, entry)
                if start % PAGE:
                    good, note = False, f" (starts at {start:#x} in the APK)"
            print(f"{'ok  ' if good else 'FAIL'} {align:#7x} {name}{note}")
            checked += 1
            bad += not good
    if not checked:
        raise SystemExit(f"{apk}: no 64-bit libraries found")
    if bad:
        raise SystemExit(f"{bad} of {checked} libraries cannot load on 16 KB pages")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    main(sys.argv[1])
