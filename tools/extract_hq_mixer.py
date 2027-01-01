#!/usr/bin/env python3
"""Recover the legacy mixer code from the local fan translation UPS patch."""
from hashlib import sha256
from pathlib import Path

MOD = Path(__file__).resolve().parents[1] / "mods/High-Quality Sound Mixing"
OUTPUT = MOD / "source/m4a_hq_mixer_no_fix.bin"
DIGEST = "111faaa3161bf8be086c77142df90ce77cc320b1aa68d689615293c3004ea80c"


def extract(patch):
    # fan_mixer_hacks.asm places the routine in zero-filled space at
    # 0x09B0C140. The first UPS edits are unrelated driver instructions.
    start = 0x1B0C140
    payload = bytearray(0x87C)
    if not patch.startswith(b"UPS1"):
        raise ValueError("Expected a UPS1 patch")
    stream = iter(patch[4:-12])

    def number():
        value = 0
        for shift in range(0, 35, 7):
            byte = next(stream)
            value += (byte & 127) << shift
            if byte & 128:
                return value
            value += 128 << shift
        raise ValueError("Bad UPS offset")

    if (number(), number()) != (0x2000000, 0x2000000):
        raise ValueError("Unexpected image size")
    offset = 0
    while offset < start + len(payload):
        offset += number()
        if offset >= start + len(payload):
            break
        while byte := next(stream):
            if start <= offset < start + len(payload):
                payload[offset - start] = byte
            offset += 1
        offset += 1
    if sha256(payload).hexdigest() != DIGEST:
        raise ValueError("The mixer code does not match the bundled version")
    return payload


if __name__ == "__main__":
    if OUTPUT.exists():
        if sha256(OUTPUT.read_bytes()).hexdigest() != DIGEST:
            raise SystemExit("Existing mixer differs. Leaving it untouched.")
    else:
        try:
            code = extract((MOD / "mother3_hq_sound_mixing.ups").read_bytes())
        except (ValueError, StopIteration, OSError) as exc:
            raise SystemExit(f"Cannot recover the mixer from the bundled patch ({exc!r})")
        OUTPUT.parent.mkdir(parents=True, exist_ok=True)
        with OUTPUT.open("xb") as out:
            out.write(code)
