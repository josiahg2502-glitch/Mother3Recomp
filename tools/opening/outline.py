"""Outlines out of TrueType fonts, for make_opening.py and make_letters.py."""
import re
import struct
from pathlib import Path

from PIL import ImageFont


class Font:
    """The outlines of a TrueType font, and its spacing as FreeType gives it."""

    def __init__(self, name):
        self.path = Path(name)
        d = self.d = self.path.read_bytes()
        n = struct.unpack_from(">H", d, 4)[0]
        self.t = {d[12 + 16 * i:16 + 16 * i].decode(): struct.unpack_from(">I", d, 20 + 16 * i)[0] for i in range(n)}
        self.em = struct.unpack_from(">H", d, self.t["head"] + 18)[0]
        self.wide = struct.unpack_from(">h", d, self.t["head"] + 50)[0]
        self.pen = ImageFont.truetype(str(self.path), 1000)
        self.cap = -self.pen.getbbox("H", anchor="ls")[1] / 1000
        cmap = self.t["cmap"]
        for i in range(struct.unpack_from(">H", d, cmap + 2)[0]):
            at = cmap + struct.unpack_from(">I", d, cmap + 8 + 8 * i)[0]
            if struct.unpack_from(">H", d, at)[0] == 4:
                self.map = at

    def index(self, c):
        d, at, c = self.d, self.map, ord(c)
        n = struct.unpack_from(">H", d, at + 6)[0]
        for i in range(0, n, 2):
            if struct.unpack_from(">H", d, at + 14 + i)[0] >= c:
                start, = struct.unpack_from(">H", d, at + 16 + n + i)
                delta, = struct.unpack_from(">H", d, at + 16 + 2 * n + i)
                far, = struct.unpack_from(">H", d, at + 16 + 3 * n + i)
                if start > c:
                    return 0
                if not far:
                    return (c + delta) & 0xFFFF
                g, = struct.unpack_from(">H", d, at + 16 + 3 * n + i + far + 2 * (c - start))
                return (g + delta) & 0xFFFF if g else 0
        return 0

    def contours(self, g):
        d, loca = self.d, self.t["loca"]
        a, b = struct.unpack_from(">II", d, loca + 4 * g) if self.wide else (2 * v for v in struct.unpack_from(">HH", d, loca + 2 * g))
        if a == b:
            return []
        p = self.t["glyf"] + a
        n, = struct.unpack_from(">h", d, p)
        p += 10
        out = []
        if n < 0:
            while True:
                flags, part = struct.unpack_from(">HH", d, p)
                p += 4
                dx, dy = struct.unpack_from(">hh" if flags & 1 else ">bb", d, p)
                p += 4 if flags & 1 else 2
                assert not flags & 0xC8, "scaled part"
                out += [[(x + dx, y + dy, on) for x, y, on in c] for c in self.contours(part)]
                if not flags & 32:
                    return out
        ends = struct.unpack_from(f">{n}H", d, p)
        p += 2 * n
        p += 2 + struct.unpack_from(">H", d, p)[0]
        flags = []
        while len(flags) <= ends[-1]:
            f = d[p]
            p += 1
            flags.append(f)
            if f & 8:
                flags += [f] * d[p]
                p += 1
        axes = []
        for short, same in ((2, 16), (4, 32)):
            v, line = 0, []
            for f in flags:
                if f & short:
                    v += d[p] if f & same else -d[p]
                    p += 1
                elif not f & same:
                    v += struct.unpack_from(">h", d, p)[0]
                    p += 2
                line.append(v)
            axes.append(line)
        points = [(x, y, f & 1) for x, y, f in zip(*axes, flags)]
        first = 0
        for e in ends:
            out.append(points[first:e + 1])
            first = e + 1
        return out

    def outline(self, c):
        """In thousandths of the em, y down: a list of (op, points)."""
        k, out = 1000 / self.em, []
        for ring in self.contours(self.index(c)):
            ring = [(x * k, -y * k, on) for x, y, on in ring]
            full = []
            for i, p in enumerate(ring):
                q = ring[(i + 1) % len(ring)]
                full.append(p)
                if not p[2] and not q[2]:
                    full.append(((p[0] + q[0]) / 2, (p[1] + q[1]) / 2, 1))
            s = next(i for i, p in enumerate(full) if p[2])
            full = full[s:] + full[:s] + [full[s]]
            out.append(("M", full[0][:2]))
            i = 1
            while i < len(full):
                if full[i][2]:
                    out.append(("L", full[i][:2]))
                    i += 1
                else:
                    out.append(("Q", full[i][:2] + full[i + 1][:2]))
                    i += 2
        return out

    def reach(self, s):
        return self.pen.getlength(s) / 1000


def drawn(path):
    """An outline of shapes.py: outer rings one way round, the holes in them the other."""
    rings, ops = [], re.findall(r"[MLCZ]|-?[\d.]+", path)
    i = 0
    while i < len(ops):
        if ops[i] in "MLCZ":
            op = ops[i]
            i += 1
        if op == "Z":
            continue
        n = 6 if op == "C" else 2
        points = tuple(float(v) for v in ops[i:i + n])
        i += n
        if op == "M":
            rings.append([])
        rings[-1].append((op, points))
    out = []
    for k, ring in enumerate(rings):
        ends = [p[-2:] for _, p in ring]
        area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(ends, ends[1:] + ends[:1]))
        if (area > 0) != (k == 0):
            back = [("M", ends[-1])]
            for j in range(len(ring) - 1, 0, -1):
                op, p = ring[j]
                back.append((op, p[2:4] + p[:2] + ends[j - 1] if op == "C" else ends[j - 1]))
            ring = back
        out += ring
    return out


OPS = "MLQC"


def flat(outline, scale):
    return [v for op, p in outline for v in (OPS.index(op), *(round(q * scale) for q in p))]


def write(path, name, font, letters, like):
    """A TrueType font with nothing but these letters, its lines as high as those of another."""
    letters = sorted(set(letters))
    glyf, loca, hmtx, most = b"", [0], struct.pack(">Hh", 500, 0), 0
    box = [0, 0, 0, 0]
    loca.append(0)
    for c in letters:
        rings = []
        for op, p in font.outline(c):
            p = [round(v) for v in p]
            if op == "M":
                rings.append([(p[0], -p[1], 1)])
            elif op == "L":
                rings[-1].append((p[0], -p[1], 1))
            else:
                rings[-1] += [(p[0], -p[1], 0), (p[2], -p[3], 1)]
        rings = [r[:-1] if r[0] == r[-1] else r for r in rings]
        points = [q for r in rings for q in r]
        left = 0
        if points:
            xs, ys = [q[0] for q in points], [q[1] for q in points]
            left = min(xs)
            box = [min(box[0], left), min(box[1], min(ys)), max(box[2], max(xs)), max(box[3], max(ys))]
            g = struct.pack(">5h", len(rings), left, min(ys), max(xs), max(ys))
            n = -1
            for r in rings:
                n += len(r)
                g += struct.pack(">H", n)
            g += struct.pack(">H", 0) + bytes(q[2] for q in points)
            for axis in (0, 1):
                last = 0
                for q in points:
                    g += struct.pack(">h", q[axis] - last)
                    last = q[axis]
            glyf += g + b"\0" * (-len(g) % 4)
            most = max(most, len(points))
        loca.append(len(glyf))
        hmtx += struct.pack(">Hh", round(font.reach(c) * 1000), left)
    count = len(letters) + 1
    runs = []
    for i, c in enumerate(letters):
        if runs and ord(c) == runs[-1][1] + 1:
            runs[-1][1] += 1
        else:
            runs.append([ord(c), ord(c), i + 1])
    runs.append([0xFFFF, 0xFFFF, 0])
    n, log = len(runs), len(runs).bit_length() - 1
    words = [4, 16 + 8 * n, 0, 2 * n, 2 << log, log, 2 * n - (2 << log), *(r[1] for r in runs), 0, *(r[0] for r in runs),
             *((r[2] - r[0]) % 65536 if r[2] else 1 for r in runs), *[0] * n]
    d, at = like.d, like.t["hhea"]
    up, down = (round(v * 1000 / like.em) for v in struct.unpack_from(">hh", d, at + 4))
    style = name.encode("utf-16-be")
    tables = {
        b"OS/2": struct.pack(">HhHHH11h10s4I4sHHHhhhHHII", 3, 800, 400, 5, 0, *[0] * 11, bytes(10), 0, 0, 0, 0, b"M3  ", 64, ord(letters[0]),
                             ord(letters[-1]), up, down, 0, up, -down, 0, 0) + struct.pack(">hhHHH", 500, 700, 0, 32, 0),
        b"cmap": struct.pack(">HHHHI", 0, 1, 3, 1, 12) + struct.pack(f">{len(words)}H", *words),
        b"glyf": glyf,
        b"head": struct.pack(">IIIIHHQQ4hHHhhh", 0x10000, 0x10000, 0, 0x5F0F3CF5, 3, 1000, 0, 0, *box, 0, 8, 2, 1, 0),
        b"hhea": struct.pack(">I3hH11hH", 0x10000, up, down, 0, 1000, 0, 0, box[2], 1, *[0] * 7, count),
        b"hmtx": hmtx,
        b"loca": struct.pack(f">{len(loca)}I", *loca),
        b"maxp": struct.pack(">I14H", 0x10000, count, most, 64, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0),
        b"name": struct.pack(">3H", 0, 2, 30) + b"".join(struct.pack(">6H", 3, 1, 0x409, k, len(style), 0) for k in (1, 4)) + style,
        b"post": struct.pack(">IIhhIIIII", 0x30000, 0, -100, 50, 0, 0, 0, 0, 0),
    }
    log = len(tables).bit_length() - 1
    head = struct.pack(">I4H", 0x10000, len(tables), 16 << log, log, 16 * len(tables) - (16 << log))
    body, offset = b"", 12 + 16 * len(tables)
    for tag, t in sorted(tables.items()):
        t += b"\0" * (-len(t) % 4)
        head += tag + struct.pack(">III", sum(struct.unpack(f">{len(t) // 4}I", t)) % 2 ** 32, offset + len(body), len(tables[tag]))
        body += t
    Path(path).write_bytes(head + body)
