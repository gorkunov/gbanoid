#!/usr/bin/env python3
"""Generates all game data: pixel art tiles, palettes, levels and lookup tables.

    gen.py <levels.txt> <out_dir>      writes gen.c and gen.h

Art is drawn here in code (procedurally or from ASCII pixel maps) so the whole
game builds from text files with nothing but python3 and a compiler.
"""
import colorsys
import math
import random
import sys

import icons

COLS, ROWS = 14, 14
TOTAL_LEVELS = 50          # the hand-made stages in levels.txt, then generated ones


# ------------------------------------------------------------------ helpers
def rgb(c):
    r, g, b = (max(0, min(255, int(v))) for v in c)
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def mul(a, k):
    return tuple(v * k for v in a)


WHITE = (255, 255, 255)


def canvas(w, h, fill=0):
    return [[fill] * w for _ in range(h)]


def parse(art):
    """ASCII art -> list of rows of booleans."""
    return [[ch == '#' for ch in row] for row in art.split('/')]


class TileSet:
    def __init__(self):
        self.tiles = []
        self.names = {}

    def add(self, px, dedupe=False):
        key = tuple(tuple(r) for r in px)
        if dedupe and key in self.tiles:
            return self.tiles.index(key)
        self.tiles.append(key)
        return len(self.tiles) - 1

    def add_canvas(self, name, cv, dedupe=False):
        """Slices a canvas into 8x8 tiles; returns indices in row-major order."""
        out = []
        for ty in range(0, len(cv), 8):
            for tx in range(0, len(cv[0]), 8):
                out.append(self.add([row[tx:tx + 8] for row in cv[ty:ty + 8]], dedupe))
        if name:
            self.names[name] = out[0]
        return out

    def emit(self, name):
        words = []
        for t in self.tiles:
            for row in t:
                words.append(sum((p & 15) << (4 * x) for x, p in enumerate(row)))
        return c_array('u32', name, words, '0x%08X', 8)


def c_array(ctype, name, values, fmt='%d', per_line=12):
    lines = []
    for i in range(0, len(values), per_line):
        lines.append('    ' + ', '.join(fmt % v for v in values[i:i + per_line]) + ',')
    return 'const %s %s[%d] = {\n%s\n};\n' % (ctype, name, len(values), '\n'.join(lines))


# --------------------------------------------------------------------- font
FONT = {
    'A': ".###./#...#/#...#/#####/#...#/#...#/#...#",
    'B': "####./#...#/#...#/####./#...#/#...#/####.",
    'C': ".###./#...#/#..../#..../#..../#...#/.###.",
    'D': "####./#...#/#...#/#...#/#...#/#...#/####.",
    'E': "#####/#..../#..../####./#..../#..../#####",
    'F': "#####/#..../#..../####./#..../#..../#....",
    'G': ".###./#...#/#..../#.###/#...#/#...#/.###.",
    'H': "#...#/#...#/#...#/#####/#...#/#...#/#...#",
    'I': ".###./..#../..#../..#../..#../..#../.###.",
    'J': "..###/...#./...#./...#./...#./#..#./.##..",
    'K': "#...#/#..#./#.#../##.../#.#../#..#./#...#",
    'L': "#..../#..../#..../#..../#..../#..../#####",
    'M': "#...#/##.##/#.#.#/#.#.#/#...#/#...#/#...#",
    'N': "#...#/##..#/#.#.#/#..##/#...#/#...#/#...#",
    'O': ".###./#...#/#...#/#...#/#...#/#...#/.###.",
    'P': "####./#...#/#...#/####./#..../#..../#....",
    'Q': ".###./#...#/#...#/#...#/#.#.#/#..#./.##.#",
    'R': "####./#...#/#...#/####./#.#../#..#./#...#",
    'S': ".####/#..../#..../.###./....#/....#/####.",
    'T': "#####/..#../..#../..#../..#../..#../..#..",
    'U': "#...#/#...#/#...#/#...#/#...#/#...#/.###.",
    'V': "#...#/#...#/#...#/#...#/#...#/.#.#./..#..",
    'W': "#...#/#...#/#...#/#.#.#/#.#.#/##.##/#...#",
    'X': "#...#/#...#/.#.#./..#../.#.#./#...#/#...#",
    'Y': "#...#/#...#/.#.#./..#../..#../..#../..#..",
    'Z': "#####/....#/...#./..#../.#.../#..../#####",
    '0': ".###./#...#/#..##/#.#.#/##..#/#...#/.###.",
    '1': "..#../.##../..#../..#../..#../..#../.###.",
    '2': ".###./#...#/....#/...#./..#../.#.../#####",
    '3': "####./....#/....#/.###./....#/....#/####.",
    '4': "...#./..##./.#.#./#..#./#####/...#./...#.",
    '5': "#####/#..../####./....#/....#/#...#/.###.",
    '6': ".###./#..../#..../####./#...#/#...#/.###.",
    '7': "#####/....#/...#./..#../..#../..#../..#..",
    '8': ".###./#...#/#...#/.###./#...#/#...#/.###.",
    '9': ".###./#...#/#...#/.####/....#/....#/.###.",
    '!': "..#../..#../..#../..#../..#../...../..#..",
    '?': ".###./#...#/....#/...#./..#../...../..#..",
    '.': "...../...../...../...../...../.##../.##..",
    ',': "...../...../...../...../.##../..#../.#...",
    ':': "...../.##../.##../...../.##../.##../.....",
    '-': "...../...../...../#####/...../...../.....",
    '+': "...../..#../..#../#####/..#../..#../.....",
    "'": "..#../..#../...../...../...../...../.....",
    '/': "....#/....#/...#./..#../.#.../#..../#....",
    '*': "...../#.#.#/.###./#####/.###./#.#.#/.....",
    '<': "...#./..#../.#.../#..../.#.../..#../...#.",
    '>': ".#.../..#../...#./....#/...#./..#../.#...",
    '=': "...../...../#####/...../#####/...../.....",
    '$': ".#.#./#####/#####/#####/.###./..#../.....",   # heart (lives)
    '&': "#####/#...#/.#.#./..#../.#.#./#...#/#####",   # hourglass (slow-mo charges)
    '%': "##..#/##.#./...#./..#../.#.../.#.##/#..##",
    '_': "...../...../...../...../...../...../#####",
}


def font_tile(ch):
    cv = canvas(8, 8)
    if ch in FONT:
        g = parse(FONT[ch])
        for y in range(7):
            for x in range(5):
                if g[y][x]:
                    cv[y][x + 1] = 14
        for y in range(7):
            for x in range(5):
                if g[y][x] and cv[y + 1][x + 2] == 0:
                    cv[y + 1][x + 2] = 15
    return cv


# ------------------------------------------------------------------- bricks
# Palette indices of a colour ramp from darkest to lightest: thirteen shades
# per brick colour, of which ten form the main ramp.
LEVELS = [1, 7, 2, 8, 3, 9, 4, 10, 5, 6]
COOL, WARM = 11, 12               # a bluish shadow and a warm bounce light


def shade(b, x=0, y=0, dither=0.6, levels=LEVELS):
    """Brightness 0..1 -> palette index, with a touch of ordered dither."""
    v = b * (len(levels) - 1) + ((0, 2, 3, 1)[(y & 1) * 2 + (x & 1)] / 4.0 - 0.375) * dither
    return levels[max(0, min(len(levels) - 1, int(round(v))))]


def brick_base(bands=None):
    """A bevelled block lit from the top left."""
    cv = canvas(16, 8)
    for y in range(7):
        for x in range(15):
            b = bands[y] if bands else 0.66 - y * 0.065
            b += 0.10 * math.exp(-((x - 3 - y * 1.5) ** 2) / 5.0)        # diagonal sheen
            if y == 0:
                b = 0.92 if x < 13 else 0.72
            elif x == 0:
                b = 0.84 - y * 0.03
            elif y == 6:
                b = 0.16 if x < 14 else 0.08
            elif x == 14:
                b = 0.26 - y * 0.02
            cv[y][x] = shade(b, x, y)
    for x in range(1, 13, 4):
        cv[6][x] = COOL
    cv[5][13] = WARM
    for x in range(16):
        cv[7][x] = 1
    for y in range(8):
        cv[y][15] = 1
    return cv


CRACK_A = [(7, 1), (8, 2), (7, 3), (8, 4), (9, 5), (8, 6), (6, 3)]
CRACK_B = [(3, 1), (4, 2), (5, 3), (4, 4), (3, 5), (12, 6), (11, 5), (12, 4), (11, 3), (12, 2), (10, 5)]


def brick(style):
    cv = brick_base()
    if style == 'normal':
        cv[1][2] = cv[1][3] = cv[2][2] = 6    # glint
        cv[2][3] = 5
    elif style.startswith('silver'):
        cv = brick_base([0.9, 0.86, 0.7, 0.34, 0.5, 0.72, 0.2])     # chrome: sky, horizon, ground
        for x in range(3, 13):
            cv[2][x] = 2
            cv[5][x] = 5
        for y in range(2, 6):
            cv[y][3] = 2
            cv[y][12] = 5
        cv[3][5] = cv[3][6] = cv[4][5] = 6    # glint
    elif style.startswith('steel'):
        cv = brick_base([0.8, 0.6, 0.52, 0.44, 0.4, 0.34, 0.2])
        for (x, y) in ((2, 2), (12, 2), (2, 4), (12, 4)):
            cv[y][x] = 6
            cv[y + 1][x + 1] = 1
            cv[y + 1][x] = 2
            cv[y][x + 1] = 2
        for x in range(5, 11):
            cv[3][x] = 4
            cv[4][x] = 2
    elif style == 'gold':
        cv = brick_base([0.92, 0.82, 0.7, 0.56, 0.46, 0.36, 0.2])
        for x in range(2, 13):
            cv[2][x] = 5
            cv[5][x] = 2
        for y in range(2, 6):
            cv[y][2] = 5
            cv[y][12] = 2
        cv[3][4] = cv[3][9] = 6
        cv[4][5] = cv[4][10] = WARM
    elif style == 'tnt':
        for y in range(1, 6):
            for x in range(1, 14):
                cv[y][x] = 3 if ((x + y) // 2) % 2 else 1
        for x in range(1, 14):
            cv[1][x] = 4 if cv[1][x] == 3 else 1
    elif style == 'bomb':                         # heavy bomb: dark case, glowing frame and core
        for y in range(1, 6):
            for x in range(1, 14):
                edge = y in (1, 5) or x in (1, 13)
                core = 5 <= x <= 9 and 2 <= y <= 4 and (x, y) not in ((5, 2), (9, 2), (5, 4), (9, 4))
                cv[y][x] = 3 if edge or core else 1
        cv[2][6] = cv[2][7] = 4
        cv[3][3] = cv[3][11] = 4
    elif style in ('portal_a', 'portal_b'):
        for y in range(1, 6):
            for x in range(1, 14):
                d = max(abs(x - 7) / 2.0, abs(y - 3))
                cv[y][x] = 6 if d < 0.8 else (1 if d < 1.8 else (5 if d < 2.6 else 1))
    elif style == 'regen':
        for x in range(5, 10):
            cv[3][x] = 6
        for y in range(1, 6):
            cv[y][7] = 6
        cv[4][8] = cv[5][8] = 2
    elif style == 'gen':
        for y in range(1, 6):
            for x in range(3, 12):
                d = abs(x - 7) / 2.0 + abs(y - 3)
                if d <= 1:
                    cv[y][x] = 6
                elif d <= 2:
                    cv[y][x] = 1
                elif d <= 2.6:
                    cv[y][x] = 5
    elif style in ('mirror_f', 'mirror_b'):
        cv = canvas(16, 8)
        for y in range(8):
            x0 = (7 - y) * 2
            for k, v in enumerate((2, 5, 6, 4)):
                x = x0 - 1 + k
                if 0 <= x < 16:
                    cv[y][x] = v
        if style == 'mirror_b':
            cv = [row[::-1] for row in cv]
    elif style == 'magnet':
        cv = canvas(16, 8)
        for y in range(7):
            for x in range(15):
                red = x < 7
                if y in (0, 6) and x in (0, 14):
                    continue
                if x == 7 or y in (0, 6) and False:
                    c = 1
                elif x in (0, 1, 13, 14):
                    c = 8
                elif y == 0:
                    c = 4 if red else 7
                elif y == 6:
                    c = 2 if red else 5
                else:
                    c = 3 if red else 6
                cv[y][x] = c
        for x in range(16):
            cv[7][x] = 1 if 0 < x < 15 else 0
    elif style == 'hidden':
        cv = canvas(16, 8)
        for y in range(7):
            for x in range(15):
                edge = y in (0, 6) or x in (0, 14)
                if edge:
                    cv[y][x] = 11 if (x + y) % 2 == 0 else 0
                else:
                    cv[y][x] = 10 if (x + y) % 2 == 0 else 9
    elif style == 'sniper':
        # special palette: 1 dark, 2-4 reds, 8 white, 9-11 greys
        cv = canvas(16, 8)
        for y in range(7):
            for x in range(15):
                if y in (0, 6) and x in (0, 14):
                    continue
                cv[y][x] = 11 if y == 0 else (1 if y == 6 or x in (0, 14) else (10 if y < 3 else 9))
        for x in range(2, 13):                    # cross hairs
            cv[3][x] = 1
        for y in range(1, 6):
            cv[y][7] = 1
        for (x, y, v) in ((6, 2, 2), (7, 2, 3), (8, 2, 2), (6, 3, 3), (7, 3, 8), (8, 3, 3), (6, 4, 2), (7, 4, 3), (8, 4, 2),
                          (5, 3, 2), (9, 3, 2), (2, 3, 3), (12, 3, 3)):
            cv[y][x] = v                          # the red eye
    elif style == 'over_shield':
        cv = canvas(16, 8)
        for y in range(7):
            for x in range(15):
                edge = y in (0, 6) or x in (0, 14)
                corner = y in (0, 6) and x in (0, 14)
                if edge and not corner:
                    cv[y][x] = 12
        for (x, y) in ((3, 2), (4, 1), (10, 5), (11, 4)):
            cv[y][x] = 12
    elif style == 'over_armour':
        cv = canvas(16, 8)
        for (x, y) in ((0, 0), (1, 0), (2, 0), (0, 1), (0, 2), (14, 0), (13, 0), (12, 0), (14, 1), (14, 2),
                       (0, 6), (1, 6), (2, 6), (0, 5), (0, 4), (14, 6), (13, 6), (12, 6), (14, 5), (14, 4)):
            cv[y][x] = 13
    cracks = {'silver1': CRACK_A, 'steel1': CRACK_A, 'steel2': CRACK_A + CRACK_B}.get(style, [])
    for (x, y) in cracks:
        cv[y][x] = 1
    return cv


BLAST_FRAMES = 6
BLAST_HEAT = [1, 2, 7, 3, 8, 4, 5, 6]            # the fire ball palette, coldest to hottest


def blast_frame(size, f):
    """One frame of an explosion: a ragged fireball that swells, cools from
    the middle outwards into a ring of embers, with a shock ring ahead of it."""
    t = f / (BLAST_FRAMES - 1.0)
    half = size / 2.0
    radius = half * 0.94 * (1 - (1 - t) ** 2.2) + half * 0.06
    hole = max(0.0, (t - 0.3) / 0.7) ** 0.8 * 0.93
    shock = half * 0.97 * min(1.0, 0.45 + t * 1.3)
    rnd = random.Random(900 + f // 2)
    lobes = [(rnd.randint(3, 11), rnd.uniform(0, 6.28), rnd.uniform(0.04, 0.11)) for _ in range(4)]
    cv = canvas(size, size)
    for y in range(size):
        for x in range(size):
            dx, dy = x + 0.5 - half, y + 0.5 - half
            d = math.hypot(dx, dy)
            a = math.atan2(dy, dx)
            edge = radius * (1 + sum(amp * math.sin(a * k + ph + f * 0.5) for k, ph, amp in lobes))
            pos = d / edge if edge > 0 else 9
            dith = ((0, 2, 3, 1)[(y & 1) * 2 + (x & 1)] / 4.0 - 0.375)
            if hole + dith * 0.12 < pos <= 1:
                heat = (1 - (pos - hole) / (1 - hole + 0.001)) ** 0.7 * (1.15 - t * 0.95)
                if t > 0.55 and heat + dith * 0.5 < 0.12:
                    continue                                  # the embers break up as they die
                cv[y][x] = BLAST_HEAT[max(0, min(7, int(heat * 8 + dith * 1.2)))]
            elif t < 0.75 and abs(d - shock) < (1.3 if size > 32 else 0.8) and d > edge:
                if t < 0.4 or (x + y) & 1:
                    cv[y][x] = BLAST_HEAT[5 if t < 0.4 else 3]
    return cv


def ramp(base):
    """Palette entries 1..13 for a brick colour: the classic six (outline,
    shadow, base, light, lighter, specular), four in-between shades, a cool
    shadow, a warm bounce light and a deep saturated tone."""
    return [mul(base, 0.22), mul(base, 0.58), base, mix(base, WHITE, 0.33),
            mix(base, WHITE, 0.62), mix(base, WHITE, 0.92),
            mul(base, 0.40), mul(base, 0.79), mix(base, WHITE, 0.16), mix(base, WHITE, 0.48),
            mix(mul(base, 0.45), (40, 24, 110), 0.40), mix(base, (255, 236, 190), 0.55),
            mix(mul(base, 0.7), (base[0] * 1.1, base[1] * 0.7, base[2] * 0.9), 0.5)]


BRICK_COLOURS = [
    (232, 48, 64),     # red
    (246, 128, 36),    # orange
    (246, 208, 44),    # yellow
    (64, 200, 80),     # green
    (48, 200, 224),    # cyan
    (72, 112, 244),    # blue
    (172, 88, 236),    # purple
]
SILVER = (176, 184, 204)
STEEL = (104, 116, 148)
GOLD = (228, 176, 48)
TNT = (255, 196, 32)


# -------------------------------------------------------------------- walls
WALL_RAMP = [1, 3, 5, 4, 3, 2, 2, 1]


def wall_tile(kind):
    cv = canvas(8, 8)
    for y in range(8):
        for x in range(8):
            if kind == 'v':
                cv[y][x] = WALL_RAMP[x]
            elif kind == 'vj':
                cv[y][x] = WALL_RAMP[x]
                if y == 3 and 0 < x < 7:
                    cv[y][x] = 2
                if y == 4 and 0 < x < 7:
                    cv[y][x] = 5 if x < 4 else 4
            elif kind == 'h':
                cv[y][x] = WALL_RAMP[y]
            elif kind == 'hj':
                cv[y][x] = WALL_RAMP[y]
                if x == 3 and 0 < y < 7:
                    cv[y][x] = 2
                if x == 4 and 0 < y < 7:
                    cv[y][x] = 5 if y < 4 else 4
            elif kind == 'c':
                cv[y][x] = WALL_RAMP[min(x, y)]
    return cv


# ----------------------------------------------------------------- patterns
def pattern(n):
    cv = canvas(32, 32, 1)
    if n == 0:      # grid
        for y in range(32):
            for x in range(32):
                if x % 16 == 0 or y % 16 == 0:
                    cv[y][x] = 2
        for cy in (0, 16):
            for cx in (0, 16):
                for d in range(-2, 3):
                    cv[(cy + d) % 32][cx] = 3
                    cv[cy][(cx + d) % 32] = 3
    elif n == 1:    # diagonals
        for y in range(32):
            for x in range(32):
                if (x + y) % 16 < 2:
                    cv[y][x] = 2
                if (x - y) % 32 == 0:
                    cv[y][x] = 3
    elif n == 2:    # rings
        for y in range(32):
            for x in range(32):
                ox = 8 if (y // 16) % 2 else 0
                dx = (x + ox) % 16 - 7.5
                dy = y % 16 - 7.5
                d = math.hypot(dx, dy)
                if 5.5 <= d < 6.6:
                    cv[y][x] = 2
                elif d < 1.2:
                    cv[y][x] = 3
    elif n == 3:    # stars
        stars = [(3, 4, 4), (12, 20, 3), (20, 7, 2), (27, 15, 3), (8, 28, 2), (17, 25, 4),
                 (29, 29, 2), (24, 1, 2), (1, 14, 2), (14, 11, 2), (6, 17, 3), (22, 20, 2)]
        for (x, y, c) in stars:
            cv[y][x] = c
            if c == 4:
                for (dx, dy) in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    cv[(y + dy) % 32][(x + dx) % 32] = 2
    elif n == 4:    # circuit
        def line(x0, y0, x1, y1):
            for y in range(min(y0, y1), max(y0, y1) + 1):
                for x in range(min(x0, x1), max(x0, x1) + 1):
                    cv[y % 32][x % 32] = 2
        line(0, 5, 20, 5); line(20, 5, 20, 18); line(20, 18, 31, 18)
        line(0, 18, 6, 18); line(6, 18, 6, 26); line(0, 26, 6, 26)
        line(6, 26, 31, 26); line(26, 5, 31, 5); line(26, 5, 26, 12)
        line(12, 12, 26, 12); line(12, 12, 12, 0); line(12, 27, 12, 31)
        for (x, y) in ((20, 5), (20, 18), (6, 18), (6, 26), (26, 5), (26, 12), (12, 12)):
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    cv[(y + dy) % 32][(x + dx) % 32] = 3
            cv[y][x] = 4
    elif n == 5:    # chevrons
        for y in range(32):
            for x in range(32):
                v = (abs(x % 16 - 8) + y) % 8
                if v == 0:
                    cv[y][x] = 2
                elif v == 4 and x % 16 in (0, 8):
                    cv[y][x] = 3
    return cv


LEVEL_HUES = [220, 280, 170, 20, 250, 130, 45, 320, 200, 0]


def tint(h):
    def hsv(s, v):
        r, g, b = colorsys.hsv_to_rgb(h / 360.0, s, v)
        return (r * 255, g * 255, b * 255)
    return [hsv(0.70, 0.11), hsv(0.62, 0.19), hsv(0.52, 0.30), hsv(0.35, 0.50)]


# --------------------------------------------------------------------- logo
def logo():
    """Chrome-style title rendered from the 5x7 font, 30x6 tiles."""
    S, W, H = 4, 240, 48
    text = "GBANOID"
    lw, gap = 5 * S, 3
    x0 = (W - (len(text) * lw + (len(text) - 1) * gap)) // 2
    y0 = 8
    face = canvas(W, H)
    for i, ch in enumerate(text):
        g = parse(FONT[ch])
        for y in range(7 * S):
            for x in range(lw):
                if g[y // S][x // S]:
                    face[y0 + y][x0 + i * (lw + gap) + x] = 1
    cv = canvas(W, H)

    def is_face(x, y):
        return 0 <= x < W and 0 <= y < H and face[y][x]

    def near(x, y):
        return any(is_face(x + dx, y + dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1))

    for y in range(H):
        for x in range(W):
            if face[y][x]:
                ly = y - y0                       # 0..27
                if ly < 14:
                    idx = 2 + min(3, ly * 4 // 14)    # 2..5 sky band
                else:
                    idx = 6 + min(3, (ly - 14) * 4 // 14)   # 6..9 ground band
                if not is_face(x, y - 1) or not is_face(x - 1, y):
                    idx = 10                      # top/left bevel
                elif not is_face(x, y + 1) or not is_face(x + 1, y):
                    idx = 12                      # bottom/right bevel
                cv[y][x] = idx
            elif near(x, y):
                cv[y][x] = 1
            elif near(x - 2, y - 2) or is_face(x - 2, y - 2):
                cv[y][x] = 11
    return cv


LOGO_PAL = {
    1: (14, 10, 40), 2: (255, 250, 210), 3: (255, 232, 130), 4: (255, 204, 70), 5: (250, 160, 40),
    6: (150, 30, 70), 7: (210, 50, 70), 8: (245, 100, 60), 9: (255, 170, 80),
    10: (255, 255, 255), 11: (6, 4, 18), 12: (110, 30, 50),
}


# ------------------------------------------------------------------ sprites
def paddle(w, plain=False):
    sw = 32 if w <= 32 else (48 if w == 48 else 64)
    cv = canvas(sw, 8)
    fill = {1: 6, 2: 5, 3: 4, 4: 11, 5: 3, 6: 10}      # a metal tube: seven greys
    cap = {1: 13, 2: 14, 3: 9, 4: 8, 5: 12, 6: 7}        # glowing ends: six shades
    for y in range(8):
        inset = 2 if y in (0, 7) else (1 if y in (1, 6) else 0)
        for x in range(inset, w - inset):
            edge = y in (0, 7) or x == inset or x == w - inset - 1
            if edge:
                c = 1
            elif x < 5 or x >= w - 5:
                c = cap[y]
            elif x == 5 or x == w - 6:
                c = 1
            else:
                c = fill[y]
                if plain:
                    pass
                elif abs(x - (w - 1) / 2) < 2 and y in (3, 4):
                    c = 9 if y == 3 else 8
                elif (x - 6) % 6 == 5 and y in (2, 3, 4, 5) and abs(x - (w - 1) / 2) > 4:
                    c = 2                      # panel seams
            cv[y][x] = c
    return cv


BALL_LEVELS = [1, 2, 7, 3, 8, 4, 5, 6]


def ball_art(rx, ry):
    """A shaded sphere (or the squashed one shown for a moment after a bounce)."""
    cv = canvas(8, 8)
    for y in range(8):
        for x in range(8):
            dx, dy = (x + 0.5 - 4) / rx, (y + 0.5 - 4) / ry
            d2 = dx * dx + dy * dy
            if d2 > 1.0:
                continue
            nz = math.sqrt(1 - d2)
            light = max(0.0, -dx * 0.48 - dy * 0.58 + nz * 0.66)        # lit from the upper left
            cv[y][x] = shade(0.10 + 0.86 * light, x, y, 0.0, BALL_LEVELS)
            if (dx + 0.38) ** 2 + (dy + 0.42) ** 2 < 0.06:
                cv[y][x] = 6
            elif d2 > 0.55 and dx > 0.25 and dy > 0.25:
                cv[y][x] = 9                                             # bounce light on the dark side
    return cv


# Capsule pictures: # white, y yellow, r red, c cyan, g grey, k dark.
ICONS = {
    'EXPAND':  ["..#....#..", ".##....##.", "###cccc###", "###cccc###", ".##....##.", "..#....#.."],
    'MULTI':   ["....##....", "...####...", "...#gg#...", "....gg....", ".##....##.", "####..####", "#gg#..#gg#", ".gg....gg."],
    'BREAKER': ["y.....##..", ".yy..####.", "yyryy#####", ".yyry####g", "yyryy###gg", ".yy..#ggg.", "y.....gg.."],
    'LASER':   [".y......y.", ".r......r.", ".r......r.", ".r......r.", "..........", "c########c", "cggggggggc"],
    'CATCH':   ["....##....", "...####...", "....gg....", "c........c", "c........c", "##......##", ".########.", "..gggggg.."],
    'SLOW':    ["##########", ".#......#.", "..#yyyy#..", "...#yy#...", "....##....", "...#y.#...", "..#.y..#..", ".#yyyyyy#.", "##########"],
    'LIFE':    [".rr....rr.", "r##r..rrrr", "r#rrrrrrrr", "rrrrrrrrrr", ".rrrrrrrr.", "..rrrrrr..", "...rrrr...", "....rr...."],
    'SHIELD':  ["....##....", "...####...", "....gg....", "..........", "..........", "cccccccccc", "##########", "cccccccccc"],
    'BLAST':   ["#...#...#.", ".#..#..#..", "..#rrr#...", "###r#r###.", "..#rrr#...", ".#..#..#..", "#...#...#."],
    'DOUBLE':  ["......###.", ".....#...#", ".........#", "k.k.....#.", ".k.....#..", "k.k...#...", ".....#####"],
    'DIVIDER': ["....##....", "....##....", "...k..k...", "..k....k..", ".k......k.", "##......##", "##......##"],
    'MAGNET':  [".rr....cc.", ".rr....cc.", ".##....##.", ".##....##.", ".##....##.", ".###..###.", "..######..", "...gggg..."],
    'GRAVITY': ["....yy....", "....yy....", "..######..", "yy######yy", "yy####ggyy", "..##gggg..", "....yy....", "....yy...."],
    'MAGBALL': ["..######..", "r.######.c", "rr######cc", "rr####ggcc", "r.##gggg.c", "...gggg..."],
    'RAILGUN': ["r........c", "ry......cc", ".yy....cc.", "..yy..cc..", "...y##c...", "....##....", "..######..", ".gggggggg."],
    'SHRINK':  ["#........#", "##......##", "###.cc.###", "###.cc.###", "##......##", "#........#"],
    'FAST':    ["#...#.....", ".#...#....", "..#...#...", "...#...#..", "..#...#...", ".#...#....", "#...#....."],
    'REVERSE': ["..#.......", ".##.......", "#########.", ".##.......", ".......y..", ".......yy.", ".yyyyyyyyy", ".......yy.", ".......y.."],
    'GHOST':   ["..######..", ".########.", "##kk##kk##", "##kk##kk##", "##########", "##########", "#g######g#", "#.g#..#g.#"],
    'ANCHOR':  ["....##....", "...#..#...", "....##....", "..######..", "....##....", "#...##...#", "#...##...#", ".#..##..#.", "..gggggg.."],
    'MYSTERY': ["..######..", ".##....##.", ".......##.", "......##..", "....###...", "....##....", "..........", "....yy....", "....yy...."],
}
ICON_INK = {'#': 6, 'y': 10, 'c': 12, 'r': 13, 'g': 14, 'k': 15}
# capsule order defines the CAP_* ids used by the game
CAPSULES = [
    ('EXPAND', 0), ('MULTI', 1), ('BREAKER', 2), ('LASER', 1), ('CATCH', 0), ('SLOW', 0),
    ('LIFE', 2), ('SHIELD', 1), ('BLAST', 2), ('DOUBLE', 2), ('DIVIDER', 2), ('GRAVITY', 1), ('MAGNET', 1), ('MAGBALL', 1),
    ('RAILGUN', 2),
    ('SHRINK', 3), ('FAST', 3), ('REVERSE', 4), ('GHOST', 4), ('ANCHOR', 4),
]
CAPSULE_BASES = [(48, 184, 72), (56, 116, 240), (232, 164, 28), (220, 40, 52), (144, 56, 208), (130, 134, 150)]

def capsule(name):
    """A 16x16 rounded badge in the capsule's class colour, with its picture."""
    cv = canvas(16, 16)
    body = [5, 8, 4, 4, 3, 3, 3, 7, 7, 2, 2, 9]          # rows 2..13, light to dark
    for y in range(1, 15):
        inset = {1: 3, 2: 1, 13: 1, 14: 3}.get(y, 0)
        for x in range(inset, 16 - inset):
            edge = y in (1, 14) or x in (inset, 15 - inset)
            cv[y][x] = 1 if edge else body[y - 2]
    cv[2][2] = cv[13][2] = cv[2][13] = cv[13][13] = 1
    for x in range(4, 9):                                 # gloss
        cv[3][x] = 5
    cv[4][3] = cv[5][2] = 5
    cv[12][12] = cv[11][13] = 8                           # bounce light
    art = ICONS[name]
    x0, y0 = 3, 3 + (10 - len(art)) // 2
    for y, row in enumerate(art):                         # drop shadow first, then the picture
        for x, ch in enumerate(row):
            if ch != '.' and cv[y0 + y + 1][x0 + x + 1] != 1:
                cv[y0 + y + 1][x0 + x + 1] = 9
    for y, row in enumerate(art):
        for x, ch in enumerate(row):
            if ch != '.':
                cv[y0 + y][x0 + x] = ICON_INK[ch]
    return cv


PARTICLE_PAL = BRICK_COLOURS + [
    (208, 214, 230), (130, 142, 170), (244, 204, 84), (255, 255, 255),
    (255, 140, 30), (255, 232, 96), (120, 240, 255), (255, 60, 60),
]


# ------------------------------------------------------------------- levels
CELL = {'.': 0, 'R': 1, 'O': 2, 'Y': 3, 'G': 4, 'C': 5, 'B': 6, 'P': 7, 's': 8, 'S': 9, '#': 10, 'X': 11,
        '1': 12, '2': 13, '+': 14, 'W': 15, '/': 16, '\\': 17, 'M': 18, '?': 19, 'Z': 20, '@': 21}
GOLD_T, TNT_T, PORTAL_A, PORTAL_B, REGEN_T, GEN_T, MIRROR_F, MIRROR_B, MAGNET_T, HIDDEN_T = range(10, 20)
SNIPER_T = 20
BOMB_T = 21
FIXED = (GOLD_T, PORTAL_A, PORTAL_B, MIRROR_F, MIRROR_B)      # can never be destroyed
SHIELD_RANGE = 2                                              # generator reach, in cells


def shielded_cells(rows):
    out = set()
    for r in range(ROWS):
        for c in range(COLS):
            if rows[r][c] == GEN_T:
                for rr in range(max(0, r - SHIELD_RANGE), min(ROWS, r + SHIELD_RANGE + 1)):
                    for cc in range(max(0, c - SHIELD_RANGE), min(COLS, c + SHIELD_RANGE + 1)):
                        if rows[rr][cc] and rows[rr][cc] not in FIXED and rows[rr][cc] != GEN_T:
                            out.add((cc, rr))
    return out


def validate(rows):
    """Returns None if the level can be cleared, else a description of the problem.

    A brick is reachable if the ball can get to it past indestructible blocks and
    past bricks still protected by a shield generator. Generators are knocked out
    in whatever order they become reachable."""
    rows = [row[:] for row in rows]
    for kind in (PORTAL_A, PORTAL_B):
        n = sum(row.count(kind) for row in rows)
        if n == 1:
            return 'a portal has no partner'
    if sum(1 for row in rows for v in row if v and v not in FIXED) < 12:
        return 'too few bricks to break'
    while True:
        shield = shielded_cells(rows)
        seen = set()
        stack = [(c, ROWS) for c in range(COLS)]      # the ball only ever comes up from below: walls on the other sides
        while stack:
            c, r = stack.pop()
            for (nc, nr) in ((c + 1, r), (c - 1, r), (c, r + 1), (c, r - 1)):
                if 0 <= nc < COLS and 0 <= nr < ROWS and (nc, nr) not in seen:
                    seen.add((nc, nr))                 # can be touched...
                    if rows[nr][nc] not in FIXED and (nc, nr) not in shield:
                        stack.append((nc, nr))         # ...and broken through
        gens = [(c, r) for r in range(ROWS) for c in range(COLS) if rows[r][c] == GEN_T]
        hit = [g for g in gens if g in seen]
        if gens and not hit:
            return 'a shield generator cannot be reached'
        if not gens:
            for r in range(ROWS):
                for c in range(COLS):
                    if rows[r][c] and rows[r][c] not in FIXED and (c, r) not in seen:
                        return 'unreachable brick at col %d row %d' % (c, r)
            return None
        for (c, r) in hit:
            rows[r][c] = 0


def load_levels(path):
    levels = []
    for raw in open(path):
        line = raw.rstrip('\n')
        if not line.strip() or line.startswith('#') and len(line) != COLS:
            continue
        if line.startswith('@'):
            levels.append((line[1:].strip(), []))
            continue
        if not levels:
            sys.exit('levels: row before the first @ line')
        if len(line) != COLS or any(ch not in CELL for ch in line):
            sys.exit('levels: bad row %r in %s' % (line, levels[-1][0]))
        levels[-1][1].append([CELL[ch] for ch in line])
    out = []
    for name, rows in levels:
        if len(rows) > ROWS or len(name) > 20:
            sys.exit('levels: %s is too tall or its name too long' % name)
        rows = rows + [[0] * COLS for _ in range(ROWS - len(rows))]
        problem = validate(rows)
        if problem:
            sys.exit('levels: %s: %s' % (name, problem))
        out.append((name, rows))
    return out


# ------------------------------------------------------- generated levels
HALF = COLS // 2
ADJECTIVES = ['NEON', 'IRON', 'HOLLOW', 'BROKEN', 'SILENT', 'CRIMSON', 'FROZEN', 'ELECTRIC', 'HIDDEN', 'TWIN',
              'LOST', 'SOLAR', 'LUNAR', 'RUSTED', 'GLASS', 'WILD', 'DEEP', 'STATIC', 'PRISM', 'EMBER']
NOUNS = ['GARDEN', 'ENGINE', 'CITADEL', 'MAZE', 'REACTOR', 'TEMPLE', 'HARBOR', 'ORBIT', 'CANYON', 'CIRCUIT',
         'GATE', 'SPIRE', 'FORGE', 'LATTICE', 'HIVE', 'CROWN', 'BASTION', 'MIRAGE', 'NEXUS', 'ARENA']


def shape(kind, c, r, h, k):
    """Whether the left-half cell (c 0..6, r 1..h) is filled for a pattern."""
    x, mid = HALF - 0.5 - c, (h + 1) / 2.0          # x: distance from the centre line
    if kind == 'stripes':
        return r % (2 + k % 2) != 0
    if kind == 'checker':
        return (c + r) % 2 == 0
    if kind == 'diamond':
        return x / 7.0 + abs(r - mid) / (h / 2.0) <= 1.0
    if kind == 'rings':
        return min(c, r - 1, h - r) % 2 == 0
    if kind == 'columns':
        return c % (2 + k % 2) != 1
    if kind == 'pyramid':
        return x <= r * (7.0 / h)
    if kind == 'funnel':
        return x >= (r - 1) * (6.0 / h)
    if kind == 'cross':
        return x < 2 or abs(r - mid) < 1.2
    if kind == 'waves':
        return (r + int(2.2 * math.sin(c * 0.9 + k))) % 3 != 0
    if kind == 'frame':
        edge = min(c, r - 1, h - r)
        return edge == 0 or (x < 3 and abs(r - mid) < 2)
    if kind == 'diagonal':
        return (c + r + k) % 3 != 0
    if kind == 'hourglass':
        return x <= abs(r - mid) * 1.6 + 0.6
    if kind == 'towers':
        return c % 3 != 2 and r >= 1 + (c * 5 + k) % 4
    if kind == 'scatter':
        return ((c * 7 + r * 13 + k * 5) % 11) < 6
    return True


SHAPES = ['stripes', 'diamond', 'rings', 'checker', 'pyramid', 'columns', 'waves', 'frame', 'cross',
          'diagonal', 'hourglass', 'funnel', 'towers', 'scatter']


def colour(mode, c, r, k):
    if mode == 0:
        return 1 + (r + k) % 7
    if mode == 1:
        return 1 + (c + k) % 7
    if mode == 2:
        return 1 + (c + r + k) % 7
    if mode == 3:
        return 1 + (min(c, r) + k) % 7
    return 1 + ((r // 2) * 3 + k) % 7


def generate_level(index, attempt):
    """One mirrored stage; difficulty and the special blocks used grow with index."""
    rng = random.Random(index * 7919 + attempt * 104729 + 17)
    d = (index - 10) / 39.0
    h = rng.randint(7, 10) if d < 0.5 else rng.randint(8, 11)
    kind = SHAPES[(index + attempt) % len(SHAPES)]
    k, mode = rng.randint(0, 9), rng.randint(0, 4)
    g = [[0] * COLS for _ in range(ROWS)]

    def put(c, r, v):
        g[r][c] = v
        g[r][COLS - 1 - c] = {MIRROR_F: MIRROR_B, MIRROR_B: MIRROR_F}.get(v, v)

    for r in range(1, h + 1):
        for c in range(HALF):
            if shape(kind, c, r, h, k):
                v = colour(mode, c, r, k)
                roll = rng.random()
                if roll < 0.10 * d:
                    v = 9
                elif roll < 0.10 * d + 0.06 + 0.22 * d:
                    v = 8
                put(c, r, v)

    def cells(filled):
        return [(c, r) for r in range(1, h + 2) for c in range(HALF) if bool(g[r][c]) == filled and r < ROWS - 2]

    def scatter(v, count, filled):
        pool = cells(filled)
        rng.shuffle(pool)
        for (c, r) in pool[:count]:
            put(c, r, v)

    scatter(TNT_T, rng.randint(1, 2 + int(3 * d)), True)
    if rng.random() < 0.25 + 0.45 * d:
        scatter(GOLD_T, rng.randint(1, 2), rng.random() < 0.5)
    features = ['portal', 'mirror', 'magnet', 'hidden', 'regen', 'gen']
    chosen = [features[(index - 10) % 6]]
    if index >= 16:
        chosen.append(rng.choice([f for f in features if f != chosen[0]]))
    if index >= 34:
        chosen.append(rng.choice([f for f in features if f not in chosen]))
    for f in chosen:
        if f == 'portal':
            scatter(PORTAL_A, 1, False)
            if index >= 28 and rng.random() < 0.6:
                scatter(PORTAL_B, 1, False)
        elif f == 'mirror':
            pool = [p for p in cells(False) if p[1] >= 2]
            rng.shuffle(pool)
            for (c, r) in pool[:rng.randint(1, 3)]:
                put(c, r, rng.choice([MIRROR_F, MIRROR_B]))
        elif f == 'magnet':
            scatter(MAGNET_T, rng.randint(1, 2), rng.random() < 0.6)
        elif f == 'hidden':
            pool = [p for p in cells(True) if 1 <= g[p[1]][p[0]] <= 7]
            rng.shuffle(pool)
            for (c, r) in pool[:max(3, int(len(pool) * (0.25 + 0.25 * d)))]:
                put(c, r, HIDDEN_T)
        elif f == 'regen':
            scatter(REGEN_T, rng.randint(1, 2), True)
        elif f == 'gen':
            scatter(GEN_T, 1 if index < 30 else rng.randint(1, 2), True)
    if index >= 39:                               # stages 40-50: snipers too, in place of plain bricks
        own = random.Random(index * 31 + attempt)             # its own dice, so the rest of the stage is as before
        pool = sorted((p for p in cells(True) if 1 <= g[p[1]][p[0]] <= 9), key=lambda p: -p[1])
        low, rest = pool[:6], pool[6:]
        own.shuffle(low)
        own.shuffle(rest)
        for (c, r) in low[:1] + rest[:1 if index < 45 else 2]:
            put(c, r, SNIPER_T)
    return g


def heavy_bombs(g, count, seed):
    """Turns `count` of a level's TNT bricks into heavy bombs."""
    rng = random.Random(seed)
    tnt = [(c, r) for r in range(ROWS) for c in range(COLS) if g[r][c] == TNT_T]
    if not tnt:
        tnt = [(c, r) for r in range(ROWS) for c in range(COLS) if 1 <= g[r][c] <= 7]
    for (c, r) in rng.sample(tnt, min(count, len(tnt))):
        g[r][c] = BOMB_T


def generated_levels(first, count):
    names, out = set(), []
    rng = random.Random(4242)
    for index in range(first, first + count):
        for attempt in range(200):
            g = generate_level(index, attempt)
            if validate(g) is None and sum(1 for row in g for v in row if v and v not in FIXED) >= 30:
                break
        else:
            sys.exit('levels: could not generate stage %d' % (index + 1))
        while True:
            name = rng.choice(ADJECTIVES) + ' ' + rng.choice(NOUNS)
            if name not in names and len(name) <= 16:
                names.add(name)
                break
        if index >= 29:                           # heavy bombs from stage 30
            heavy_bombs(g, 1 if index < 44 else 2, 900 + index)
        out.append((name, g))
    return out


# ---------------------------------------------------------------- campaign
# Seven worlds of five levels, each built around one family of blocks. Every
# world also carries some of the first one's set: silver, steel, gold, TNT, hidden.
WORLD_LEVELS = 5
WORLDS = ['GOLD STANDARD', 'MIRRORS', 'HEAVY RAIN', 'CYBERPUNK', 'MAGNETS', 'HITMAN', 'HARD MODE']
W_GOLD, W_MIRRORS, W_RAIN, W_CYBER, W_MAGNETS, W_HITMAN, W_HARD = range(7)


def campaign_level(world, n, attempt):
    rng = random.Random(world * 1009 + n * 97 + attempt * 104729 + 5)
    d = n / (WORLD_LEVELS - 1.0)
    hard = world == W_HARD
    if world == W_RAIN:
        return rain_level(n, rng)
    share = 1.0 if world == 0 else (0.7 if hard else 0.45)      # how much of the gold standard set
    h = min(10, 6 + n + (1 if hard else 0))
    kind = SHAPES[(world * 5 + n * 3 + attempt) % len(SHAPES)]
    k, mode = rng.randint(0, 9), rng.randint(0, 4)
    g = [[0] * COLS for _ in range(ROWS)]

    def put(c, r, v):
        g[r][c] = v
        g[r][COLS - 1 - c] = {MIRROR_F: MIRROR_B, MIRROR_B: MIRROR_F}.get(v, v)

    for r in range(1, h + 1):
        for c in range(HALF):
            if shape(kind, c, r, h, k):
                v = colour(mode, c, r, k)
                roll = rng.random()
                if roll < (0.03 + 0.12 * d) * share:
                    v = 9
                elif roll < (0.03 + 0.12 * d) * share + (0.08 + 0.24 * d) * share:
                    v = 8
                put(c, r, v)

    def cells(filled, plain=False):
        out = [(c, r) for r in range(1, h + 2) for c in range(HALF) if bool(g[r][c]) == filled and r < ROWS - 2]
        if plain:
            out = [p for p in out if 1 <= g[p[1]][p[0]] <= 9]
        rng.shuffle(out)
        return out

    def scatter(v, count, where):
        """where: 'brick' replaces plain bricks, 'gap' fills holes, 'any' prefers holes."""
        pool = cells(True, True) if where == 'brick' else cells(False)
        if where == 'any':
            pool += cells(True, True)
        for (c, r) in pool[:count]:
            put(c, r, v)

    pick = lambda table: table[n]
    # the gold standard set
    scatter(TNT_T, pick([1, 2, 3, 3, 4]) if world == 0 else pick([1, 1, 1, 2, 2]), 'brick')
    scatter(GOLD_T, pick([0, 1, 2, 2, 3]) if world == 0 else pick([0, 0, 1, 1, 1]), 'any' if rng.random() < 0.5 else 'brick')
    frac = pick([0, 0.10, 0.18, 0.26, 0.34]) if world == 0 else pick([0, 0, 0.05, 0.08, 0.12])
    pool = [p for p in cells(True, True) if g[p[1]][p[0]] <= 7]
    for (c, r) in pool[:int(len(pool) * frac)]:
        put(c, r, HIDDEN_T)

    if world == W_MIRRORS or hard:                # mirrors: from a few to a hall of them
        # never in the bottom layer of the wall or below it: the ball must get in first
        bottom = max(r for r in range(ROWS) if any(g[r]))
        pool = [p for p in cells(False) if 2 <= p[1] < bottom] + [p for p in cells(True, True) if p[1] < bottom]
        for (c, r) in pool[:pick([2, 4, 7, 11, 16]) if world == W_MIRRORS else 1 + n // 2]:
            put(c, r, rng.choice([MIRROR_F, MIRROR_B]))
    if world == W_CYBER or hard:                  # regenerators, shield generators, portals
        scatter(REGEN_T, pick([1, 1, 2, 2, 3]) if world == W_CYBER else 1, 'brick')
        scatter(GEN_T, pick([0, 1, 1, 2, 2]) if world == W_CYBER else (1 if n >= 2 else 0), 'brick')
        if world == W_CYBER or n >= 1:
            scatter(PORTAL_A, 1, 'gap')
        if (world == W_CYBER and n >= 3) or (hard and n >= 4):
            scatter(PORTAL_B, 1, 'gap')
    if world == W_MAGNETS or hard:                # magnets
        scatter(MAGNET_T, pick([1, 2, 3, 4, 6]) if world == W_MAGNETS else 1 + n // 2, 'any' if rng.random() < 0.5 else 'brick')
    if world == W_HITMAN or hard:                 # snipers and powder
        count = pick([1, 1, 2, 3, 4]) if world == W_HITMAN else 1 + n // 2
        low = sorted(cells(True, True), key=lambda p: -p[1])[:6]       # the first one sits low, with a clear view
        rng.shuffle(low)
        for (c, r) in low[:1]:
            put(c, r, SNIPER_T)
        scatter(SNIPER_T, count - 1, 'brick')
        if world == W_HITMAN:
            scatter(TNT_T, pick([1, 2, 3, 4, 5]), 'brick')
    return g


RAIN_SPIRAL = ("#############.",
               "#ooooooooooo#.",
               "#ooooooooooo#.",
               "#oo#######oo#.",
               "#oo#ooooo#oo#.",
               "#oo#ooooo#oo#.",
               "#oo####oo#oo#.",
               "#oooooooo#oo#.",
               "#oooooooo#oo..",
               "##########oo..")


def rain_level(n, rng):
    """Heavy rain: three balls, capsules pouring down, and a different shape
    of gold on every level for the balls to get caught in."""
    g = [[0] * COLS for _ in range(ROWS)]
    k = rng.randint(0, 6)

    def brick(c, r):                              # cool colours: nothing that reads as gold
        return 8 if rng.random() < 0.04 + 0.03 * n else (4, 5, 6, 7, 1)[(r // 2 + c // 2 + k) % 5]

    def fill(rows, cols=range(COLS)):
        for r in rows:
            for c in cols:
                g[r][c] = brick(c, r)

    if n == 0:                                    # no gold at all
        fill(range(1, 9))
    elif n == 1:                                  # two gold lines, two exits in each
        fill(range(1, 8))
        for c in range(COLS):
            g[8][c] = 0 if c in (3, 10) else GOLD_T
            if c not in (1, 12):
                g[3][c] = GOLD_T
    elif n == 2:                                  # a spiral
        for r, line in enumerate(RAIN_SPIRAL):
            for c, ch in enumerate(line):
                g[r + 1][c] = GOLD_T if ch == '#' else (brick(c, r + 1) if ch == 'o' else 0)
    elif n == 3:                                  # a comb: a gold line with two ways in, gold teeth standing on it
        fill(range(1, 9))
        for c in range(COLS):
            g[9][c] = 0 if c in (4, 9) else GOLD_T
        for r in range(2, 9):
            for c in (0, 3, 6, 7, 10, 13):
                g[r][c] = GOLD_T
    else:                                         # a chessboard: gold on every other square of every other row
        fill(range(1, 10))
        for i, r in enumerate(range(1, 10, 2)):
            for c in range(i & 1, COLS, 2):
                g[r][c] = GOLD_T
    free = [(c, r) for r in range(ROWS) for c in range(COLS) if g[r][c] and g[r][c] != GOLD_T]
    for (c, r) in rng.sample(free, 2 + n // 2):
        g[r][c] = TNT_T
    return g


def campaign_levels():
    out = []
    for world, name in enumerate(WORLDS):
        for n in range(WORLD_LEVELS):
            for attempt in range(300):
                g = campaign_level(world, n, attempt)
                if validate(g) is None and sum(1 for row in g for v in row if v and v not in FIXED) >= 30:
                    break
            else:
                sys.exit('levels: could not build %s %d' % (name, n + 1))
            # heavy bombs: a couple late in gold standard, heavy rain and hard mode, plenty in hitman
            bombs = {0: [0, 0, 1, 1, 2], 2: [1, 1, 1, 2, 2], 5: [1, 2, 2, 3, 3], 6: [1, 1, 2, 2, 2]}.get(world)
            if bombs and bombs[n]:
                heavy_bombs(g, bombs[n], 700 + world * 10 + n)
            out.append((name, g))
    return out


# --------------------------------------------------------------------- main
def main():
    levels_path, out_dir = sys.argv[1], sys.argv[2]
    levels = load_levels(levels_path)
    levels += generated_levels(len(levels), TOTAL_LEVELS - len(levels))
    levels += campaign_levels()
    c, h = [], []
    defs = {}

    # ---- background tiles
    bg = TileSet()
    for code in range(32, 96):
        bg.add(font_tile(chr(code)))
    for name, style in (('BRICK', 'normal'), ('SILVER', 'silver0'), ('SILVER_1', 'silver1'),
                        ('STEEL', 'steel0'), ('STEEL_1', 'steel1'), ('STEEL_2', 'steel2'),
                        ('GOLD', 'gold'), ('TNT', 'tnt'), ('PORTAL_A', 'portal_a'), ('PORTAL_B', 'portal_b'),
                        ('REGEN', 'regen'), ('GEN', 'gen'), ('MIRROR_F', 'mirror_f'), ('MIRROR_B', 'mirror_b'),
                        ('MAGNET', 'magnet'), ('HIDDEN', 'hidden'), ('SNIPER', 'sniper'), ('BOMB', 'bomb'), ('OVER_SHIELD', 'over_shield'),
                        ('OVER_ARMOUR', 'over_armour')):
        bg.add_canvas('T_' + name, brick(style))
    for name, kind in (('WALL_V', 'v'), ('WALL_VJ', 'vj'), ('WALL_H', 'h'), ('WALL_HJ', 'hj'), ('WALL_C', 'c')):
        bg.add_canvas('T_' + name, wall_tile(kind))
    panel = canvas(8, 8, 1)
    bg.add_canvas('T_PANEL', panel)
    line = canvas(8, 8, 1)
    for x in range(8):
        line[3][x] = 4
        line[4][x] = 3
    bg.add_canvas('T_PANEL_LINE', line)
    for k in range(9):
        bar = canvas(8, 8)
        for y in range(2, 6):
            for x in range(8):
                bar[y][x] = 14 if x < k else 15
        idx = bg.add(bar)
        if k == 0:
            bg.names['T_BAR'] = idx
    for k in range(2):
        sh = canvas(8, 8)
        for x in range(8):
            sh[3][x] = 4
            sh[4][x] = 6 if (x + k * 2) % 4 < 2 else 5
            sh[5][x] = 3
        idx = bg.add(sh)
        if k == 0:
            bg.names['T_SHIELD'] = idx
    for n in range(6):
        idx = bg.add_canvas(None, pattern(n))
        if n == 0:
            bg.names['T_PATTERN'] = idx[0]
    slot_map = bg.add_canvas(None, icons.slot_machine(), dedupe=True)
    bg.names['T_REEL'] = bg.add_canvas(None, icons.reel_strip())[0]
    logo_map = bg.add_canvas(None, logo(), dedupe=True)
    if len(bg.tiles) > 1024:
        sys.exit('too many background tiles')
    c.append(bg.emit('gfx_bg_tiles'))
    c.append(c_array('u16', 'gfx_logo_map', logo_map))
    c.append(c_array('u16', 'gfx_slot_map', slot_map))
    c.append(c_array('u16', 'gfx_slot_pal', [rgb(v) for v in icons.SLOT_PAL], '0x%04X'))
    defs['SLOT_W'], defs['SLOT_H'] = icons.SLOT_W // 8, icons.SLOT_H // 8
    defs.update(bg.names)
    defs['NUM_PATTERNS'] = 6
    defs['LOGO_W'], defs['LOGO_H'] = 30, 6

    # ---- background palettes
    pal = [[(0, 0, 0)] * 16 for _ in range(16)]
    pal[0][1], pal[0][2], pal[0][3], pal[0][4] = (14, 16, 34), (22, 26, 50), (70, 80, 130), (6, 6, 16)
    pal[0][14], pal[0][15] = (248, 248, 248), (20, 20, 44)
    bank_bases = BRICK_COLOURS + [SILVER, STEEL, GOLD, TNT]
    for i, base in enumerate(bank_bases):
        pal[1 + i][1:14] = ramp(base)
        pal[1 + i][14] = mix(base, WHITE, 0.30)
        pal[1 + i][15] = mul(base, 0.25)
    pal[11][1] = (36, 16, 16)
    pal[12][1:6] = [(18, 20, 36), (52, 58, 88), (92, 100, 140), (140, 150, 190), (206, 214, 240)]
    pal[12][14], pal[12][15] = (140, 150, 190), (18, 20, 36)
    pal[13][1:5] = tint(LEVEL_HUES[0])
    # bank 14 is shared: the logo on the title screen, special blocks in play
    logo_pal = [(0, 0, 0)] * 16
    for k, v in LOGO_PAL.items():
        logo_pal[k] = v
    logo_pal[14], logo_pal[15] = (255, 232, 130), (60, 20, 40)
    pal[14][1:14] = [(16, 16, 28), (140, 24, 32), (224, 48, 56), (255, 150, 140), (24, 48, 150), (56, 104, 236),
                     (150, 190, 255), (240, 244, 255), (44, 52, 76), (92, 106, 136), (170, 184, 212),
                     (80, 230, 255), (230, 236, 255)]
    pal[14][14], pal[14][15] = (150, 236, 255), (16, 40, 60)
    c.append(c_array('u16', 'gfx_logo_pal', [rgb(v) for v in logo_pal], '0x%04X'))
    c.append(c_array('u16', 'gfx_special_pal', [rgb(v) for v in pal[14]], '0x%04X'))
    for i in range(1, 14):
        pal[15][i] = (255, 255, 255)
    pal[15][1] = (190, 196, 220)
    pal[15][14], pal[15][15] = (255, 255, 255), (120, 120, 140)
    c.append(c_array('u16', 'gfx_bg_pal', [rgb(v) for bank in pal for v in bank], '0x%04X'))
    c.append(c_array('u16', 'gfx_level_tint', [rgb(v) for hue in LEVEL_HUES for v in tint(hue)], '0x%04X'))
    defs.update(PAL_TEXT=0, PAL_BRICK=1, PAL_SILVER=8, PAL_STEEL=9, PAL_GOLD=10, PAL_TNT=11,
                PAL_WALL=12, PAL_PATTERN=13, PAL_LOGO=14, PAL_SPECIAL=14, PAL_FLASH=15)
    defs['SHIELD_COLOUR_A'] = rgb((80, 230, 255))
    defs['SHIELD_COLOUR_B'] = rgb((230, 250, 255))
    defs['SHIELD_RANGE'] = SHIELD_RANGE
    defs['TNT_COLOUR_A'] = rgb(TNT)
    defs['TNT_COLOUR_B'] = rgb((255, 96, 24))

    # ---- sprite tiles
    ob = TileSet()
    ob.add(canvas(8, 8))
    # the paddle is assembled from an end cap (mirrored for the other end), a plain
    # middle that can overlap itself, and a light for the centre
    full = paddle(64, plain=True)
    ob.add_canvas('O_PAD_CAP', [row[0:8] for row in full])
    ob.add_canvas('O_PAD_MID', [row[16:48] for row in full])
    light = canvas(8, 8)
    for x in range(1, 7):
        light[3][x], light[4][x] = (14, 9) if 2 <= x <= 5 else (13, 8)
    light[2][3] = light[2][4] = 13
    ob.add_canvas('O_PAD_LIGHT', light)
    # a laser turret for each end of the paddle
    gun = [[0, 0, 1, 1, 1, 1, 0, 0],
           [0, 1, 14, 9, 9, 8, 1, 0],
           [0, 1, 9, 8, 8, 7, 1, 0],
           [0, 1, 5, 4, 3, 2, 1, 0],
           [0, 1, 5, 4, 3, 2, 1, 0],
           [1, 1, 9, 8, 8, 7, 1, 1],
           [1, 5, 4, 4, 3, 3, 2, 1],
           [1, 1, 1, 1, 1, 1, 1, 1]]
    ob.add_canvas('O_GUN', gun)
    for n, (rx, ry) in enumerate(((3, 3), (4, 2), (2, 4))):       # round, flat, tall
        idx = ob.add_canvas(None, ball_art(rx, ry))
        if n == 0:
            ob.names['O_BALL'] = idx[0]
    shot = canvas(8, 8)
    for y, v in enumerate([3, 3, 2, 2, 1, 1, 1]):
        shot[y][3] = shot[y][4] = v
        if 1 <= y <= 5:
            shot[y][2] = shot[y][5] = 1          # a red glow either side of the bolt
    ob.add_canvas('O_SHOT', shot)
    bullet = ["........", "..1221..", ".123321.", ".233332.", ".233332.", ".123321.", "..1221..", "........"]
    ob.add_canvas('O_BULLET', [[int(ch) if ch != '.' else 0 for ch in row] for row in bullet])     # a sniper's shot
    # the flash where a ball strikes something: three 16x16 frames, shot palette (1 red, 2 yellow, 3 white)
    for f, (r0, r1, core) in enumerate(((0, 4, 3), (2, 6, 2), (5, 7.6, 0))):
        cv = canvas(16, 16)
        for y in range(16):
            for x in range(16):
                dx, dy = x - 7.5, y - 7.5
                d = math.hypot(dx, dy)
                a = math.atan2(dy, dx) / (math.pi / 4)
                on_ray = abs(a - round(a)) * d < (1.1 if round(a) % 2 == 0 else 0.75)
                if d < core:
                    cv[y][x] = 3 if d < core - 1 else 2
                elif r0 <= d <= r1 and on_ray:
                    cv[y][x] = (3 if d < (r0 + r1) / 2 else 2) if f < 2 else (2 if (x + y) & 1 else 1)
        idx = ob.add_canvas(None, cv)
        if f == 0:
            ob.names['O_IMPACT'] = idx[0]
    for i, (name, _) in enumerate(CAPSULES):
        idx = ob.add_canvas(None, capsule(name))
        if i == 0:
            ob.names['O_CAPSULE'] = idx[0]
    ob.add_canvas('O_MYSTERY', capsule('MYSTERY'))
    # magnet waves: arcs that fade with distance (three strengths), for the
    # sides (8x8, mirrored for the right) and for above and below (16x8)
    side = [5, 4, 3, 3, 3, 3, 4, 5]
    over = [5, 4, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 4, 5]
    for name, wave_w, shape in (('O_WAVE', 8, 'side'), ('O_WAVE_UP', 16, 'up'), ('O_WAVE_DOWN', 16, 'down')):
        for n, strength in enumerate(('full', 'thin', 'dots')):
            cv = canvas(wave_w, 8)
            for i, v in enumerate(side if shape == 'side' else over):
                if strength == 'dots' and i % 2:
                    continue
                x, y = (v, i) if shape == 'side' else (i, v if shape == 'up' else 7 - v)
                cv[y][x] = n + 1
                if strength == 'full':
                    if shape == 'side':
                        cv[y][x + 1] = 2
                    else:
                        cv[y + (1 if shape == 'up' else -1)][x] = 2
            idx = ob.add_canvas(None, cv)
            if n == 0:
                ob.names[name] = idx[0]
    for size in (3, 2, 1):
        for col in range(1, 16):
            p = canvas(8, 8)
            for y in range(size):
                for x in range(size):
                    p[y][x] = col
            idx = ob.add(p)
            if size == 3 and col == 1:
                ob.names['O_PARTICLE'] = idx
    # railgun beam: a 32x32 sprite with a rainbow band along its middle; the game
    # turns it to the beam's angle and lays copies end to end
    cv = canvas(32, 32)
    for x in range(32):
        spark = (x * 7) % 11 < 2
        for i, col in enumerate((1, 2, 3, 11, 11, 5, 6, 7)):
            cv[12 + i][x] = 11 if spark and i in (1, 2, 5, 6) else col
        if x & 1:
            cv[11][x] = 1
            cv[20][x] = 7
    ob.add_canvas('O_BEAM', cv)
    for size, name in ((64, 'O_BLAST'), (32, 'O_BLAST_SMALL')):       # explosions: six frames each, fire palette
        for f in range(BLAST_FRAMES):
            idx = ob.add_canvas(None, blast_frame(size, f))
            if f == 0:
                ob.names[name] = idx[0]
    for n, fn in enumerate(icons.MUTATOR_ICONS):                  # 32x32 each: 16 tiles in a row
        idx = ob.add_canvas(None, icons.mutator_icon(fn))
        if n == 0:
            ob.names['O_MUTATOR'] = idx[0]
    c.append(ob.emit('gfx_obj_tiles'))
    defs.update(ob.names)

    # ---- sprite palettes
    op = [[(0, 0, 0)] * 16 for _ in range(16)]
    body = [(20, 22, 40), (70, 78, 110), (120, 130, 165), (170, 180, 210), (228, 234, 250)]
    caps = [[(0, 104, 160), (24, 188, 232), (160, 242, 255)],
            [(20, 120, 44), (64, 212, 84), (184, 255, 172)],
            [(150, 22, 32), (240, 62, 62), (255, 176, 156)]]
    for i in range(3):
        op[i][1:6] = body
        op[i][6], op[i][10], op[i][11] = (200, 208, 232), (95, 104, 138), (145, 155, 188)
        op[i][7:10] = caps[i]
        op[i][12], op[i][13] = mix(caps[i][0], caps[i][1], 0.5), mix(caps[i][1], caps[i][2], 0.5)
        op[i][14] = mix(caps[i][2], WHITE, 0.6)
    balls = [[(104, 116, 150), (188, 198, 222), (226, 232, 246), (246, 248, 255), (255, 255, 255)],
             [(164, 32, 12), (240, 92, 20), (255, 160, 40), (255, 222, 92), (255, 250, 204)],
             [(112, 20, 124), (204, 52, 204), (240, 112, 240), (250, 184, 250), (255, 236, 255)]]
    for i in range(3):
        op[3 + i][2:7] = balls[i]
        op[3 + i][1] = mul(balls[i][0], 0.6)
        op[3 + i][7], op[3 + i][8] = mix(balls[i][0], balls[i][1], 0.5), mix(balls[i][1], balls[i][2], 0.5)
        op[3 + i][9] = mix(balls[i][0], (120, 150, 255), 0.45)
    for i, base in enumerate(CAPSULE_BASES):
        op[6 + i][1:7] = [mul(base, 0.25), mul(base, 0.50), mul(base, 0.72), base, mix(base, WHITE, 0.5), WHITE]
        op[6 + i][7:10] = [mul(base, 0.60), mix(base, WHITE, 0.25), mul(base, 0.36)]
        op[6 + i][10], op[6 + i][12], op[6 + i][13] = (255, 224, 80), (140, 230, 255), (240, 60, 70)
        op[6 + i][14], op[6 + i][15] = (176, 184, 206), (20, 18, 36)
    op[13][1:4] = [(255, 80, 60), (255, 222, 120), (255, 255, 255)]
    op[12][1:16] = PARTICLE_PAL
    op[14][1:4] = [(255, 190, 245), (240, 120, 250), (176, 96, 228)]
    op[15] = list(icons.ICON_PAL)
    c.append(c_array('u16', 'gfx_obj_pal', [rgb(v) for bank in op for v in bank], '0x%04X'))
    c.append(c_array('u8', 'capsule_pal', [6 + cls for _, cls in CAPSULES]))
    c.append(c_array('u16', 'capsule_glow', [rgb(mul(b, 0.25)) for b in CAPSULE_BASES] +
                     [rgb(mix(b, WHITE, 0.80)) for b in CAPSULE_BASES], '0x%04X'))
    defs.update(OP_PADDLE=0, OP_BALL=3, OP_CAPSULE=6, OP_MYSTERY=11, OP_SHOT=13, OP_PARTICLE=12, OP_WAVE=14, OP_ICON=15)
    defs['NUM_CAPSULE_PALS'] = len(CAPSULE_BASES)
    for i, (name, _) in enumerate(CAPSULES):
        defs['CAP_' + name] = i
    defs['NUM_CAPSULES'] = len(CAPSULES)
    defs['NUM_GOOD_CAPSULES'] = sum(1 for _, cls in CAPSULES if cls < 3)

    # ---- levels
    defs['NUM_LEVELS'] = len(levels)
    defs['NUM_CLASSIC'] = TOTAL_LEVELS
    defs['NUM_CAMPAIGN'] = len(levels) - TOTAL_LEVELS
    defs['WORLD_LEVELS'] = WORLD_LEVELS
    defs['W_RAIN'] = W_RAIN
    c.append(c_array('u8', 'level_bricks', [v for _, rows in levels for row in rows for v in row], '%2d', COLS))
    c.append('const char *const level_names[%d] = {\n%s\n};\n' %
             (len(levels), '\n'.join('    "%s",' % name for name, _ in levels)))

    # ---- tables
    # paddle bounce: 33 directions from far left to far right, never fully vertical
    dx, dy = [], []
    for i in range(33):
        t = (i - 16) / 16.0
        a = math.radians((8 + abs(t) * 54) * (1 if t >= 0 else -1))
        dx.append(round(math.sin(a) * 256))
        dy.append(-round(math.cos(a) * 256))
    c.append(c_array('s16', 'paddle_dx', dx))
    c.append(c_array('s16', 'paddle_dy', dy))
    # PSG frequency register per semitone: index 1 = MIDI note 36 (C2)
    notes = [0] + [2048 - round(131072 / (440.0 * 2 ** ((m - 69) / 12.0))) for m in range(36, 109)]
    c.append(c_array('u16', 'note_reg', notes))
    defs['NOTE_BASE'] = 35

    h.append('/* generated by tools/gen.py - do not edit */\n#ifndef GEN_H\n#define GEN_H\n#include "gba.h"\n')
    for k in sorted(defs):
        h.append('#define %s %d' % (k, defs[k]))
    h.append('#define NUM_BG_TILES %d\n#define NUM_OBJ_TILES %d' % (len(bg.tiles), len(ob.tiles)))
    h.append('''
extern const u32 gfx_bg_tiles[NUM_BG_TILES * 8];
extern const u32 gfx_obj_tiles[NUM_OBJ_TILES * 8];
extern const u16 gfx_bg_pal[256];
extern const u16 gfx_obj_pal[256];
extern const u16 gfx_logo_map[LOGO_W * LOGO_H];
extern const u16 gfx_level_tint[%d];
extern const u8 capsule_pal[NUM_CAPSULES];
extern const u16 capsule_glow[NUM_CAPSULE_PALS * 2];
extern const u16 gfx_logo_pal[16];
extern const u16 gfx_slot_map[SLOT_W * SLOT_H];
extern const u16 gfx_slot_pal[16];
extern const u16 gfx_special_pal[16];
extern const u8 level_bricks[NUM_LEVELS * %d];
extern const char *const level_names[NUM_LEVELS];
extern const s16 paddle_dx[33];
extern const s16 paddle_dy[33];
extern const u16 note_reg[%d];
#endif''' % (len(LEVEL_HUES) * 4, COLS * ROWS, len(notes)))
    open(out_dir + '/gen.c', 'w').write('/* generated by tools/gen.py - do not edit */\n#include "gen.h"\n\n' + '\n'.join(c))
    open(out_dir + '/gen.h', 'w').write('\n'.join(h) + '\n')
    print('gen: %d bg tiles, %d obj tiles, %d levels' % (len(bg.tiles), len(ob.tiles), len(levels)))


if __name__ == '__main__':
    main()
