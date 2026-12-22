#!/usr/bin/env python3
"""Mutator icons (32x32 sprites) and the slot machine they spin in.

Drawn with a few primitives so they stay editable as code. Imported by gen.py;
run directly to write a preview image:

    icons.py preview.ppm
"""
import math
import sys

# One sprite palette shared by every icon (index 0 is transparent).
ICON_PAL = [
    (0, 0, 0),
    (24, 20, 40),        # 1  outline
    (255, 255, 255),     # 2  white
    (200, 206, 224),     # 3  light grey
    (138, 146, 172),     # 4  grey
    (78, 84, 112),       # 5  dark grey
    (236, 56, 64),       # 6  red
    (150, 24, 44),       # 7  dark red
    (250, 140, 36),      # 8  orange
    (255, 220, 60),      # 9  yellow
    (72, 208, 88),       # 10 green
    (28, 128, 72),       # 11 dark green
    (80, 216, 240),      # 12 cyan
    (60, 110, 236),      # 13 blue
    (168, 84, 232),      # 14 purple
    (34, 52, 130),       # 15 navy
]
OUT, WHITE, LGREY, GREY, DGREY, RED, DRED, ORANGE, YELLOW, GREEN, DGREEN, CYAN, BLUE, PURPLE, NAVY = range(1, 16)

FONT3 = ["####.", "....#", "....#", ".###.", "....#", "....#", "####."]
FONTX = ["#...#", ".#.#.", "..#..", ".#.#.", "#...#"]
FONTQ = [".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."]


class Icon:
    def __init__(self, w=32, h=32):
        self.w, self.h = w, h
        self.px = [[0] * w for _ in range(h)]

    def dot(self, x, y, c):
        x, y = int(round(x)), int(round(y))
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.dot(x, y, c)

    def disc(self, cx, cy, r, c):
        for y in range(int(cy - r - 1), int(cy + r + 2)):
            for x in range(int(cx - r - 1), int(cx + r + 2)):
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r + 0.3:
                    self.dot(x, y, c)

    def line(self, x0, y0, x1, y1, c, w=1):
        steps = int(max(abs(x1 - x0), abs(y1 - y0)) * 2) + 1
        for i in range(steps + 1):
            t = i / steps
            x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
            if w <= 1:
                self.dot(x, y, c)
            else:
                self.disc(x, y, (w - 1) / 2.0, c)

    def arc(self, cx, cy, r, a0, a1, c, w=1):
        steps = int(abs(a1 - a0) * r / 20) + 4
        for i in range(steps):
            p0 = math.radians(a0 + (a1 - a0) * i / steps)
            p1 = math.radians(a0 + (a1 - a0) * (i + 1) / steps)
            self.line(cx + r * math.cos(p0), cy + r * math.sin(p0), cx + r * math.cos(p1), cy + r * math.sin(p1), c, w)

    def poly(self, pts, c):
        ys = [p[1] for p in pts]
        for y in range(int(min(ys)), int(max(ys)) + 1):
            xs = []
            for i in range(len(pts)):
                (xa, ya), (xb, yb) = pts[i], pts[(i + 1) % len(pts)]
                if (ya <= y + 0.5 < yb) or (yb <= y + 0.5 < ya):
                    xs.append(xa + (y + 0.5 - ya) * (xb - xa) / (yb - ya))
            xs.sort()
            for i in range(0, len(xs) - 1, 2):
                for x in range(int(round(xs[i])), int(round(xs[i + 1])) + 1):
                    self.dot(x, y, c)

    def glyph(self, rows, x, y, c, scale=1):
        for j, row in enumerate(rows):
            for i, ch in enumerate(row):
                if ch == '#':
                    self.rect(x + i * scale, y + j * scale, x + i * scale + scale - 1, y + j * scale + scale - 1, c)

    def arrow(self, x0, y0, x1, y1, c, w=3, head=5):
        a = math.atan2(y1 - y0, x1 - x0)
        bx, by = x1 - math.cos(a) * head, y1 - math.sin(a) * head
        self.line(x0, y0, bx, by, c, w)
        nx, ny = -math.sin(a) * head * 0.8, math.cos(a) * head * 0.8
        self.poly([(x1, y1), (bx + nx, by + ny), (bx - nx, by - ny)], c)

    # ---- little pictures reused across icons
    def ball(self, cx, cy, r=4):
        self.disc(cx, cy, r, LGREY)
        self.disc(cx + r * 0.25, cy + r * 0.3, r * 0.62, GREY)
        self.disc(cx - r * 0.15, cy - r * 0.15, r * 0.7, LGREY)
        self.disc(cx - r * 0.3, cy - r * 0.3, r * 0.42, WHITE)

    def brick(self, x, y, w, h, light, dark):
        self.rect(x, y, x + w - 1, y + h - 1, light)
        self.rect(x, y + h - 2, x + w - 1, y + h - 1, dark)
        self.rect(x + w - 2, y, x + w - 1, y + h - 1, dark)
        self.rect(x + 1, y + 1, x + w - 4, y + 1, WHITE)
        self.dot(x + 1, y + 2, WHITE)

    def paddle(self, x, y, w, cap=CYAN):
        self.rect(x, y, x + w - 1, y + 5, GREY)
        self.rect(x, y + 1, x + w - 1, y + 1, WHITE)
        self.rect(x, y + 2, x + w - 1, y + 2, LGREY)
        self.rect(x, y + 5, x + w - 1, y + 5, DGREY)
        for cx in (x, x + w - 4):
            self.rect(cx, y, cx + 3, y + 5, cap)
            self.rect(cx, y + 1, cx + 3, y + 1, WHITE)
            self.rect(cx, y + 5, cx + 3, y + 5, BLUE if cap == CYAN else DRED)

    def capsule(self, x, y, w, light, dark, h=9):
        r = h // 2
        self.rect(x + r, y, x + w - 1 - r, y + h - 1, light)
        self.disc(x + r, y + r, r, light)
        self.disc(x + w - 1 - r, y + r, r, light)
        self.rect(x + r, y + h - 3, x + w - 1 - r, y + h - 1, dark)
        self.rect(x + r, y + 1, x + w - 2 - r, y + 1, WHITE)

    def outline(self):
        src = [row[:] for row in self.px]
        for y in range(self.h):
            for x in range(self.w):
                if src[y][x]:
                    continue
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < self.w and 0 <= ny < self.h and src[ny][nx] not in (0, OUT):
                        self.px[y][x] = OUT
                        break
        return self.px


# ------------------------------------------------------------------- icons
def i_moving(i):
    i.brick(9, 6, 14, 8, RED, DRED)
    i.brick(9, 18, 14, 8, CYAN, BLUE)
    i.arrow(24, 10, 30, 10, YELLOW, 3, 4)
    i.arrow(8, 22, 2, 22, YELLOW, 3, 4)
    i.line(3, 10, 6, 10, ORANGE, 2)
    i.line(26, 22, 29, 22, ORANGE, 2)


def i_wind(i):
    for y, x1, r, c in ((8, 20, 4, CYAN), (16, 25, 4, WHITE), (24, 17, 3, CYAN)):
        i.line(3, y, x1, y, c, 3)
        i.arc(x1, y - r, r, 90, -150, c, 3)
    i.line(5, 12, 10, 12, LGREY, 1)
    i.line(8, 20, 14, 20, LGREY, 1)


def i_flip(i):
    i.arrow(10, 27, 10, 4, CYAN, 5, 8)
    i.arrow(22, 5, 22, 28, ORANGE, 5, 8)
    i.line(9, 26, 9, 12, WHITE, 1)
    i.line(21, 6, 21, 19, YELLOW, 1)


def i_nowalls(i):
    for k in range(0, 24, 6):
        i.rect(4 + k, 5, 6 + k, 6, GREY)
        i.rect(4 + k, 25, 6 + k, 26, GREY)
        i.rect(4, 5 + k, 5, 7 + k, GREY)
        i.rect(26, 5 + k, 27, 7 + k, GREY)
    i.rect(26, 25, 27, 26, GREY)
    i.line(8, 16, 14, 16, LGREY, 1)
    i.ball(18, 16, 4)
    i.arrow(22, 16, 31, 16, YELLOW, 3, 5)
    i.arrow(0, 16, 7, 16, YELLOW, 3, 4)


def i_regrow(i):
    i.brick(7, 20, 18, 9, GREEN, DGREEN)
    i.line(16, 20, 16, 11, DGREEN, 3)
    i.poly([(16, 12), (9, 9), (7, 3), (13, 5)], GREEN)
    i.poly([(16, 10), (23, 8), (26, 2), (19, 4)], GREEN)
    i.line(15, 11, 10, 6, WHITE, 1)
    i.line(17, 9, 23, 5, WHITE, 1)


def i_armour(i):
    i.poly([(16, 2), (28, 6), (28, 16), (16, 30), (4, 16), (4, 6)], BLUE)
    i.poly([(16, 2), (16, 30), (4, 16), (4, 6)], CYAN)
    i.poly([(16, 5), (25, 8), (25, 15), (16, 26)], NAVY)
    i.poly([(16, 5), (16, 26), (7, 15), (7, 8)], BLUE)
    i.rect(14, 9, 17, 20, WHITE)
    i.rect(10, 13, 21, 16, WHITE)


def i_fragile(i):
    i.brick(3, 9, 26, 14, CYAN, BLUE)
    for a, b in (((16, 9), (13, 14)), ((13, 14), (18, 17)), ((18, 17), (14, 22)), ((13, 14), (7, 16)),
                 ((18, 17), (24, 15)), ((24, 15), (27, 18))):
        i.line(a[0], a[1], b[0], b[1], NAVY, 2)
    i.poly([(5, 27), (9, 25), (10, 29)], CYAN)
    i.poly([(21, 26), (26, 27), (23, 30)], CYAN)
    i.poly([(24, 3), (28, 5), (25, 7)], WHITE)


def i_inertia(i):
    i.paddle(14, 20, 16)
    for y, x0 in ((20, 2), (23, 6), (26, 3)):
        i.line(x0, y, 11, y, LGREY, 2)
    i.disc(22, 10, 6, DGREY)
    i.disc(21, 9, 4, GREY)
    i.rect(19, 2, 25, 3, DGREY)
    i.rect(21, 3, 23, 5, DGREY)
    i.dot(20, 8, WHITE)
    i.dot(21, 7, WHITE)


def i_elastic(i):
    i.paddle(9, 19, 14)
    i.arrow(9, 10, 1, 10, YELLOW, 3, 5)
    i.arrow(22, 10, 30, 10, YELLOW, 3, 5)
    i.rect(9, 9, 22, 11, ORANGE)
    i.rect(3, 18, 4, 25, LGREY)
    i.rect(27, 18, 28, 25, LGREY)


def i_drops2(i):
    i.capsule(2, 5, 17, GREEN, DGREEN)
    i.capsule(13, 18, 17, CYAN, BLUE)
    i.line(23, 4, 23, 9, LGREY, 1)
    i.line(27, 3, 27, 11, LGREY, 1)
    i.line(6, 17, 6, 21, LGREY, 1)
    i.line(10, 17, 10, 23, LGREY, 1)


def i_chaos(i):
    i.capsule(1, 8, 30, PURPLE, NAVY, 17)
    i.glyph(FONTQ, 11, 9, WHITE, 2)


def i_trajectory(i):
    i.rect(27, 2, 29, 29, GREY)
    i.rect(27, 2, 27, 29, LGREY)
    for k in range(5):
        i.disc(8 + k * 4.2, 25 - k * 3.6, 1, YELLOW)
    for k in range(1, 4):
        i.disc(25 - k * 4.2, 10.5 - k * 2.6, 1, ORANGE)
    i.ball(5, 27, 3.5)


def i_turbo(i):
    i.poly([(19, 1), (6, 17), (14, 17), (10, 31), (26, 12), (17, 12), (23, 1)], YELLOW)
    i.poly([(14, 17), (10, 31), (26, 12), (20, 12)], ORANGE)
    i.line(18, 3, 10, 14, WHITE, 1)


def i_heavy(i):
    i.arc(16, 8, 5, 180, 360, DGREY, 3)
    i.poly([(9, 11), (23, 11), (28, 28), (4, 28)], DGREY)
    i.poly([(10, 12), (17, 12), (13, 27), (6, 27)], GREY)
    i.line(11, 13, 8, 24, LGREY, 1)
    i.arrow(16, 15, 16, 26, WHITE, 3, 5)


def i_blackout(i):
    i.disc(16, 16, 14, NAVY)
    i.disc(14, 16, 9, YELLOW)
    i.disc(18, 13, 8, NAVY)
    i.dot(24, 9, WHITE)
    i.dot(25, 9, WHITE)
    i.dot(24, 10, WHITE)
    i.dot(22, 22, WHITE)
    i.dot(26, 18, LGREY)
    i.dot(8, 7, LGREY)
    i.arc(14, 16, 8, 100, 250, WHITE, 1)


def i_volatile(i):
    i.disc(14, 19, 10, DGREY)
    i.disc(12, 17, 7, GREY)
    i.disc(10, 15, 2, WHITE)
    i.rect(13, 6, 16, 9, GREY)
    i.arc(21, 9, 6, 180, 300, ORANGE, 2)
    i.poly([(26, 1), (27, 4), (31, 4), (28, 6), (29, 10), (26, 7), (22, 9), (24, 6), (21, 3), (25, 4)], YELLOW)
    i.disc(26, 5, 1, WHITE)


def i_triple(i):
    i.paddle(8, 25, 16)
    i.ball(6, 8, 4)
    i.ball(16, 5, 4)
    i.ball(26, 8, 4)
    i.line(13, 22, 8, 14, YELLOW, 1)
    i.line(16, 22, 16, 11, YELLOW, 1)
    i.line(19, 22, 24, 14, YELLOW, 1)


def i_stakes(i):
    i.disc(16, 16, 14, ORANGE)
    i.disc(16, 16, 12, YELLOW)
    i.arc(16, 16, 10, 120, 260, WHITE, 1)
    i.glyph(FONTX, 6, 14, DRED)
    i.glyph(FONT3, 14, 9, DRED, 2)


def i_erratic(i):
    pts = [(4, 27), (9, 9), (15, 22), (21, 6)]
    for a, b in zip(pts, pts[1:]):
        i.line(a[0], a[1], b[0], b[1], PURPLE, 3)
    i.arrow(21, 6, 29, 20, PURPLE, 3, 7)
    i.ball(4, 27, 3.5)
    i.dot(9, 8, WHITE)
    i.dot(21, 5, WHITE)


def i_armed(i):
    i.paddle(6, 24, 20, RED)
    for x in (9, 22):
        i.rect(x, 4, x + 1, 20, RED)
        i.rect(x, 4, x + 1, 9, YELLOW)
        i.rect(x, 2, x + 1, 3, WHITE)
    i.line(15, 9, 15, 13, ORANGE, 1)
    i.line(16, 15, 16, 19, ORANGE, 1)


def i_frenzy(i):
    i.capsule(7, 2, 18, RED, DRED)
    for k, c in enumerate((YELLOW, ORANGE, RED)):
        y = 14 + k * 6
        i.poly([(6, y), (16, y + 6), (26, y), (26, y + 3), (16, y + 9), (6, y + 3)], c)


def i_rain(i):
    i.disc(10, 10, 6, LGREY)
    i.disc(18, 8, 7, WHITE)
    i.disc(24, 11, 5, LGREY)
    i.rect(6, 11, 27, 15, LGREY)
    i.rect(8, 14, 25, 15, GREY)
    i.disc(16, 7, 3, WHITE)
    i.ball(8, 22, 3)
    i.ball(16, 27, 3)
    i.ball(24, 21, 3)
    i.line(8, 17, 8, 18, CYAN, 1)
    i.line(16, 19, 16, 22, CYAN, 1)
    i.line(24, 17, 24, 17, CYAN, 1)


# in the order of the M_... list in src/main.c
MUTATOR_ICONS = [i_moving, i_wind, i_flip, i_nowalls, i_regrow, i_armour, i_fragile, i_inertia, i_elastic,
                 i_drops2, i_chaos, i_trajectory, i_turbo, i_heavy, i_blackout, i_volatile, i_triple, i_stakes,
                 i_erratic, i_armed, i_frenzy, i_rain]


def mutator_icon(fn):
    icon = Icon()
    fn(icon)
    return icon.outline()


# ----------------------------------------------------------- slot machine
# Background palette while the machine is on screen.
SLOT_PAL = [
    (0, 0, 0),
    (26, 10, 24),        # 1  outline
    (110, 16, 40),       # 2  body shadow
    (176, 28, 52),       # 3  body
    (226, 60, 72),       # 4  body light
    (140, 88, 16),       # 5  gold shadow
    (228, 172, 44),      # 6  gold
    (255, 232, 130),     # 7  gold light
    (250, 248, 236),     # 8  reel
    (196, 196, 204),     # 9  reel shade
    (228, 172, 44),      # 10 window frame, reel 1 (animated)
    (228, 172, 44),      # 11 window frame, reel 2
    (228, 172, 44),      # 12 window frame, reel 3
    (255, 240, 120),     # 13 lights, phase A (animated)
    (120, 40, 30),       # 14 lights, phase B
    (58, 12, 36),        # 15 panel
]
SLOT_W, SLOT_H = 160, 96                    # 20 x 12 tiles
SLOT_WINDOWS = (16, 64, 112)                # left edges; each window is 32x32 at y = 32


def slot_machine():
    """The cabinet. Opaque everywhere except the three windows, so it hides
    the icons scrolling in and out of them."""
    m = Icon(SLOT_W, SLOT_H)
    for y in range(SLOT_H):
        for x in range(SLOT_W):
            shade = 4 if y < 3 else (2 if y > SLOT_H - 5 or x > SLOT_W - 4 else 3)
            if x < 3:
                shade = 4
            if 3 <= y <= SLOT_H - 5 and (x + y) % 2 == 0 and (y > 70 or x > SLOT_W - 12):
                shade = 2 if shade == 3 else shade
            m.px[y][x] = shade
    for y in range(SLOT_H):                 # outline with rounded corners
        for x in range(SLOT_W):
            edge = x in (0, SLOT_W - 1) or y in (0, SLOT_H - 1)
            cx, cy = min(x, SLOT_W - 1 - x), min(y, SLOT_H - 1 - y)
            if cx + cy < 3:
                m.px[y][x] = 0
            elif edge or cx + cy == 3:
                m.px[y][x] = 1
    # marquee: a dark panel with a row of lights and gold trim
    m.rect(8, 6, 151, 23, 5)
    m.rect(9, 7, 150, 22, 7)
    m.rect(10, 8, 149, 21, 15)
    for k in range(12):
        cx = 16 + k * 11.6
        m.disc(cx, 14.5, 3, 1)
        m.disc(cx, 14.5, 2, 13 if k % 2 == 0 else 14)
    # the plate around the reels
    m.rect(8, 26, 151, 69, 5)
    m.rect(9, 27, 150, 68, 6)
    m.rect(9, 27, 150, 28, 7)
    m.rect(9, 67, 150, 68, 5)
    for k, wx in enumerate(SLOT_WINDOWS):
        m.rect(wx - 4, 28, wx + 35, 67, 1)
        m.rect(wx - 3, 29, wx + 34, 66, 10 + k)
        m.rect(wx - 1, 31, wx + 32, 64, 1)
        m.rect(wx, 32, wx + 31, 63, 0)      # the window itself
    # the pay line marks either side of each window
    for wx in SLOT_WINDOWS:
        m.poly([(wx - 8, 44), (wx - 5, 47), (wx - 8, 51)], 1)
        m.poly([(wx + 39, 44), (wx + 36, 47), (wx + 39, 51)], 1)
    # the tray and two buttons at the bottom
    m.rect(44, 76, 115, 88, 1)
    m.rect(46, 78, 113, 86, 15)
    m.rect(46, 78, 113, 79, 1)
    for cx in (22, 137):
        m.disc(cx, 82, 6, 1)
        m.disc(cx, 82, 5, 5)
        m.disc(cx, 81, 4, 6)
        m.disc(cx - 1, 80, 2, 7)
    return m.px


def reel_strip():
    """What shows through a window behind the icon: a curved white reel."""
    cv = [[8] * 8 for _ in range(32)]
    for y in range(32):
        d = min(y, 31 - y)
        for x in range(8):
            if d < 2 or (d < 5 and (x + y) % 2 == 0):
                cv[y][x] = 9
    return cv


# ------------------------------------------------------------------ preview
def preview(path):
    scale, cols = 4, 8
    icons = [mutator_icon(fn) for fn in MUTATOR_ICONS]
    rows = (len(icons) + cols - 1) // cols
    w, h = cols * 36 * scale, (rows * 36 + SLOT_H + 8) * scale
    img = [[(250, 248, 236)] * w for _ in range(h)]

    def blit(px, pal, ox, oy, back=None):
        for y, row in enumerate(px):
            for x, v in enumerate(row):
                colour = pal[v] if v else back
                if colour is None:
                    continue
                for sy in range(scale):
                    for sx in range(scale):
                        img[(oy + y) * scale + sy][(ox + x) * scale + sx] = colour

    for n, px in enumerate(icons):
        blit(px, ICON_PAL, 2 + (n % cols) * 36, 2 + (n // cols) * 36)
    blit(slot_machine(), SLOT_PAL, 2, rows * 36 + 4, (40, 44, 70))
    for k, wx in enumerate(SLOT_WINDOWS):
        blit(icons[(k * 7 + 3) % len(icons)], ICON_PAL, 2 + wx, rows * 36 + 4 + 32, (250, 248, 236))
    with open(path, 'wb') as f:
        f.write(b'P6 %d %d 255\n' % (w, h))
        f.write(bytes(v for row in img for px in row for v in px))


if __name__ == '__main__':
    preview(sys.argv[1])
