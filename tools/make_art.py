#!/usr/bin/env python3
"""Draws the port's own icon and banners (original artwork, no game graphics): a parchment scroll carrying
a machine-code mnemonic, in the C64 palette, with tape-loader raster bars. Output: art/."""
import os, re, random, sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); OUT = os.path.join(ROOT, 'art')
PAL = [0x000000, 0xFFFFFF, 0x883932, 0x67B6BD, 0x8B3F96, 0x55A049, 0x40318D, 0xBFCE72,
       0x8B5429, 0x574200, 0xB86962, 0x505050, 0x787878, 0x94E089, 0x7869C4, 0x9F9F9F]
def C(i): v = PAL[i]; return (v >> 16, (v >> 8) & 255, v & 255, 255)
BLACK, WHITE, RED, CYAN, PURPLE, GREEN, BLUE, YELLOW, ORANGE, BROWN, PINK, DGREY, GREY, LGREEN, LBLUE, LGREY = range(16)

# the port's 5x7 font (src/hud/font.c)
FONT = {}
src = open(os.path.join(ROOT, 'src', 'hud', 'font.c')).read()
for m in re.finditer(r"\{'(\\'|.)',\s*\{([^}]*)\}\}", src):
    ch = m.group(1).replace("\\'", "'"); FONT[ch] = re.findall(r'"([.#]{5})"', m.group(2))

def text(img, x, y, s, col, scale=1, shadow=None, spacing=1):
    px = img.load()
    for pass_ in ((1, shadow), (0, col)) if shadow is not None else ((0, col),):
        off, c = pass_
        cx = x
        for ch in s:
            rows = FONT.get(ch.upper())
            if rows:
                for gy, row in enumerate(rows):
                    for gx, b in enumerate(row):
                        if b == '#':
                            for dy in range(scale):
                                for dx in range(scale):
                                    X, Y = cx + gx * scale + dx + off * scale, y + gy * scale + dy + off * scale
                                    if 0 <= X < img.width and 0 <= Y < img.height: px[X, Y] = C(c)
            cx += (5 + spacing) * scale
def text_w(s, scale=1, spacing=1): return len(s) * (5 + spacing) * scale - spacing * scale

def scroll(n, word):
    """pixel-art scroll on a 32-unit grid, n x n pixels, transparent background"""
    im = Image.new('RGBA', (n, n), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    u = n / 32.0
    def R(x0, y0, x1, y1, c, a=255):
        a0, b0 = round(x0 * u), round(y0 * u); e, f = max(a0, round(x1 * u) - 1), max(b0, round(y1 * u) - 1)
        col = C(c)[:3] + (a,); d.rectangle([a0, b0, e, f], fill=col)
    R(5, 26, 28, 28, BLACK, 90)                                     # shadow
    R(6, 8, 26, 25, YELLOW); R(6, 8, 26, 9, WHITE)                  # sheet, lit top edge
    R(6, 23, 26, 25, ORANGE); R(24, 9, 26, 23, LGREEN if False else YELLOW)
    for x in (2.5, 24.5):                                            # rolled ends: cylinders
        R(x, 6, x + 5, 27, BROWN); R(x + 0.8, 6.5, x + 4.2, 26.5, ORANGE)
        R(x + 1.6, 7, x + 2.6, 26, YELLOW); R(x + 3.4, 7, x + 4.2, 26, BROWN)
        R(x + 0.5, 5, x + 4.5, 6.5, BROWN); R(x + 0.5, 26.5, x + 4.5, 28, BROWN)
    if n >= 48:
        sc = max(1, round(n / 40))
        tw = text_w(word, sc)
        text(im, (n - tw) // 2, round(16 * u) - (7 * sc) // 2, word, BLUE, sc)
    else:
        for i, yy in enumerate((12, 15.5, 19)): R(9, yy, 23 - i * 3, yy + 1.5, BLUE)
    d.ellipse([round(18 * u), round(20 * u), round(23.5 * u), round(25.5 * u)], fill=C(RED))   # wax seal
    d.ellipse([round(19.5 * u), round(21.5 * u), round(21.5 * u), round(23.5 * u)], fill=C(PINK))
    return im

def icon(n):
    im = Image.new('RGBA', (n, n), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    r = max(2, n // 6)
    d.rounded_rectangle([0, 0, n - 1, n - 1], radius=r, fill=C(BLUE), outline=C(LBLUE), width=max(1, n // 32))
    # tape-loader stripes along the top and bottom inside the tile
    rnd = random.Random(7); band = max(1, n // 32)
    for y in list(range(max(1, n // 16), n // 6, band)) + list(range(n - n // 6, n - max(1, n // 16), band)):
        d.line([(n // 10, y), (n - n // 10 - 1, y)], fill=C(rnd.choice([LBLUE, CYAN, PURPLE, LBLUE, BLUE])))
    s = scroll(int(n * 0.86), 'SEI'); im.alpha_composite(s, ((n - s.width) // 2, (n - s.height) // 2 + n // 64))
    return im

def raster(img, y0, y1, seed, h=4):
    d = ImageDraw.Draw(img); rnd = random.Random(seed); y = y0
    cols = [LBLUE, CYAN, BLUE, PURPLE, YELLOW, RED, LGREEN, PINK]
    while y < y1:
        hh = rnd.choice([h, h, 2 * h, 3 * h]); d.rectangle([0, y, img.width - 1, min(y1, y + hh) - 1], fill=C(rnd.choice(cols))); y += hh

def banner(w, h, path, sub=True):
    im = Image.new('RGBA', (w, h), C(BLUE))
    border = h // 8
    raster(im, 0, border, 1, max(2, h // 160)); raster(im, h - border, h, 2, max(2, h // 160))
    d = ImageDraw.Draw(im)
    d.rectangle([0, border, w - 1, h - border - 1], fill=C(BLUE))
    # a C64-style screen panel
    m = w // 14
    d.rectangle([m, border + h // 16, w - m - 1, h - border - h // 16 - 1], fill=C(PURPLE), outline=C(LBLUE), width=max(2, h // 160))
    ic = scroll(int(h * 0.55), 'SEI'); iy = (h - ic.height) // 2
    im.alpha_composite(ic, (m + h // 16, iy))
    tx = m + h // 16 + ic.width + h // 20
    avail = w - m - h // 16 - tx
    title = "FLIMBO'S QUEST"
    sc = max(2, min(avail // text_w(title, 1), h // 40))
    ty = h // 2 - (7 * sc) // 2 - (h // 12 if sub else 0)
    text(im, tx, ty, title, YELLOW, sc, shadow=BLACK)
    if sub:
        lines = ["UNOFFICIAL PC PORT", "CYCLE-EXACT C64 RECOMP"]
        s2 = max(2, min(sc // 2, h // 90))
        for i, line in enumerate(lines):
            text(im, tx + sc // 2, ty + 7 * sc + h // 14 + i * (10 * s2), line, LBLUE if i == 0 else CYAN, s2, shadow=BLACK)
    im.convert('RGB').save(path)

def main():
    os.makedirs(OUT, exist_ok=True)
    sizes = [16, 24, 32, 48, 64, 128, 256]
    imgs = {n: icon(n) for n in sizes}
    for n, im in imgs.items(): im.save(os.path.join(OUT, f'icon_{n}.png'))
    imgs[256].save(os.path.join(OUT, 'flimbo.ico'), sizes=[(n, n) for n in sizes])
    banner(1280, 640, os.path.join(OUT, 'social_preview.png'))
    banner(1280, 320, os.path.join(OUT, 'readme_banner.png'))
    # window icon for SDL (the .exe icon comes from flimbo.ico via src/flimbo.rc)
    im = imgs[64]; px = im.load()
    with open(os.path.join(ROOT, 'src', 'frontend', 'icon_data.h'), 'w') as f:
        f.write('/* generated by tools/make_art.py: 64x64 RGBA window icon (original artwork) */\n')
        f.write('static const unsigned char flimbo_icon_rgba[64 * 64 * 4] = {\n')
        for y in range(64):
            f.write('    ' + ','.join('%d,%d,%d,%d' % px[x, y] for x in range(64)) + ',\n')
        f.write('};\n')
    print('written to', OUT)

if __name__ == '__main__': main()
