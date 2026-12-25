#!/usr/bin/env python3
"""Draws the default picture of the menu and the bezel, and writes them as C arrays.

    python3 tools/make_assets.py

Output: DefaultSS444.c, DefaultSS555.c, EmuOverlay444.c, EmuOverlay555.c (RGB444 for
DVI, RGB555 for HSTX) and a preview of both in assets/*.ppm (hosttest/ppm2png.py converts them). Python standard library only.
"""
import math
import multiprocessing
import os

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SS = 4  # samples per pixel in each direction


def rbox(x, y, x0, y0, x1, y1, r):
    dx = max(x0 + r - x, 0, x - (x1 - r))
    dy = max(y0 + r - y, 0, y - (y1 - r))
    return x0 <= x <= x1 and y0 <= y <= y1 and dx * dx + dy * dy <= r * r


def disc(x, y, cx, cy, r):
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def screen_colour(u, v):
    """The landscape on the little screen, u and v from 0 to 1"""
    if disc(u, v, 0.72, 0.30, 0.13):
        return (255, 226, 120)
    if v > 0.80 + 0.03 * ((int(u * 16) & 1)):
        return (60, 150, 70)
    if v > 0.45 + abs(u - 0.33) * 0.9:
        return (92, 84, 150)
    if v > 0.58 + abs(u - 0.80) * 0.8:
        return (70, 64, 124)
    return mix((40, 90, 190), (240, 160, 130), v)


def handheld(x, y):
    """A handheld console with a stick, two buttons and a wide screen (107 x 160)"""
    back = mix((28, 32, 60), (70, 40, 96), y / 160)
    # turned upright: width 91, height 60 in the middle of the picture
    if rbox(x, y, 8, 52, 99, 112, 9):
        body = mix((236, 238, 244), (176, 182, 198), (y - 52) / 60)
        if rbox(x, y, 31, 59, 76, 104, 3):
            if rbox(x, y, 34, 62, 73, 99, 1):
                return screen_colour((x - 34) / 39, (y - 62) / 37)
            return (24, 26, 34)
        if disc(x, y, 19.5, 80, 8):
            return (58, 62, 78) if disc(x, y, 19.5, 80, 5) else (112, 118, 136)
        if disc(x, y, 84, 85, 4.6) or disc(x, y, 92, 76, 4.6):
            return (206, 54, 70)
        if rbox(x, y, 82, 58, 94, 61, 1.5):
            return (112, 118, 136)
        return body
    if rbox(x, y, 10, 56, 101, 116, 9):
        return mix(back, (0, 0, 0), 0.45)
    return back


# ---- the bezel: the front of the console, lit from the upper left ----------------------------

LIGHT = (-0.42, -0.62, 0.66)

# Letters as strokes on a field of 4 x 6
GLYPH = {
    "A": ((0, 6, 2, 0), (2, 0, 4, 6), (0.8, 4, 3.2, 4)),
    "B": ((0, 0, 0, 6), (0, 0, 3, 0), (3, 0, 3.6, 1.5), (3.6, 1.5, 3, 2.9), (0, 2.9, 3, 2.9),
          (3, 2.9, 4, 4.4), (4, 4.4, 3, 6), (0, 6, 3, 6)),
    "C": ((4, 0, 1, 0), (1, 0, 0, 1), (0, 1, 0, 5), (0, 5, 1, 6), (1, 6, 4, 6)),
    "E": ((0, 0, 0, 6), (0, 0, 4, 0), (0, 3, 3.4, 3), (0, 6, 4, 6)),
    "G": ((4, 0, 1, 0), (1, 0, 0, 1), (0, 1, 0, 5), (0, 5, 1, 6), (1, 6, 4, 6), (4, 6, 4, 3), (4, 3, 2.4, 3)),
    "I": ((2, 0, 2, 6),),
    "K": ((0, 0, 0, 6), (4, 0, 0, 3.4), (1.2, 2.5, 4, 6)),
    "L": ((0, 0, 0, 6), (0, 6, 4, 6)),
    "N": ((0, 6, 0, 0), (0, 0, 4, 6), (4, 6, 4, 0)),
    "O": ((1, 0, 3, 0), (3, 0, 4, 1), (4, 1, 4, 5), (4, 5, 3, 6), (3, 6, 1, 6), (1, 6, 0, 5), (0, 5, 0, 1), (0, 1, 1, 0)),
    "P": ((0, 6, 0, 0), (0, 0, 3, 0), (3, 0, 4, 1), (4, 1, 4, 2.4), (4, 2.4, 3, 3.4), (3, 3.4, 0, 3.4)),
    "R": ((0, 6, 0, 0), (0, 0, 3, 0), (3, 0, 4, 1), (4, 1, 4, 2.2), (4, 2.2, 3, 3.2), (3, 3.2, 0, 3.2), (2, 3.2, 4, 6)),
    "T": ((0, 0, 4, 0), (2, 0, 2, 6)),
    "W": ((0, 0, 1, 6), (1, 6, 2, 2), (2, 2, 3, 6), (3, 6, 4, 0)),
}


def text(x, y, string, x0, y0, size, pitch, pen):
    """The number of the letter that x, y is on, or -1. size: height of the letters"""
    k = size / 6
    if not (y0 - pen <= y <= y0 + size + pen):
        return -1
    n = int((x - x0 + pen) // pitch)
    if not 0 <= n < len(string):
        return -1
    u, v = (x - x0 - n * pitch) / k, (y - y0) / k
    for ax, ay, bx, by in GLYPH.get(string[n], ()):
        dx, dy = bx - ax, by - ay
        t = min(1, max(0, ((u - ax) * dx + (v - ay) * dy) / (dx * dx + dy * dy)))
        if (u - ax - t * dx) ** 2 + (v - ay - t * dy) ** 2 <= (pen / k) ** 2:
            return n
    return -1


def box_dist(x, y, x0, y0, x1, y1, r):
    """Distance to a rounded box, negative inside, and the direction away from it"""
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    qx, qy = abs(x - cx) - (x1 - x0) / 2 + r, abs(y - cy) - (y1 - y0) / 2 + r
    sx, sy = (1 if x > cx else -1), (1 if y > cy else -1)
    if qx > 0 and qy > 0:
        h = math.hypot(qx, qy)
        return h - r, sx * qx / h, sy * qy / h
    return (qx - r, sx, 0) if qx > qy else (qy - r, 0, sy)


def light(col, nx, ny, shine=0.0, power=20):
    """A colour on a surface that leans over to nx, ny"""
    nz = math.sqrt(max(0.05, 1 - nx * nx - ny * ny))
    d = nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2]
    f = 0.42 + 0.88 * max(0, d)
    hx, hy, hz = LIGHT[0], LIGHT[1], LIGHT[2] + 1
    s = shine * 255 * max(0, (nx * hx + ny * hy + nz * hz) / math.sqrt(hx * hx + hy * hy + hz * hz)) ** power
    return tuple(c * f + s for c in col)


def grain(x, y):
    """The flakes in the metallic paint, -1 to 1"""
    n = (int(x) * 374761393 + int(y) * 668265263) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 1023) / 511.5 - 1


def round_button(x, y, cx, cy, r, col, hollow):
    """A round button in its hole: its colour here, or None"""
    dx, dy = x - cx, y - cy
    d = math.hypot(dx, dy)
    if d > r + 3.2:
        return None
    if d > r + 1.6:                         # the rounded edge of the hole
        k = (r + 3.2 - d) / 1.6
        return light((150, 155, 168), -dx / d * 0.75 * k, -dy / d * 0.75 * k, 0.25)
    if d > r:
        return (10, 11, 14)
    if hollow and d < r * 0.72:             # the dish for the thumb
        k = d / (r * 0.72)
        return light(col, -dx / r * 0.95 * k, -dy / r * 0.95 * k, 0.16, 9)
    k = d / r
    return light(col, dx / r * 0.92 * k * k, dy / r * 0.92 * k * k, 0.55, 26)


CASE = (2, 3, 318, 237, 40)
COVER = (64, 26, 256, 219, 13)
COLOUR = ((236, 60, 60), (246, 170, 40), (110, 200, 70), (60, 150, 235), (170, 90, 210))


def cover(x, y, box, col, row):
    """The screen cover with the picture in it and the name below: its colour here, or None"""
    if 80 <= x <= 240 and 44 <= y <= 196:
        return (0, 0, 0)
    d, nx, ny = box_dist(x, y, *box)
    if d < 0:
        p = box_dist(x, y, 80, 44, 240, 196, 0)[0]
        if p < 1.2:
            return (3, 3, 5)
        if p < 2:
            return (58, 61, 72)
        if text(x, y, "NEO GEO POCKET", col, row, 6, 7, 0.6) >= 0:
            return (226, 229, 236)
        n = text(x, y, "COLOR", col + 105, row, 6, 7, 0.6)
        if n >= 0:
            return COLOUR[n]
        c = mix((36, 38, 47), (15, 16, 21), (y - box[1]) / (box[3] - box[1]))
        s = x + 0.55 * y                    # light that falls across the glass
        if 96 < s < 150 or 158 < s < 170:
            c = mix(c, (150, 158, 180), 0.17)
        if d > -1.6:                        # the polished edge
            c = light((70, 74, 88), nx * 0.7, ny * 0.7, 0.5, 14)
        return c
    if d < 2.6:                             # the rim around it
        k = 0.8 * (1 - d / 2.6 * 0.5)
        return light((146, 151, 165), -nx * k, -ny * k, 0.2)
    return None


def bezel(x, y):
    """Around the 160 x 152 picture at 80, 44 of a 320 x 240 frame"""
    c = cover(x, y, COVER, 90.5, 203.5)
    if c:
        return c

    # the case
    e, ex, ey = box_dist(x, y, *CASE)
    if e > 0:                               # what is behind it, with its shadow
        return mix((6, 7, 10), (30, 33, 44), min(1, e / 14))

    c = round_button(x, y, 34, 106, 17, (62, 65, 76), True)         # the stick
    if c:
        return c
    dx, dy = x - 34, y - 106
    r = math.hypot(dx, dy)
    if r < 24:                              # the ring around it
        k = (r - 20.2) / 3.8
        return light((118, 123, 138), dx / r * (k * 1.2 - 0.6), dy / r * (k * 1.2 - 0.6), 0.3)
    for i in range(4):                      # and its four marks
        ux, uy = ((0, -1), (1, 0), (0, 1), (-1, 0))[i]
        a, b = dx * ux + dy * uy - 26, abs(dx * -uy + dy * ux)
        if 0 <= a <= 3 and b <= (3 - a) * 0.8:
            return (62, 65, 78)

    for name, cx, cy in (("A", 273, 126), ("B", 299, 104)):
        c = round_button(x, y, cx, cy, 10, (66, 69, 82), False)
        if c:
            return c
        if text(x, y, name, cx - 1.5, cy + 15.5, 6, 9, 0.6) >= 0:
            return (52, 55, 68)

    d, nx, ny = box_dist(x, y, 273, 58, 297, 66, 4)                 # Option
    if d < 0:
        k = max(0, 1 + d / 3.4)
        return light((70, 73, 86), nx * 0.8 * k, ny * 0.8 * k, 0.45, 18)
    if d < 1:
        return (12, 13, 16)
    if d < 2.2:
        return light((146, 151, 165), -nx * 0.6, -ny * 0.6, 0.2)
    if text(x, y, "OPTION", 267.5, 70.5, 6, 6, 0.5) >= 0:
        return (52, 55, 68)

    r = math.hypot(x - 34, y - 55)                                  # the power light
    if r < 2.4:
        return light((255, 70, 50), (x - 34) / 3.4, (y - 55) / 3.4, 0.7, 12)
    if r < 3.6:
        return (30, 26, 30)
    if text(x, y, "POWER", 19.5, 62.5, 6, 6, 0.5) >= 0:
        return (52, 55, 68)

    u, v = (x - 272.5) / 6, (y - 172.5) / 6                         # the holes of the speaker
    a, b = round(u), round(v)
    if 0 <= a <= 5 and 0 <= b <= 4 and (a, b) not in ((0, 0), (5, 4)):
        q = math.hypot(u - a, v - b) * 6
        if q < 1.5:
            return (16, 17, 22)
        if q < 2.1:
            return light((140, 145, 158), (a - u) * 2, (b - v) * 2, 0.1)

    c = mix((206, 211, 222), (150, 155, 170), y / 240)
    c = mix(c, (255, 255, 255), 0.16 * math.exp(-((y - 30 + 0.12 * x) / 26) ** 2))
    g = grain(x, y) * 3.2
    c = (c[0] + g, c[1] + g, c[2] + g)
    k = max(0, 1 + e / 13)                  # the case is round at its edges
    if k:
        c = light(c, ex * 0.93 * k * k, ey * 0.93 * k * k, 0.35 * k, 16)
    else:
        c = light(c, 0, 0)
    q = box_dist(x, y, COVER[0] + 1.5, COVER[1] + 2, COVER[2] + 1.5, COVER[3] + 2, 14)[0]
    return mix(c, (70, 74, 88), 0.35 * max(0, 1 - max(0, q - 2.6) / 5))


def draw_row(job):
    fn, w, y = job
    out = []
    for x in range(w):
        s = [0.0, 0.0, 0.0]
        for j in range(SS):
            for i in range(SS):
                c = fn(x + (i + 0.5) / SS, y + (j + 0.5) / SS)
                for k in range(3):
                    s[k] += min(255, max(0, c[k]))
        out.append(tuple(v / (SS * SS) for v in s))
    return out


def draw(fn, w, h):
    with multiprocessing.Pool() as pool:
        return [c for row in pool.map(draw_row, [(fn, w, y) for y in range(h)], 4) for c in row]


BAYER = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5)


def quantise(v, m, x, y, dither):
    """0 .. 255 to 0 .. m; with dither a smooth change of colour shows no bands"""
    if dither:
        return min(m, int(v * m / 255 + (BAYER[(y & 3) * 4 + (x & 3)] + 0.5) / 16))
    return (int(v + 0.5) * m + 127) // 255


def write_c(name, array, pix, w, h, bits, with_len, dither):
    m = (1 << bits) - 1
    data = bytearray((w & 255, w >> 8, h & 255, h >> 8))
    for n, c in enumerate(pix):
        r, g, b = (quantise(v, m, n % w, n // w, dither) for v in c)
        v = r << (2 * bits) | g << bits | b
        data += bytes((v & 255, v >> 8))
    with open(os.path.join(ROOT, name), "w") as f:
        f.write("// Made by tools/make_assets.py\n")
        f.write("const unsigned char %s[] = {\n" % array)
        for i in range(0, len(data), 12):
            f.write("  " + ", ".join("0x%02x" % b for b in data[i:i + 12]) + ",\n")
        f.write("};\n")
        if with_len:
            f.write("const unsigned int %s_len = %d;\n" % (array, len(data)))


def main():
    for fn, w, h, file, arr, ln, di in (
            (handheld, 107, 160, "DefaultSS", "DefaultSS160_", True, False),
            (bezel, 320, 240, "EmuOverlay", "EmuOverlay_", False, True)):
        pix = draw(fn, w, h)
        write_c(file + "444.c", arr + "444", pix, w, h, 4, ln, di)
        write_c(file + "555.c", arr + "555", pix, w, h, 5, ln, di)
        with open(os.path.join(ROOT, "assets", file + ".ppm"), "wb") as f:
            f.write(b"P6\n%d %d\n255\n" % (w, h) + bytes(int(v + 0.5) for c in pix for v in c))


if __name__ == "__main__":
    main()
