"""The picture of XMAS.BIN: 160x200, mode 0, sixteen inks, drawn by this program.  LambdaSpeak 4, GPL-3."""
import math, os, random
from PIL import Image, ImageDraw, ImageFont
import numpy as np

W, H, GROUND, BAND = 160, 200, 142, 182          # the scroller has the lines from BAND on
#  ink -> firmware colour. 10-13 are the tree's lights, 14 and 15 the stars: xmas.asm changes those.
INKS = [0, 1, 2, 13, 14, 26, 9, 6, 3, 24, 6, 18, 24, 20, 13, 26]
BLACK, NAVY, BLUE, GREY, PALE, WHITE, GREEN, SCARLET, RED, YELLOW, L0, L1, L2, L3, STAR1, STAR2 = range(16)
RGB = lambda f: tuple([0, 128, 255][d] for d in ((f // 3) % 3, f // 9, f % 3))      # firmware colour = 9g + 3r + b
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 + 1 / 32


def draw():
    rnd = random.Random(1224)
    p = np.zeros((H, W), np.uint8)
    dith = lambda x, y: BAYER[y % 4, x % 4]
    # the sky: black, navy, a little blue above the hills
    for y in range(GROUND + 6):
        v = max(0, (y - 18) / 88)
        for x in range(W):
            p[y, x] = NAVY if v > dith(x, y) else BLACK
            if y > 100 and (y - 100) / 60 > dith(x + 1, y + 2): p[y, x] = BLUE
    # stars, fewer towards the hills; three inks, so that they twinkle in turn
    for _ in range(105):
        x, y = rnd.randrange(W), int(rnd.random() ** 1.5 * 105)
        if 38 < y < 50: continue                 # a star between two words reads as a full stop
        p[y, x] = rnd.choice((PALE, GREY, STAR1, STAR1, STAR2, STAR2))
    for x, y, c in ((14, 44, STAR2), (76, 62, STAR1), (103, 55, STAR2), (40, 74, STAR1)):     # four with rays
        p[y, x] = WHITE
        for d in (1, 2): p[y - d, x] = p[y + d, x] = c
        p[y, x - 1] = p[y, x + 1] = c
    # the moon
    mx, my, mr = 137, 66, 13
    for y in range(my - mr - 5, my + mr + 6):
        for x in range(mx - 12, mx + 13):
            if not 0 <= x < W: continue
            d = math.hypot((x - mx) * 2, y - my)
            if d <= mr:
                crater = any(math.hypot((x - cx) * 2, y - cy) < r for cx, cy, r in ((134, 61, 3.2), (139.5, 70, 4.2), (141, 60, 2), (133, 72, 2)))
                p[y, x] = PALE if crater else WHITE if d < mr - 1 or dith(x, y) < .6 else PALE
            elif d < mr + 5 and (mr + 5 - d) / 9 > dith(x, y): p[y, x] = BLUE
    # hills far away, with a forest on them, black against the sky
    far = lambda x: 124 + 5 * math.sin(x / 21) + 3 * math.sin(x / 9 + 2)
    def fir(cx, base, h, w, snow, rim, body=BLACK, lit=None):
        """a fir: tiers that widen downwards, snow on the left of each"""
        tiers = max(3, h // 9)
        for i in range(h):
            f = i / h; t = (f * tiers) % 1
            half = w * (0.18 + 0.82 * f) * (0.62 + 0.38 * t)
            y = base - h + i
            for x in range(int(cx - half), int(cx + half) + 1):
                if not (0 <= x < W and 0 <= y < BAND): continue
                c = body
                if lit is not None and dith(x, y) < 0.42 + 0.3 * (cx - x) / (w + 1): c = lit
                if t < snow and dith(x, y) < 1.15 - t / snow * .8 and x <= cx + half * .55: c = WHITE if x < cx else rim
                p[y, x] = c
    for x in range(W):
        for y in range(int(far(x)), GROUND + 8): p[y, x] = PALE if dith(x, y) < .35 else BLUE
    for i in range(46):
        x = int(i * 3.55 + rnd.random() * 3); fir(x, int(far(x)) + 3 + rnd.randrange(3), rnd.randrange(9, 17), 2.4, .0, PALE, BLACK, NAVY)
    # the snow field, with drifts
    edge = lambda x: GROUND - 5 + 4 * math.sin(x / 26 + .6) + 2 * math.sin(x / 11)
    for x in range(W):
        for y in range(int(edge(x)), H):
            v = .10 + .34 * (0.5 + 0.5 * math.sin((y - edge(x)) / 5.5 + 2.2 * math.sin(x / 24) + x / 40)) * (1 - max(0, y - 160) / 30)
            p[y, x] = PALE if v > dith(x, y) else WHITE
    # the wood on both sides, the nearer the bigger
    for cx, base, h, w in ((3, 150, 44, 8), (18, 147, 34, 6), (31, 145, 27, 5), (150, 149, 40, 7), (158, 154, 50, 8), (139, 146, 29, 5), (11, 160, 50, 9)):
        for y in range(base - 1, base + 4):
            for x in range(cx - 1, cx + 1):
                if 0 <= x < W: p[y, x] = RED if y % 2 else BLACK
        for i in range(-w, w + 5):                    # its shadow on the snow
            for j in range(3):
                if 0 <= cx + i < W and dith(cx + i, base + j) < .6 - j * .15: p[base + j, cx + i] = PALE
        fir(cx, base, h, w, .42, PALE, BLACK, GREEN)
    # the cabin
    x0, x1, y0, y1 = 104, 130, 131, 152
    for y in range(y0, y1):
        for x in range(x0, x1): p[y, x] = BLACK if (y - y0) % 4 == 3 else RED
    for i in range(13):                                 # the roof, deep in snow
        for x in range(x0 - 3 + i, x1 + 3 - i + 0): p[y0 - i, x] = WHITE if i > 2 or dith(x, y0 - i) > .35 else PALE
    for y in range(113, 124):
        for x in range(122, 126): p[y, x] = WHITE if y < 115 else (BLACK if (x + y) % 3 == 0 else RED)
    for wx in (107, 122):
        for y in range(136, 145):
            for x in range(wx, wx + 5): p[y, x] = BLACK if x == wx + 2 or y == 140 else YELLOW
        for x in range(wx - 1, wx + 6): p[145, x] = WHITE
    for y in range(138, y1):
        for x in range(114, 119): p[y, x] = BLACK if x in (114, 118) or y == 138 else (YELLOW if (x, y) == (117, 146) else GREY if dith(x, y) < .2 else BLACK)
    for y in range(y1, y1 + 7):                         # light from the windows on the snow
        for wx in (106, 121):
            for x in range(wx - (y - y1) // 2, wx + 7 - (y - y1) // 2):
                if dith(x, y) < .34 - (y - y1) * .05: p[y, x] = YELLOW
    for k, (sx, sy) in enumerate(((124, 109), (125, 106), (127, 103), (128, 99), (130, 96), (131, 92))):    # smoke
        for y in range(sy - 2, sy + 2):
            for x in range(sx - 1 - k // 3, sx + 2 + k // 3):
                if dith(x, y) < .62 - k * .08: p[y, x] = GREY
    # the Christmas tree
    cx, top, base = 68, 84, 172
    for y in range(base - 1, base + 7):
        for x in range(cx - 3, cx + 3): p[y, x] = RED if (x + y) % 4 else BLACK
    for j in range(7):
        for x in range(cx - 25 + j * 2, cx + 31 - j):
            if p[base + 1 + j, x] in (WHITE, PALE): p[base + 1 + j, x] = PALE if dith(x, base + j) < .75 - j * .09 else WHITE
    n = base - top; tiers = 5
    half_at = lambda i: 26 * (.12 + .88 * i / n) * (.60 + .40 * ((i / n * tiers) % 1))
    for i in range(n):
        t = (i / n * tiers) % 1; hw = half_at(i); y = top + i
        for x in range(int(cx - hw), int(cx + hw) + 1):
            side = (x - cx) / (hw + 1)
            c = GREEN if dith(x, y) < .80 - .45 * side - .25 * t else BLACK
            if t < .30 and i > 6 and abs(side) > .30 and dith(x, y) < .95 - 2.2 * t: c = WHITE if side < 0 else PALE
            p[y, x] = c
        for x in (int(cx - hw), int(cx + hw)):
            if t > .85: p[y, x] = WHITE                  # snow at the tips
    k = 0
    for t in range(5):                                   # garlands: lamps of two pixels by three lines
        for m in range(3 + 2 * t):
            i = int((t + .50) / tiers * n + 5 * math.sin(math.pi * (m + .5) / (3 + 2 * t))) + 3
            hw = half_at(i) * .84; x = int(cx - hw + 2 * hw * (m + .5) / (3 + 2 * t)); y = top + i
            c = (L0, L1, L2, L3)[k % 4]; k += 1
            p[y:y + 3, x:x + 2] = c; p[y, x] = WHITE; p[y - 1, x] = BLACK
    for dy in range(-9, 9):                              # the star on top
        for dx in range(-5, 6):
            a = math.atan2(dy, dx * 1.75); r = math.hypot(dx * 1.75, dy)
            if r < 3.4 + 6.0 * (0.5 + 0.5 * math.cos(5 * (a + math.pi / 2))) ** 2:
                p[top - 1 + dy, cx + dx] = WHITE if r < 2.6 else YELLOW
    # parcels under it
    for x, y, w, h, c, r in ((45, 170, 9, 9, SCARLET, WHITE), (56, 173, 6, 7, BLUE, YELLOW), (78, 172, 8, 8, GREEN, YELLOW), (88, 170, 5, 9, RED, WHITE)):
        p[y:y + h, x:x + w] = c; p[y:y + h, x + w // 2] = r; p[y + h // 2, x:x + w] = r
        p[y - 1, x + w // 2 - 1] = p[y - 1, x + w // 2 + 1] = r
    # a snowman
    for sx, sy, r in ((22, 172, 7.5), (22, 161, 5.5), (22, 152, 4.2)):
        for y in range(int(sy - r), int(sy + r) + 1):
            for x in range(sx - 5, sx + 6):
                d = math.hypot((x - sx) * 2, y - sy)
                if d <= r: p[y, x] = PALE if (x - sx) * 2 + (y - sy) * .7 > r * .45 and dith(x, y) < .8 else WHITE
                elif d <= r + 1.3 and p[y, x] in (WHITE, PALE): p[y, x] = BLUE if dith(x, y) < .7 else PALE
    p[145:149, 20:25] = BLACK; p[149, 18:27] = BLACK; p[147, 20:25] = SCARLET
    p[151, 21] = p[151, 23] = BLACK; p[153, 22:25] = SCARLET
    p[157, 19:26] = SCARLET; p[158:163, 24] = SCARLET
    for y in (161, 165, 170, 174): p[y, 22] = BLACK
    for k in range(6): p[160 - k, 26 + k // 2 + k % 2] = BLACK; p[160 - k, 18 - k // 2 - k % 2] = BLACK
    # the year, on a board in the snow
    for x in (109, 129): p[158:176, x] = RED
    p[160:171, 106:133] = RED; p[160, 106:133] = p[170, 106:133] = BLACK; p[158:160, 105:134] = WHITE; p[157, 107:131] = WHITE
    for i, ch in enumerate('2026'):
        for j, row in enumerate({'2': ('###.', '...#', '.##.', '#...', '#...', '####'), '0': ('.##.', '#..#', '#..#', '#..#', '#..#', '.##.'), '6': ('.##.', '#...', '###.', '#..#', '#..#', '.##.')}[ch]):
            for k, b in enumerate(row):
                if b == '#': p[162 + j, 109 + 6 * i + k] = YELLOW
    title(p)
    p[BAND - 2] = PALE; p[BAND - 1:] = WHITE
    return p


def title(p):
    """"Merry Xmas" with snow lying on the letters, and a line in small ones"""
    f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSerifCondensed-BoldItalic.ttf', 42)
    im = Image.new('L', (400, 60)); ImageDraw.Draw(im).text((4, 2), 'Merry Xmas!', 255, f)
    b = im.getbbox(); im = im.crop(b).resize((142, 33), Image.LANCZOS); a = np.asarray(im) > 118
    oy, ox = 5, (W - a.shape[1]) // 2
    for y in range(a.shape[0]):
        for x in range(a.shape[1]):
            if a[y, x]:
                for dx, dy in ((1, 1), (1, 2), (0, 2), (1, 0)):
                    if not (y + dy < a.shape[0] and x + dx < a.shape[1] and a[y + dy, x + dx]): p[oy + y + dy, ox + x + dx] = BLACK
    for y in range(a.shape[0]):
        for x in range(a.shape[1]):
            if a[y, x]:
                cap = min((k for k in range(5) if y - k - 1 < 0 or not a[y - k - 1, x]), default=9)
                p[oy + y, ox + x] = WHITE if cap < 2 else PALE if cap == 2 else SCARLET
    small(p, 'from the LambdaSpeak AI Team', 41, YELLOW)


#  4x7, enough letters for one line
F = {'f': '.##.#...###.#...#...#...', 'r': '....#.###...#...#...#...', 'o': '.....##.#..##..##..#.##.', 'm': None, 't': '.#..###..#...#...#....##',
     'h': '#...#...###.#..##..##..#', 'e': '.....##.#..#####....###.', 'L': '#...#...#...#...#...####', 'a': '.....##....#.####..#.###', 'b': '#...#...###.#..##..####.',
     'd': '...#...#.####..##..#.###', 'S': '.####...###....#...####.', 'p': '....###.#..##..####.#...', 'k': '#...#..##.#.##..#.#.#..#', 'A': '.##.#..##..######..##..#',
     'I': '###..#...#...#...#..###.', 'T': '#####.#...#...#...#...#..'}
def small(p, s, y, c):
    glyph = {k: [v[i * 4:i * 4 + 4] for i in range(6)] for k, v in F.items() if v and k != 'T'}
    glyph['m'] = ['.....', '##.#.', '#.#.#', '#.#.#', '#.#.#', '#.#.#']; glyph['T'] = ['#####', '..#..', '..#..', '..#..', '..#..', '..#..']
    glyph['f'] = ['.##', '#..', '##.', '#..', '#..', '#..']; glyph['t'] = ['#..', '##.', '#..', '#..', '#..', '.##']; glyph['r'] = ['...', '#.#', '##.', '#..', '#..', '#..']; glyph['I'] = ['###', '.#.', '.#.', '.#.', '.#.', '###']
    w = sum(3 if ch == ' ' else len(glyph[ch][0]) + 1 for ch in s) - 1; x = (W - w) // 2
    for ch in s:
        if ch == ' ': x += 3; continue
        for j, row in enumerate(glyph[ch]):
            for i, b in enumerate(row):
                if b == '#':
                    for dx, dy in ((0, 1), (1, 1), (1, 0)):
                        if p[y + j + dy, x + i + dx] != c: p[y + j + dy, x + i + dx] = BLACK
        for j, row in enumerate(glyph[ch]):
            for i, b in enumerate(row):
                if b == '#': p[y + j, x + i] = c
        x += len(glyph[ch][0]) + 1


#  The sleigh, two steps of the reindeer's gallop. R scarlet, W white, D dark red, Y yellow, G grey, B blue, n the blinking nose
SLEIGH = ["................", ".....RR.........", "....WRRR........", ".....YWW........", "..D..RWWR.......", ".DDD.RRWRR......", ".DDDRRRRRYYYYYYY",
          "BB.DBRRRB....BB.", "BBBBBBBBBB..BB..", ".BWBWBWBWBBBB...", "..BBBBBBBBBB....", "...Y....Y....Y.Y", ".YYYYYYYYYYYYYY."]
DEER = [".....G.G.", "......GG.", "......GG.", "......GGn", ".....GG..", "YGGGGGG..", "GGGGGGGYY", ".GGGGGG.."]
LEGS = ([".G...GG..", "G.G..G.G.", "G..G.G..G"], [".G...G...", ".GG..GG..", ".G.G.G.G."])
def sleigh(step):
    """13 lines of 42 pixels; the first two columns are empty, they wipe what it leaves behind"""
    pens = {'.': 0, 'R': SCARLET, 'W': WHITE, 'D': RED, 'Y': YELLOW, 'G': GREY, 'B': BLUE, 'n': L0}
    a = np.zeros((13, 42), np.uint8)
    for j, row in enumerate(SLEIGH):
        for i, ch in enumerate(row): a[j, 2 + i] = pens[ch]
    for d, dy in ((0, 1), (1, 0)):
        for j, row in enumerate(DEER + LEGS[(step + d) % 2]):
            for i, ch in enumerate(row):
                if ch != '.': a[j + dy, 19 + 11 * d + i] = pens[ch]
    a[6, 17:20] = YELLOW
    return a


def preview(p, name, inks=INKS):
    a = np.array([RGB(i) for i in inks], np.uint8)[p]
    Image.fromarray(a).resize((960, 600), Image.NEAREST).save(name)


if __name__ == '__main__':
    import sys
    p = draw(); s = sleigh(0); m = s > 0; p[53:66, 84:126][m] = s[m]
    preview(p, sys.argv[1])
