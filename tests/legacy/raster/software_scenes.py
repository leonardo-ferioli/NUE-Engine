#!/usr/bin/env python3
"""Draws the pictures of software_scenes.hpp a second time and prints their hashes, which test_software_scenes.cpp expects.

    python software_scenes.py [folder]        # with a folder: also a .ppm of each

So the expected hashes are calculated and not copied from what the device happened to give. This follows the table "What a device does" in src/legacy/raster/README.md another way than the device does
(whoever wrote it knew the device: it is a second calculation, not a blind one). Places, corners and shares are exact fractions; which pixels a triangle has is found row by row, between its left and its
right side, and not with the sign of three edges. Only a lane of a program is a float, as in the device, because there the last bit can be seen: every operation of a program is rounded to 32 bits.

Run by hand; no job of the CI does it.

The pictures use no more than a part of the rules: corners before the eye, axis-parallel lines from centre to centre. Whoever changes a scene changes it here too.
"""
import math
import pathlib
import struct
import sys
from fractions import Fraction

SIZE = 64
TOP = 0xFFFFFF


def f32(value):
    return struct.unpack("<f", struct.pack("<f", float(value)))[0]


def half_up(value):
    return math.floor(value + Fraction(1, 2))


def steps(value, top):
    """0..1 in whole steps, a half upwards."""
    return half_up(Fraction(min(max(value, 0.0), 1.0)) * top)


def lerp(a, b, share):
    return f32(a + f32(f32(b - a) * share))


class Vertex:
    """`x` and `y` in pixels from the top left, as the helper of the scenes takes them; kept as the floats of clip space that it makes."""

    def __init__(self, x, y, z=0.0, w=1.0, color=(255, 255, 255, 255), s=0.0, t=0.0, fog=0.0):
        x, y, z, w = f32(x), f32(y), f32(z), f32(w)
        clip_x, clip_y, clip_z = f32(f32(x * 2 / SIZE - 1) * w), f32(f32(1 - y * 2 / SIZE) * w), f32(z * w)
        self.w = Fraction(w)
        self.px = Fraction(half_up((Fraction(clip_x) / self.w + 1) / 2 * SIZE * 256), 256)
        self.py = Fraction(half_up((1 - Fraction(clip_y) / self.w) / 2 * SIZE * 256), 256)
        self.z = Fraction(clip_z) / self.w
        color = tuple(color) + (255,) * (4 - len(color))
        self.values = {"color": [Fraction(c, 255) for c in color], "s": [Fraction(f32(s))], "t": [Fraction(f32(t))], "fog": [Fraction(f32(fog))]}


class Triangle:
    def __init__(self, corners):
        self.corners = corners
        (ax, ay), (bx, by), (cx, cy) = [(c.px, c.py) for c in corners]
        self.area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)

    def pixels(self):
        """A centre is inside from the left side, that side included, to the right one, without it; and from the top, included, to the bottom."""
        if self.area == 0:
            return
        sides = [(self.corners[n], self.corners[(n + 1) % 3]) for n in range(3)]
        for y in range(SIZE):
            centre = y + Fraction(1, 2)
            crossings = []
            for a, b in sides:
                if a.py > b.py:
                    a, b = b, a
                if a.py <= centre < b.py:
                    crossings.append(a.px + (b.px - a.px) * (centre - a.py) / (b.py - a.py))
            if len(crossings) != 2:
                continue
            left, right = sorted(crossings)
            for x in range(max(0, math.ceil(left - Fraction(1, 2))), SIZE):
                if x + Fraction(1, 2) >= right:
                    break
                yield x, y

    def shares(self, x, y):
        x, y = x + Fraction(1, 2), y + Fraction(1, 2)
        a, b, c = self.corners
        of_b = ((x - a.px) * (c.py - a.py) - (y - a.py) * (c.px - a.px)) / self.area
        of_c = ((b.px - a.px) * (y - a.py) - (b.py - a.py) * (x - a.px)) / self.area
        return 1 - of_b - of_c, of_b, of_c

    def depth(self, x, y):
        return f32(sum(share * c.z for share, c in zip(self.shares(x, y), self.corners)))

    def value(self, name, x, y):
        weights = [share / c.w for share, c in zip(self.shares(x, y), self.corners)]
        whole = sum(weights)
        lanes = range(len(self.corners[0].values[name]))
        return [f32(sum(weight * c.values[name][lane] for weight, c in zip(weights, self.corners)) / whole) for lane in lanes]


class Target:
    def __init__(self, clear):
        self.color = [[steps(f32(c), 255) for c in clear] for _ in range(SIZE * SIZE)]
        self.depth = [TOP] * (SIZE * SIZE)
        self.stencil = [0] * (SIZE * SIZE)

    def load(self, x, y):
        return [f32(c / 255) for c in self.color[y * SIZE + x]]

    def store(self, x, y, color, channels=(0, 1, 2, 3)):
        for c in channels:
            self.color[y * SIZE + x][c] = steps(color[c], 255)

    def nearer(self, x, y, z, write):
        """Compare::less_equal."""
        z = steps(z, TOP)
        if z > self.depth[y * SIZE + x]:
            return False
        if write:
            self.depth[y * SIZE + x] = z
        return True

    def bytes(self):
        return bytes(c for pixel in self.color for c in pixel)


def triangles(vertices):
    return [Triangle(vertices[n:n + 3]) for n in range(0, len(vertices), 3)]


def rectangle(a, b, c, e):
    return triangles([a, b, c, b, e, c])


def shapes():
    target = Target((0.1, 0.2, 0.3, 1))
    first = [Vertex(4.3, 3.1, 0.2, color=(255, 0, 0)), Vertex(60.2, 20.4, 0.8, color=(0, 255, 0)), Vertex(10.7, 58.9, 0.5, color=(0, 0, 255))]
    second = [Vertex(50.1, 2.2, 0.4, color=(250, 240, 10)), Vertex(58.3, 60.6, 0.4, color=(10, 240, 250)), Vertex(2.4, 30.3, 0.4, color=(240, 10, 250))]
    for triangle in triangles(first + second):
        for x, y in triangle.pixels():
            if target.nearer(x, y, triangle.depth(x, y), True):
                target.store(x, y, triangle.value("color", x, y))
    glass = Triangle([Vertex(20.1, 20.2, 0.1, color=(255, 255, 255, 40)), Vertex(63.3, 33.1, 0.1, color=(255, 128, 0, 200)), Vertex(20.6, 50.2, 0.1, color=(0, 0, 0, 120))])
    for x, y in glass.pixels():
        if not target.nearer(x, y, glass.depth(x, y), False):
            continue
        source, kept = glass.value("color", x, y), target.load(x, y)
        rest = f32(1 - source[3])
        mixed = [f32(f32(source[c] * source[3]) + f32(kept[c] * rest)) for c in range(3)]
        target.store(x, y, mixed + [f32(source[3] + f32(kept[3] * rest))])
    for x, y in Triangle([Vertex(40.2, 40.1), Vertex(62.4, 44.3), Vertex(44.8, 62.7)]).pixels():
        target.stencil[y * SIZE + x] = 3
    cut_out = Triangle([Vertex(30.2, 45.3, color=(9, 9, 9)), Vertex(64.4, 40.2, color=(90, 200, 90)), Vertex(60.3, 64.4, color=(200, 90, 90))])
    for x, y in cut_out.pixels():
        if target.stencil[y * SIZE + x] == 3:
            target.store(x, y, cut_out.value("color", x, y), (0, 1, 2))
    for x in range(2, 30):                                             # the pixel at the end is not drawn
        target.store(x, 60, (1, 1, 1, 1))
    for y in range(5, 25):
        yellow = f32(Fraction(y - 5, 20))
        target.store(33, y, (yellow, yellow, 0, 1))
    target.store(5, 5, (1, 0, 1, 1))
    target.store(58, 6, (0, 1, 1, 1))
    return target


def mixed_texel(level, size, s, t):
    """Linear, repeated across and mirrored down."""
    x, y = Fraction(s) * size - Fraction(1, 2), Fraction(t) * size - Fraction(1, 2)
    left, top = math.floor(x), math.floor(y)
    across, down = f32(x - left), f32(y - top)

    def texel(column, row):
        row %= 2 * size
        if row >= size:
            row = 2 * size - 1 - row
        return level[row][column % size]

    rows = [[lerp(a, b, across) for a, b in zip(texel(left, row), texel(left + 1, row))] for row in (top, top + 1)]
    return [lerp(a, b, down) for a, b in zip(*rows)]


def modulated(sampled, color, fog, away):
    """The program: None when the pixel is discarded."""
    lit = [f32(a * b) for a, b in zip(sampled, color)]
    if lit[3] < 0.5:
        return None
    return [f32(f32(f32(lit[c] - away[c]) * fog) + away[c]) for c in range(3)] + [lit[3]]


def floor_and_sprite():
    away = [f32(c) for c in (0.55, 0.65, 0.8, 1)]
    target = Target(away)
    levels, size = [], 32
    while size:
        def shade(x, y, n=size):
            if n < 8:
                return 140
            return 230 if (x * 8 // n + y * 8 // n) & 1 else 50
        levels.append([[[f32((shade(x, y) - 20 * c) / 255) for c in range(3)] + [1.0] for x in range(size)] for y in range(size)])
        size >>= 1
    warm = (255, 230, 200)
    left, right = Vertex(-20.3, 64.2, 0.1, 1, warm, 0, 0, 1), Vertex(84.3, 64.2, 0.1, 1, warm, 2, 0, 1)
    far_left, far_right = Vertex(20.2, 24.3, 0.9, 6, warm, 0, 5, 0.2), Vertex(44.4, 24.3, 0.9, 6, warm, 2, 5, 0.2)
    for triangle in triangles([left, far_left, right, right, far_left, far_right]):
        level_of = {}
        for x, y in triangle.pixels():
            block = (x & ~1, y & ~1)
            if block not in level_of:
                at = [triangle.value("s", *p) + triangle.value("t", *p) for p in (block, (block[0] + 1, block[1]), (block[0], block[1] + 1))]
                longest = max(sum(((Fraction(at[n][lane]) - Fraction(at[0][lane])) * 32) ** 2 for lane in (0, 1)) for n in (1, 2))
                level_of[block] = f32(math.log2(longest) / 2)
            lod, s, t = level_of[block], triangle.value("s", x, y)[0], triangle.value("t", x, y)[0]
            if lod <= 0:
                sampled = mixed_texel(levels[0], 32, s, t)
            elif lod >= 5:
                sampled = mixed_texel(levels[5], 1, s, t)
            else:
                larger = int(lod)
                share = f32(lod - larger)
                sampled = [lerp(a, b, share) for a, b in zip(mixed_texel(levels[larger], 32 >> larger, s, t), mixed_texel(levels[larger + 1], 32 >> larger + 1, s, t))]
            color = modulated(sampled, triangle.value("color", x, y), triangle.value("fog", x, y)[0], away)
            if color and target.nearer(x, y, triangle.depth(x, y), True):
                target.store(x, y, color)
    corners = [Vertex(x, y, 0.05, 1, warm, s, t, 1) for x, y, s, t in ((24.2, 20.3, 0, 0), (48.2, 20.3, 1, 0), (24.2, 44.3, 0, 1), (48.2, 44.3, 1, 1))]
    for triangle in rectangle(*corners):
        for x, y in triangle.pixels():
            column, row = (math.floor(Fraction(triangle.value(name, x, y)[0]) * 16) % 16 for name in ("s", "t"))
            inside = (2 * column - 15) ** 2 + (2 * row - 15) ** 2 < 200
            sampled = [f32((column * 10 + c * 40) / 255) for c in range(3)] + [1.0 if inside else 0.0]
            color = modulated(sampled, triangle.value("color", x, y), triangle.value("fog", x, y)[0], away)
            if color and target.nearer(x, y, triangle.depth(x, y), True):
                target.store(x, y, color)
    return target


def indexed():
    target = Target((0, 0, 0, 1))
    for y in range(60):
        for x in range(64):
            n = (x // 5 + y // 3) & 15
            target.store(x, y, (f32(n * 2 / 31), f32((31 - n) / 31), f32((n * 7 & 31) / 31), n & 1))
    return target


def curves():
    target = Target((0, 0, 0, 0))
    for row in range(SIZE):
        for column in range(SIZE):
            x, y = (2 * column + 1) / 64, (2 * row + 1) / 64
            power, logarithm = f32(2.0 ** (x - 2)), f32(math.log2(y + 1))
            length = f32(math.sqrt(x * x + y * y))
            grey = f32(f32(x * f32(0.2)) + f32(y * f32(0.3)))
            target.store(column, row, (power, f32(logarithm / 2), f32(length * f32(0.33)), grey))
    return target


def multiplied():
    target = Target((0.4, 0.6, 0.8, 1))
    corner = Triangle([Vertex(0, 0, color=(200, 40, 10)), Vertex(64, 0, color=(20, 200, 10)), Vertex(0, 64, color=(90, 90, 200))])
    for x, y in corner.pixels():
        target.store(x, y, corner.value("color", x, y))
    for left in (8, 28):
        right = left + 28
        for triangle in rectangle(Vertex(left, 10, color=(120, 130, 140)), Vertex(right, 10, color=(160, 90, 80)), Vertex(left, 50, color=(70, 180, 90)), Vertex(right, 50, color=(150, 150, 150))):
            for x, y in triangle.pixels():
                target.store(x, y, [f32(2 * f32(a * b)) for a, b in zip(triangle.value("color", x, y)[:3], target.load(x, y))] + [1.0])
    return target


def picture_hash(pixels):
    value = 0xCBF29CE484222325
    for byte in pixels:
        value = (value ^ byte) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return value


def main():
    folder = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else None
    for draw in (shapes, floor_and_sprite, indexed, curves, multiplied):
        pixels = draw().bytes()
        print(f"{draw.__name__}: 0x{picture_hash(pixels):016X}")
        if folder:
            rgb = bytes(byte for n, byte in enumerate(pixels) if n % 4 != 3)
            (folder / f"{draw.__name__}.ppm").write_bytes(b"P6 %d %d 255\n" % (SIZE, SIZE) + rgb)


if __name__ == "__main__":
    main()
