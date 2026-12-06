#!/usr/bin/env python3
"""Draws the port's own artwork: icons, banners and RecompLauncher store art.

Everything here is original pixel art made from code, in the C64 palette: a moonlit fantasy landscape with a
castle on the hill, floating gold coins and a glowing magic scroll, and a title set in the port's own 5x7 font.
No graphics from the game (or its box) are used. Output: art/ and art/store/.
"""
import math, os, random, re
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, 'art'); STORE = os.path.join(OUT, 'store')
PAL = [0x000000, 0xFFFFFF, 0x883932, 0x67B6BD, 0x8B3F96, 0x55A049, 0x40318D, 0xBFCE72,
       0x8B5429, 0x574200, 0xB86962, 0x505050, 0x787878, 0x94E089, 0x7869C4, 0x9F9F9F]
BLACK, WHITE, RED, CYAN, PURPLE, GREEN, BLUE, YELLOW, ORANGE, BROWN, PINK, DGREY, GREY, LGREEN, LBLUE, LGREY = range(16)
def C(i, a=255): v = PAL[i]; return (v >> 16, (v >> 8) & 255, v & 255, a)
BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]

# ---- the port's 5x7 font (src/hud/font.c) ----
FONT = {}
for m in re.finditer(r"\{'(\\'|.)',\s*\{([^}]*)\}\}", open(os.path.join(ROOT, 'src', 'hud', 'font.c')).read()):
    FONT[m.group(1).replace("\\'", "'")] = re.findall(r'"([.#]{5})"', m.group(2))

class Canvas:
    """a small low-resolution picture; every drawing call works in its pixels, scaled up at the end"""
    def __init__(s, w, h, bg=None):
        s.w, s.h = w, h; s.im = Image.new('RGBA', (w, h), C(bg) if bg is not None else (0, 0, 0, 0)); s.px = s.im.load()
    def put(s, x, y, c):
        if 0 <= x < s.w and 0 <= y < s.h: s.px[int(x), int(y)] = C(c) if isinstance(c, int) else c
    def get(s, x, y): return s.px[x, y]
    def rect(s, x0, y0, x1, y1, c):
        for y in range(int(y0), int(y1)):
            for x in range(int(x0), int(x1)): s.put(x, y, c)
    def disc(s, cx, cy, r, c, dither=None):
        for y in range(int(cy - r - 1), int(cy + r + 2)):
            for x in range(int(cx - r - 1), int(cx + r + 2)):
                if (x + .5 - cx) ** 2 + (y + .5 - cy) ** 2 <= r * r:
                    if dither is None or BAYER[y & 3][x & 3] < dither: s.put(x, y, c)
    def up(s, k): return s.im.resize((s.w * k, s.h * k), Image.NEAREST)

def mix(cv, x, y, a, b, t):
    """dithered blend of palette colours a..b, t in 0..1"""
    cv.put(x, y, b if BAYER[y & 3][x & 3] < t * 16 else a)

def text(cv, x, y, s, fill_rows, sc=1, outline=BLACK, shadow=BLUE, spacing=1):
    """title text: per-row colours (a gradient down each letter), black outline and a drop shadow"""
    cells = set(); cx = x
    for ch in s:
        rows = FONT.get(ch.upper(), ['.....'] * 7)
        for gy, row in enumerate(rows):
            for gx, b in enumerate(row):
                if b == '#':
                    for dy in range(sc):
                        for dx in range(sc): cells.add((cx + gx * sc + dx, y + gy * sc + dy, gy))
        cx += (5 + spacing) * sc
    pts = {(a, b) for a, b, _ in cells}
    if shadow is not None:
        for a, b in pts:
            for d in range(1, max(2, sc // 2) + 1): cv.put(a + d, b + d, shadow)
    if outline is not None:
        for a, b in pts:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1): cv.put(a + dx, b + dy, outline)
    for a, b, gy in cells: cv.put(a, b, fill_rows[min(gy, len(fill_rows) - 1)])
def text_w(s, sc=1, spacing=1): return len(s) * (5 + spacing) * sc - spacing * sc
TITLE_ROWS = [WHITE, YELLOW, YELLOW, YELLOW, ORANGE, ORANGE, RED]

# ---- pieces ----
def sky(cv, horizon, rnd, stars=True):
    """C64 raster-bar sky: solid bands with short dithered steps between them"""
    bands = [BLACK, BLUE, PURPLE, PINK, ORANGE]
    stops = [0.0, 0.22, 0.55, 0.80, 0.94]
    step = max(2, horizon // 24)
    for y in range(horizon):
        f = y / max(1, horizon - 1); i = max(k for k in range(len(stops)) if stops[k] <= f)
        a = bands[i]; nxt = stops[i + 1] * (horizon - 1) if i + 1 < len(stops) else None
        for x in range(cv.w):
            if nxt is not None and y > nxt - step: mix(cv, x, y, a, bands[i + 1], (y - (nxt - step)) / step)
            else: cv.put(x, y, a)
    if stars:
        for _ in range(cv.w * horizon // (90 * max(1, cv.w // 200))):
            x, y = rnd.randrange(cv.w), rnd.randrange(int(horizon * 0.6))
            cv.put(x, y, rnd.choice([WHITE, LGREY, LGREY, YELLOW, LBLUE]))
        for _ in range(max(2, cv.w // 60)):   # a few twinkling ones
            x, y = rnd.randrange(4, cv.w - 4), rnd.randrange(3, max(4, int(horizon * 0.45)))
            cv.put(x, y, WHITE)
            for d, c in ((1, LGREY), (2, GREY)):
                for ox, oy in ((d, 0), (-d, 0), (0, d), (0, -d)): cv.put(x + ox, y + oy, c)

def moon(cv, cx, cy, r):
    for y in (range(int(cy - r - 3), int(cy + r + 4)) if r >= 8 else ()):   # faint halo
        for x in range(int(cx - r - 3), int(cx + r + 4)):
            d = math.hypot(x + .5 - cx, y + .5 - cy)
            if r < d <= r + 1.6 and (x + y) % 2 == 0: cv.put(x, y, LBLUE)
    cv.disc(cx, cy, r, LGREY)
    cv.disc(cx - r * .18, cy - r * .18, r * .78, WHITE)
    if r >= 4:
        for ox, oy, rr in ((.3, .25, .18), (-.25, .35, .12), (.1, -.3, .1)): cv.disc(cx + ox * r, cy + oy * r, max(1, rr * r), LGREY)

def ridge(cv, base, amp, seed, c, top=None, k=1.0):
    rnd = random.Random(seed); ph = [rnd.random() * 6.28 for _ in range(3)]
    ys = []
    for x in range(cv.w):
        u = x / cv.w * k
        y = base - amp * (0.55 * math.sin(u * 6.3 + ph[0]) + 0.3 * math.sin(u * 15 + ph[1]) + 0.15 * math.sin(u * 37 + ph[2]))
        ys.append(int(y))
        for yy in range(int(y), cv.h): cv.put(x, yy, c)
        if top is not None: cv.put(x, int(y), top)
    return ys

def castle(cv, x0, ground, s, wall=BLUE, lit=YELLOW):
    """an original little castle: keep, two towers with pointed roofs, battlements, lit windows, a flag"""
    def R(a, b, c, d, col): cv.rect(x0 + a * s, ground - d * s, x0 + c * s, ground - b * s, col)
    R(0, 0, 26, 9, wall)                                                   # curtain wall
    for i in range(0, 26, 3): R(i, 9, i + 2, 10, wall)                     # battlements
    R(9, 0, 17, 16, wall)                                                  # keep
    for i in range(9, 17, 3): R(i, 16, i + 2, 17, wall)
    for tx in (0, 21):                                                     # towers
        R(tx, 0, tx + 5, 14, wall)
        for k in range(4): R(tx + k * 0.6, 14 + k, tx + 5 - k * 0.6, 15 + k, PURPLE if k else wall)
    R(12.5, 17, 13.5, 21, DGREY); R(13.5, 19.5, 16.5, 21, RED)             # flag
    for wx, wy in ((2, 8), (22.5, 8), (11, 11), (14.5, 11), (12.7, 4)):    # windows
        R(wx, wy, wx + 1, wy + 1.6, lit)
    R(11.8, 0, 14.2, 3.2, BLACK)                                           # gate

def tree(cv, x, ground, h, rnd):
    tw = max(1, h // 9)
    cv.rect(x - tw // 2 - 1, ground - h, x - tw // 2 + tw + 1, ground, BLACK)
    cv.rect(x - tw // 2, ground - h, x - tw // 2 + tw, ground, BROWN)
    r = h * 0.4
    blobs = [(x + rnd.uniform(-r * .5, r * .5), ground - h + rnd.uniform(-r * .3, r * .2), r * rnd.uniform(.55, .8)) for _ in range(5)]
    for cx, cy, rr in blobs: cv.disc(cx, cy, rr + 1, BLACK)
    for cx, cy, rr in blobs: cv.disc(cx, cy, rr, GREEN)
    for cx, cy, rr in blobs[:2]: cv.disc(cx - rr * .35, cy - rr * .35, rr * .35, LGREEN)

def coin(cv, cx, cy, r, phase=0.0):
    """a spinning gold coin: phase 0 = face on, 1 = edge on"""
    rx = max(1.0, r * (1 - 0.8 * phase))
    for y in range(int(cy - r - 1), int(cy + r + 2)):
        for x in range(int(cx - rx - 1), int(cx + rx + 2)):
            q = ((x + .5 - cx) / rx) ** 2 + ((y + .5 - cy) / r) ** 2
            if q <= 1: cv.put(x, y, ORANGE if q > .55 else YELLOW)
    if rx > 2: cv.put(cx - rx * .3, cy - r * .4, WHITE)
    if r >= 4 and rx > 3: cv.rect(cx - .5, cy - r * .45, cx + .5, cy + r * .45, ORANGE)

def sparkle(cv, x, y, n=2, c=WHITE):
    cv.put(x, y, c)
    for d in range(1, n + 1):
        col = LGREY if d < n else GREY
        for ox, oy in ((d, 0), (-d, 0), (0, d), (0, -d)): cv.put(x + ox, y + oy, col)

def _magic_scroll(cv, cx, cy, s, word='FQ', glow=True, wsc=None, seal=True):
    """a parchment scroll on a 32-unit grid of size s, centred, with a magic glow"""
    x0, y0 = cx - 16 * s, cy - 16 * s
    def R(a, b, c, d, col): cv.rect(x0 + a * s, y0 + b * s, x0 + c * s, y0 + d * s, col)
    if glow:
        for y in range(int(y0 - 4 * s), int(y0 + 36 * s)):
            for x in range(int(x0 - 4 * s), int(x0 + 36 * s)):
                d = math.hypot((x - cx) / s, (y - cy) / s)
                if 17 < d < 21 and BAYER[y & 3][x & 3] < int(6 - (d - 17) * 1.5): cv.put(x, y, LBLUE if d < 19 else CYAN)
    R(6, 8, 26, 25, YELLOW); R(6, 8, 26, 9, WHITE); R(6, 23, 26, 25, ORANGE)
    for x in (2.5, 24.5):                                             # rolled ends
        R(x, 6, x + 5, 27, BROWN); R(x + .8, 6.5, x + 4.2, 26.5, ORANGE)
        R(x + 1.6, 7, x + 2.6, 26, YELLOW); R(x + 3.4, 7, x + 4.2, 26, BROWN)
        R(x + .5, 5, x + 4.5, 6.5, BROWN); R(x + .5, 26.5, x + 4.5, 28, BROWN)
    if word and s >= 1:
        sc = wsc or max(1, int(20 * s * 0.7 / text_w(word, 1))); tw = text_w(word, sc)
        text(cv, int(cx - tw / 2), int(y0 + (10 if seal else 16.5) * s - (0 if seal else 3.5 * sc)), word, [BLUE] * 7, sc, outline=None, shadow=None)
    if not seal: return
    cv.disc(x0 + 21 * s, y0 + 22.5 * s, 2.6 * s, RED); cv.disc(x0 + 20.6 * s, y0 + 22 * s, 1 * s, PINK)

def outlined(cv, draw, *args, **kw):
    layer = Canvas(cv.w, cv.h); draw(layer, *args, **kw)
    a = layer.im.split()[3]; from PIL import ImageFilter
    ring = a.filter(ImageFilter.MaxFilter(3))
    dark = Image.new('RGBA', layer.im.size, C(BLACK)); dark.putalpha(ring)
    cv.im.alpha_composite(dark); cv.im.alpha_composite(layer.im); cv.px = cv.im.load()
def magic_scroll(cv, cx, cy, s, word='FQ', glow=True, **kw):
    if glow:   # the glow goes behind, without an outline
        g = Canvas(cv.w, cv.h); _magic_scroll(g, cx, cy, s, word, True)
        for y in range(cv.h):
            for x in range(cv.w):
                p = g.px[x, y]
                if p[3] and p[:3] in (C(LBLUE)[:3], C(CYAN)[:3]): cv.put(x, y, p)
    outlined(cv, _magic_scroll, cx, cy, s, word, False, **kw)

def ground_band(cv, top, rnd):
    for x in range(cv.w):
        for y in range(top, cv.h):
            mix(cv, x, y, BROWN, ORANGE if y > top + 3 else BROWN, 0.25 if (x * 7 + y * 3) % 11 else 0.6)
        g = top - rnd.choice([0, 0, 1, 1, 2])
        for y in range(g, top + 2): cv.put(x, y, GREEN if y > g else LGREEN)
    for _ in range(cv.w // 12):
        x = rnd.randrange(cv.w); y = rnd.randrange(top + 3, cv.h); cv.put(x, y, GREY); cv.put(x + 1, y, LGREY)

# ---- whole pictures ----
def landscape(w, h, seed=11, title=None, sub=None, focus=0.68, items=True):
    rnd = random.Random(seed); cv = Canvas(w, h)
    horizon = int(h * 0.72)
    sky(cv, horizon + 2, rnd)
    moon(cv, w * 0.86, h * 0.2, max(3, h * 0.085))
    far = ridge(cv, h * 0.67, h * 0.04, seed + 1, BLUE, k=0.8)
    cs = max(1, h // 48); cxs = int(w * focus)
    hill = int(h * 0.60)
    for x in range(cv.w):                                   # the castle's own hill
        d = (x - cxs) / (w * 0.14)
        if abs(d) < 1:
            top = int(hill + (h * 0.09) * d * d)
            for y in range(top, cv.h): cv.put(x, y, BLACK)
    castle(cv, cxs - 13 * cs, hill + 1, cs, wall=BLACK, lit=YELLOW)
    mid = ridge(cv, h * 0.78, h * 0.05, seed + 2, PURPLE, top=LBLUE, k=1.2)
    for x in range(w):
        for y in range(mid[x] + 2, h):
            f = (y - mid[x]) / (h * 0.14)
            if f > 0.35: mix(cv, x, y, PURPLE, BLUE, min(1, (f - .35) * 1.6))
    nt = max(5, w // 12)
    for i in range(nt):                                    # forest along the mid hills
        x = int((i + rnd.random() * .8) * w / nt); th = int(h * rnd.uniform(.08, .16))
        if abs(x - cxs) < w * 0.08: continue
        tree(cv, x, mid[min(w - 1, x)] + 3, th, rnd)
    ground_band(cv, int(h * 0.88), rnd)
    if items:
        s = max(1, h // 64)
        sx, sy = int(w * (focus + 0.005)), int(h * 0.2)
        magic_scroll(cv, sx, sy, s * 0.5, word='FQ' if h >= 120 else '')
        nc = min(8, max(4, w // 40))
        for i in range(nc):
            ang = i / nc * 6.28 + 0.4
            cx = sx + math.cos(ang) * w * rnd.uniform(.07, .13)
            cy = sy + abs(math.sin(ang)) * h * rnd.uniform(.05, .3)
            coin(cv, cx, cy, max(2, h * rnd.uniform(.02, .035)), rnd.choice([0, 0, .3, .6, .85]))
        for _ in range(min(24, max(6, w // 18))): sparkle(cv, rnd.randrange(w), rnd.randrange(int(h * .7)), 1 if h < 150 else 2)
    if title:
        sc = max(1, min(int(w * 0.62 / text_w(title, 1)), h // 16))
        tx = int(w * 0.05); ty = int(h * 0.12)
        text(cv, tx, ty, title, TITLE_ROWS, sc)
        if sub:
            s2 = max(1, sc // 2)
            for i, line in enumerate(sub):
                text(cv, tx + sc // 2, ty + 9 * sc + i * 10 * s2, line, [WHITE, LBLUE, LBLUE, LBLUE, LBLUE, CYAN, CYAN], s2, shadow=None)
    return cv

def icon64():
    cv = Canvas(64, 64)
    rnd = random.Random(5)
    full = Canvas(64, 64)
    sky(full, 64, rnd)
    moon(full, 50, 12, 6)
    for x in range(64):                                          # a hill line at the bottom
        y = int(56 - 3 * math.sin(x / 9.0))
        for yy in range(y, 64): full.put(x, yy, GREEN if yy > y else LGREEN)
    magic_scroll(full, 32, 35, 1.3, word='FQ', glow=False, wsc=2, seal=False)
    coin(full, 8, 14, 4, 0); coin(full, 15, 50, 3, .5); coin(full, 54, 46, 3.5, .2)
    sparkle(full, 21, 8, 2); sparkle(full, 58, 30, 1)
    mask = Image.new('L', (64, 64), 0); ImageDraw.Draw(mask).rounded_rectangle([0, 0, 63, 63], radius=11, fill=255)
    cv.im.paste(full.im, (0, 0), mask)
    d = ImageDraw.Draw(cv.im); d.rounded_rectangle([0, 0, 63, 63], radius=11, outline=C(BLACK), width=1)
    return cv.im

def icon_small(n):
    """16-32 px: the scroll alone reads best"""
    cv = Canvas(32, 32); rnd = random.Random(5)
    full = Canvas(32, 32); sky(full, 32, rnd, stars=False)
    magic_scroll(full, 16, 16, 0.92, word='', glow=False)
    coin(full, 5, 6, 2.4, 0)
    mask = Image.new('L', (32, 32), 0); ImageDraw.Draw(mask).rounded_rectangle([0, 0, 31, 31], radius=6, fill=255)
    cv.im.paste(full.im, (0, 0), mask)
    return cv.im.resize((n, n), Image.NEAREST if 32 % n == 0 else Image.BOX)

def logo(k=5):
    t1, t2, sc = "FLIMBO'S", 'QUEST', 4
    w = text_w(t1, sc) + 4 * sc; h = 7 * sc * 2 + 3 * sc + 4 * sc
    cv = Canvas(w, h)
    rows = [c for c in TITLE_ROWS for _ in range(1)]
    text(cv, 2 * sc, sc, t1, rows, sc)
    text(cv, 2 * sc + (text_w(t1, sc) - text_w(t2, sc)) // 2, sc + 7 * sc + 3 * sc, t2, rows, sc)
    return cv.up(k)

def main():
    os.makedirs(STORE, exist_ok=True)
    big = icon64()
    sizes = {n: (icon_small(n) if n <= 32 else big.resize((n, n), Image.NEAREST if n % 64 == 0 else Image.BOX)) for n in (16, 24, 32, 48)}
    for n in (64, 128, 256, 512): sizes[n] = big.resize((n, n), Image.NEAREST)
    for n, im in sizes.items():
        if n <= 256: im.save(os.path.join(OUT, f'icon_{n}.png'))
    sizes[256].save(os.path.join(OUT, 'flimbo.ico'), sizes=[(n, n) for n in (16, 24, 32, 48, 64, 128, 256)],
                    append_images=[sizes[n] for n in (16, 24, 32, 48, 64, 128)])
    sizes[512].save(os.path.join(STORE, 'icon_512.png'))
    landscape(320, 160, title="FLIMBO'S QUEST", sub=['UNOFFICIAL NATIVE PC PORT', 'OF THE 1990 C64 CLASSIC']).up(4).convert('RGB').save(os.path.join(OUT, 'social_preview.png'))
    landscape(320, 80, title="FLIMBO'S QUEST", sub=['NATIVE PC PORT - CYCLE-EXACT C64'], focus=0.78).up(4).convert('RGB').save(os.path.join(OUT, 'readme_banner.png'))
    landscape(960, 540, focus=0.66).up(4).convert('RGB').save(os.path.join(STORE, 'backdrop_3840x2160.png'))
    g = landscape(230, 108, title="FLIMBO'S QUEST", focus=0.76).up(4).crop((0, 0, 920, 430)); g.convert('RGB').save(os.path.join(STORE, 'grid_920x430.png'))
    logo().save(os.path.join(STORE, 'logo.png'))
    im = sizes[64]; px = im.load()                     # window icon for SDL (the .exe icon is flimbo.ico)
    with open(os.path.join(ROOT, 'src', 'frontend', 'icon_data.h'), 'w') as f:
        f.write('/* generated by tools/make_art.py: 64x64 RGBA window icon (original artwork) */\n')
        f.write('static const unsigned char flimbo_icon_rgba[64 * 64 * 4] = {\n')
        for y in range(64): f.write('    ' + ','.join('%d,%d,%d,%d' % px[x, y] for x in range(64)) + ',\n')
        f.write('};\n')
    print('written to', OUT)

if __name__ == '__main__': main()
