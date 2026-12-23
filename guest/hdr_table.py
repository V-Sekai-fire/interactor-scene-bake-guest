# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-FileCopyrightText: 2019-2024 Binomial LLC
# SPDX-License-Identifier: MIT AND Apache-2.0
"""Writes the tables of uastc_hdr.slang, from the formulas of the ASTC specification."""
import sys
RANGES = {1: (0, 3), 2: (2, 1), 3: (0, 5), 4: (1, 3), 5: (3, 1), 6: (1, 5), 7: (2, 3), 8: (4, 1),
          12: (3, 5), 14: (6, 1), 15: (4, 5), 17: (7, 1), 19: (6, 3), 20: (8, 1)}


def replicate(v, n, m):
    out, got = 0, 0
    while got < m:
        out = out << n | v
        got += n
    return out >> (got - m)


def endpoint(ise, bits, kind):
    if kind == 1:
        return replicate(ise, bits, 8)
    b = [ise >> i & 1 for i in range(bits)]
    A = 0x1FF if b[0] else 0
    pattern, C = {(3, 1): ("000000000", 204), (3, 2): ("b000b0bb0", 93), (3, 3): ("cb000cbcb", 44), (3, 4): ("dcb000dcb", 22),
                  (3, 5): ("edcb000ed", 11), (3, 6): ("fedcb000f", 5), (5, 1): ("000000000", 113), (5, 2): ("b0000bb00", 54),
                  (5, 3): ("cb0000cbc", 26), (5, 4): ("dcb0000dc", 13), (5, 5): ("edcb0000e", 6)}[kind, bits]
    B = int("".join("0" if x == "0" else str(b["abcdef".index(x)]) for x in pattern), 2)
    T = ((ise >> bits) * C + B) ^ A
    return (A & 0x80) | (T >> 2)


def weight(ise, bits, kind):
    if kind == 1:
        w = replicate(ise, bits, 6)
    elif bits == 0:
        w = ([0, 32, 63] if kind == 3 else [0, 16, 32, 47, 63])[ise]
    else:
        b = [ise >> i & 1 for i in range(bits)]
        A = 0x7F if b[0] else 0
        pattern, C = {(3, 1): ("0000000", 50), (3, 2): ("b000b0b", 23), (3, 3): ("cb000cb", 11), (5, 1): ("0000000", 28), (5, 2): ("b0000b0", 13)}[kind, bits]
        B = int("".join("0" if x == "0" else str(b["abc".index(x)]) for x in pattern), 2)
        T = ((ise >> bits) * C + B) ^ A
        w = (A & 0x20) | (T >> 2)
    return w + (w > 32)


def trits(T):
    t = lambda i: T >> i & 1
    if T >> 2 & 7 == 7:
        C, t4, t3 = (T >> 5 & 7) << 2 | T & 3, 2, 2
    else:
        C = T & 31
        t4, t3 = (2, t(7)) if T >> 5 & 3 == 3 else (t(7), T >> 5 & 3)
    if C & 3 == 3:
        t2, t1, t0 = 2, C >> 4 & 1, (C >> 3 & 1) << 1 | (C >> 2 & 1 & ~(C >> 3))
    elif C >> 2 & 3 == 3:
        t2, t1, t0 = 2, 2, C & 3
    else:
        t2, t1, t0 = C >> 4 & 1, C >> 2 & 3, (C >> 1 & 1) << 1 | (C & 1 & ~(C >> 1))
    return t0 + 3 * t1 + 9 * t2 + 27 * t3 + 81 * t4


def quints(Q):
    b = lambda i: Q >> i & 1
    if Q >> 1 & 3 == 3 and Q >> 5 & 3 == 0:
        return 4 * 1 + 4 * 5 + 25 * (b(0) << 2 | (b(4) & ~b(0)) << 1 | (b(3) & ~b(0)))
    if Q >> 1 & 3 == 3:
        q2, C = 4, (Q >> 3 & 3) << 3 | (~(Q >> 5) & 3) << 1 | b(0)
    else:
        q2, C = Q >> 5 & 3, Q & 31
    q1, q0 = (4, C >> 3 & 3) if C & 7 == 5 else (C >> 3 & 3, C & 7)
    return q0 + 5 * q1 + 25 * q2


def inverse(decode, n, size):
    out = {}
    for code in range(size):
        out.setdefault(decode(code), code)
    return [out[i] for i in range(n)]


def partition(seed, x, y, count=2):
    M = 0xFFFFFFFF
    x, y = x * 2, y * 2  # Blocks of fewer than 31 texels.
    r = seed + (count - 1) * 1024
    r ^= r >> 15; r = r - (r << 17) & M; r = r + (r << 7) & M; r = r + (r << 4) & M; r ^= r >> 5; r = r + (r << 16) & M; r ^= r >> 7; r ^= r >> 3; r = r ^ r << 6 & M; r ^= r >> 17
    s = [(r >> i & 15) ** 2 for i in (0, 4, 8, 12, 16, 20, 24, 28)]
    a, b = (4 if seed & 2 else 5), (6 if count == 3 else 5)
    sh1, sh2 = (a, b) if seed & 1 else (b, a)
    s = [v >> (sh2 if i & 1 else sh1) for i, v in enumerate(s)]
    p = (s[0] * x + s[1] * y + (r >> 14)) & 63
    q = (s[2] * x + s[3] * y + (r >> 10)) & 63
    return 0 if p >= q else 1


SEEDS = [28, 20, 16, 29, 91, 9, 107, 72, 149, 204, 50, 114, 496, 17, 78, 39, 252, 828, 43, 156, 116, 210, 476, 273, 684, 359, 246]


def array(name, values):
    return "static const uint %s[%d] = {%s};\n" % (name, len(values), ",".join(map(str, values)))


out = []
packed, near6 = [], []
for r in range(1, 9):
    bits, kind = RANGES[r]
    v = [weight(i, bits, kind) for i in range(kind << bits)]
    packed += v + [0] * (16 - len(v))
    b = [0, 9, 18, 27, 37, 46, 55, 64] if r < 6 else [0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64]
    near6 += [min(b, key=lambda x: (abs(x - w), -x)) for w in v] + [0] * (16 - len(v))
out.append("// The weight of each code, 16 to a range, from range 1.\n" + array("WEIGHTS", packed) +
           "// The weight that BC6H has in its place, with two parts up to range 5 and with one part from range 6.\n" + array("BC6H_WEIGHTS", near6))
near = []
for r in (12, 14, 15, 17, 19, 20):
    bits, kind = RANGES[r]
    v = [(endpoint(i, bits, kind), i) for i in range(kind << bits)]
    for x in range(256):
        value, code = min(v, key=lambda p: (abs(p[0] - x), p[0]))
        near.append(code << 8 | value)
out.append("// The nearest value and its code << 8, 256 to a range: ranges 12, 14, 15, 17, 19 and 20.\n" + array("NEAREST", near))
out.append("// Five trits and three quints as the bits that ASTC stores.\n" + array("TRITS", inverse(trits, 243, 256)) + array("QUINTS", inverse(quints, 125, 128)))
out.append("// The partitions that ASTC and BC6H share: the seed << 16, and a bit for each texel of the second part.\n" +
           array("PARTS", [s << 16 | sum(partition(s, i % 4, i // 4) << i for i in range(16)) for s in SEEDS]))
sys.stdout.write("// Written by guest/hdr_table.py from the formulas of the ASTC specification. BC6H shares the partitions listed here.\n" + "".join(out))
