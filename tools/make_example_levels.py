#!/usr/bin/env python3
"""Draw two example custom levels for the mods folder, from scratch (no game or editor data).

    python3 tools/make_example_levels.py OUTDIR [--preview]

Writes OUTDIR/The Elder Kingdom/level1.{lv,ch,co} and OUTDIR/Mega Mall/level2.{lv,ch,co}, in the format the
original level editor saves (see docs/MODS.md), and with --preview a PNG of each level.

How a level is built here: everything is drawn on a pixel canvas in C64 multicolour pixels (4 per tile across,
8 down; value 0 = background, 1 = multicolour 1, 2 = multicolour 2, 3 = the tile's own colour), then cut into
tiles, with repeats shared. The parallax background is cut differently: the game scrolls it by shifting a
range of tiles as one long strip, so each of its rows gets consecutive tile numbers, led by a spare copy of the
row's last tile so the shifted-in edge wraps round seamlessly.

What a replaced level keeps from the original (it is not in the editor's files): its creatures and items, and
16 standing spots, the last of which is the shop door. Each map below puts a platform under every spot and a
door at the shop. Those spots, and the tile range the game shifts for the parallax, are listed per level.
"""
import os, sys, random

W, H = 400, 18            # map, tiles
PW, PH = 220, 10          # parallax, tiles; its rows sit behind map rows 6..15 where the map has tile 0
ANIMATED = {254, 255}     # the game animates these itself

PALETTE = [0x000000, 0xFFFFFF, 0x883932, 0x67B6BD, 0x8B3F96, 0x55A049, 0x40318D, 0xBFCE72,
           0x8B5429, 0x574200, 0xB86962, 0x505050, 0x787878, 0x94E089, 0x7869C4, 0x9F9F9F]
BLACK, WHITE, RED, CYAN, PURPLE, GREEN, BLUE, YELLOW = range(8)
ORANGE, BROWN, LIGHTRED, DGREY, GREY, LGREEN, LBLUE, LGREY = range(8, 16)


class Canvas:
    """pixels in multicolour units: x 0..4*w-1, y 0..8*h-1; colour (0-7) and 'solid' per tile"""
    def __init__(s, w, h):
        s.w, s.h = w, h
        s.px = [[0] * (4 * w) for _ in range(8 * h)]
        s.col = [[0] * w for _ in range(h)]
        s.solid = [[False] * w for _ in range(h)]

    def pset(s, x, y, v):
        if 0 <= x < 4 * s.w and 0 <= y < 8 * s.h: s.px[y][x] = v

    def rect(s, x0, y0, x1, y1, v):          # pixel rectangle, inclusive-exclusive
        for y in range(max(0, y0), min(8 * s.h, y1)):
            row = s.px[y]
            for x in range(max(0, x0), min(4 * s.w, x1)): row[x] = v

    def tiles(s, c0, r0, c1, r1, colour=None, solid=None):   # tile-area attributes
        for r in range(max(0, r0), min(s.h, r1)):
            for c in range(max(0, c0), min(s.w, c1)):
                if colour is not None: s.col[r][c] = colour
                if solid is not None: s.solid[r][c] = solid

    def tile_bitmap(s, c, r):
        return tuple(tuple(s.px[r * 8 + y][c * 4:c * 4 + 4]) for y in range(8))


def encode(bitmap):
    return bytes((p[0] << 6) | (p[1] << 4) | (p[2] << 2) | p[3] for p in bitmap)


class Level:
    def __init__(s, name, slot, spots, par_range, colours):
        s.name, s.slot, s.spots, s.par_range, s.colours = name, slot, spots, par_range, colours
        s.fg = Canvas(W, H)
        s.par = Canvas(PW, PH)
        s.par_rows = {}           # parallax row -> period in tiles (rows not listed stay tile 0)
        s.rng = random.Random(slot * 7919)

    # ------------------------------------------------------------------ build the three files
    def build(s):
        p0, p1 = s.par_range
        chars = [bytes(8)] * 256
        colour = [8] * 256
        solid = [False] * 256
        # parallax first: consecutive tiles from p0, each row led by a copy of its last tile
        par_map = [[0] * PW for _ in range(PH)]
        nxt = p0
        for r in sorted(s.par_rows):
            period = s.par_rows[r]
            strip = [(encode(s.par.tile_bitmap(c, r)), s.par.col[r][c]) for c in range(period)]
            seq = [strip[-1]] + strip
            if nxt + len(seq) > p1: raise SystemExit(f"{s.name}: parallax needs more than {p1 - p0} tiles")
            for i, (bm, cl) in enumerate(seq):
                chars[nxt + i] = bm; colour[nxt + i] = 8 + cl
            first = nxt + 1
            for c in range(PW): par_map[r][c] = first + (c % period)
            nxt += len(seq)
        s.par_used = nxt - p0
        # foreground: share identical tiles; tile 0 is empty (shows the parallax / background)
        pool = [i for i in range(1, 256) if not (p0 <= i < p1) and i not in ANIMATED]
        seen = {}
        mp = bytearray(W * H)
        for r in range(H):
            for c in range(W):
                bm = encode(s.fg.tile_bitmap(c, r)); cl = s.fg.col[r][c]; so = s.fg.solid[r][c]
                if not so and bm == bytes(8): mp[r * W + c] = 0; continue
                key = (bm, cl if bm != bytes(8) and any(((b >> k) & 3) == 3 for b in bm for k in (0, 2, 4, 6)) else 0, so)
                if key not in seen:
                    if not pool: raise SystemExit(f"{s.name}: more than {len(seen)} different tiles")
                    i = pool.pop(0); seen[key] = i
                    chars[i] = bm; colour[i] = 8 + key[1]; solid[i] = so
                mp[r * W + c] = seen[key]
        s.fg_used = len(seen)
        lv = bytes(mp) + bytes(v for row in par_map for v in row) + bytes(s.colours) + bytes([p0, p1])
        ch = b"".join(chars)
        co = bytes(colour) + bytes(0x80 if x else 0 for x in solid)
        s.files = (lv, ch, co, mp, par_map, chars, colour)
        return s

    def write(s, outdir):
        d = os.path.join(outdir, s.name); os.makedirs(d, exist_ok=True)
        lv, ch, co = s.files[:3]
        for ext, data, addr in (("lv", lv, 0x2000), ("ch", ch, 0xC800), ("co", co, 0xC400)):
            with open(os.path.join(d, f"level{s.slot}.{ext}"), "wb") as f:
                f.write(bytes([addr & 255, addr >> 8]) + data)     # as the editor saves: load address first
        return d

    def preview(s, path, scroll=0):
        from PIL import Image
        lv, ch, co, mp, par_map, chars, colour = s.files
        mc1, mc2, bg = s.colours[0], s.colours[1], s.colours[2]
        img = Image.new("RGB", (W * 8, H * 8))
        pix = img.load()
        for r in range(H):
            for c in range(W):
                t = mp[r * W + c]
                if t == 0 and 6 <= r < 16: t = par_map[r - 6][(c + scroll) % PW]
                cc = colour[t] & 7
                for y in range(8):
                    b = chars[t][y]
                    for k in range(4):
                        v = (b >> (6 - 2 * k)) & 3
                        rgb = PALETTE[[bg, mc1, mc2, cc][v]]
                        for dx in (0, 1): pix[c * 8 + k * 2 + dx, r * 8 + y] = ((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255)
        img.save(path)

    # ------------------------------------------------------------------ shared pieces
    def spot_platforms(s, draw_platform):
        for i, (x, y) in enumerate(s.spots):
            if y < 16: draw_platform(2 * x - 2, y, 6, i == 15)


# ====================================================================== The Elder Kingdom (replaces level 1)
def elder_kingdom():
    spots = [(6, 11), (19, 13), (45, 9), (51, 13), (67, 13), (81, 9), (88, 10), (110, 11), (121, 16), (130, 6),
             (138, 9), (156, 11), (172, 7), (184, 9), (43, 16), (99, 13)]
    # multicolour 1 = brown (earth, wood), 2 = grey (stone), background = light blue sky; same above and below
    L = Level("The Elder Kingdom", 1, spots, (135, 231), [BROWN, GREY, LBLUE, BROWN, GREY, LBLUE])
    fg, rng = L.fg, L.rng

    def stone_block(c0, r0, c1, r1, colour=BLACK):
        """grey ashlar with black mortar, offset courses"""
        fg.rect(4 * c0, 8 * r0, 4 * c1, 8 * r1, 2)
        for y in range(8 * r0, 8 * r1):
            if (y - 8 * r0) % 4 == 3: fg.rect(4 * c0, y, 4 * c1, y + 1, 3)
            else:
                off = 0 if ((y - 8 * r0) // 4) % 2 == 0 else 4
                for x in range(4 * c0 + off, 4 * c1, 8): fg.pset(x, y, 3)
        fg.tiles(c0, r0, c1, r1, colour=colour)

    def crenels(c0, c1, r):
        """battlements on top of a wall whose top row is r"""
        for c in range(c0, c1):
            if (c - c0) % 2 == 0:
                fg.rect(4 * c, 8 * r - 8, 4 * c + 4, 8 * r, 2)
                fg.rect(4 * c, 8 * r - 5, 4 * c + 4, 8 * r - 4, 3)
                fg.tiles(c, r - 1, c + 1, r, colour=BLACK)

    def tower(c, top, w=4, roof=RED):
        stone_block(c, top, c + w, 16)
        # a window
        fg.rect(4 * c + 2 * w - 1, 8 * top + 20, 4 * c + 2 * w + 1, 8 * top + 30, 0)
        # conical roof, two tiles high, in the tile colour
        for y in range(16):
            half = int((y + 1) * (2 * w + 1) / 16)
            mid = 4 * c + 2 * w
            fg.rect(mid - half, 8 * top - 16 + y, mid + half, 8 * top - 15 + y, 3)
        fg.tiles(c, top - 2, c + w, top, colour=roof)
        # pennant on a pole
        fg.rect(4 * c + 2 * w, 8 * top - 26, 4 * c + 2 * w + 1, 8 * top - 16, 1)
        for k in range(5): fg.rect(4 * c + 2 * w + 1, 8 * top - 26 + k, 4 * c + 2 * w + 1 + (5 - k), 8 * top - 25 + k, 3)
        fg.tiles(c + w // 2, top - 4, c + w // 2 + 2, top - 2, colour=YELLOW)

    def castle(c, w):
        stone_block(c, 10, c + w, 16)
        crenels(c, c + w, 10)
        # gate
        g = c + w // 2 - 1
        fg.rect(4 * g + 1, 8 * 12 + 2, 4 * g + 7, 8 * 16, 1)                    # a wooden gate
        for x in range(4 * g + 2, 4 * g + 6, 2): fg.rect(x, 8 * 12 + 4, x + 1, 8 * 16, 3)
        tower(c - 2, 6); tower(c + w - 2, 6, roof=PURPLE)

    def tree(c, height=6):
        top = 16 - height
        fg.rect(4 * c + 3, 8 * (top + 2), 4 * c + 9, 8 * 16, 1)                  # trunk
        for y in range(8 * (top + 2), 8 * 16, 3): fg.pset(4 * c + 4 + (y // 3) % 4, y, 0)
        cx, cy = 4 * c + 6, 8 * top + 10
        leaf = random.Random(1)                           # every tree's crown is the same shape
        for y in range(8 * top - 4, 8 * (top + 3)):
            for x in range(4 * c - 6, 4 * c + 19):
                d = ((x - cx) / 12.0) ** 2 + ((y - cy) / 13.0) ** 2
                if d < 1.0 - 0.15 * leaf.random():
                    fg.pset(x, y, 3 if (x * 7 + y * 3) % 5 else 1)
        fg.tiles(c - 2, top - 1, c + 5, top + 3, colour=GREEN)

    def platform(c, r, n, is_shop):
        """a stone ledge you can stand on, with a timber prop beneath"""
        fg.rect(4 * c, 8 * r, 4 * (c + n), 8 * r + 8, 2)
        fg.rect(4 * c, 8 * r, 4 * (c + n), 8 * r + 2, 3)                          # mossy top
        for x in range(4 * c, 4 * (c + n), 3): fg.pset(x, 8 * r + 5, 1)
        fg.tiles(c, r, c + n, r + 1, colour=GREEN, solid=True)
        if r < 15 and not is_shop:
            m = c + n // 2 - 1
            fg.rect(4 * m + 2, 8 * (r + 1), 4 * m + 6, 8 * 16, 1)
            fg.tiles(m, r + 1, m + 2, 16, colour=GREEN)
        if is_shop:                                                             # the wizard's cottage
            stone_block(c, r - 3, c + n, r, colour=PURPLE)
            fg.rect(4 * (c + 2), 8 * (r - 2), 4 * (c + 4), 8 * r, 0)            # door
            fg.rect(4 * (c + 2) + 1, 8 * (r - 2) + 1, 4 * (c + 4) - 1, 8 * r, 1)
            fg.pset(4 * (c + 4) - 2, 8 * (r - 1), 3)
            for y in range(12):                                                 # thatched roof
                half = 2 * n - y * 2 * n // 14
                fg.rect(4 * c + 2 * n - half - 2, 8 * (r - 3) - 1 - y, 4 * c + 2 * n + half + 2, 8 * (r - 3) - y, 3)
            fg.tiles(c - 1, r - 5, c + n + 1, r - 3, colour=YELLOW)
            # a star over the door
            sx, sy = 4 * (c + 3), 8 * (r - 3) - 9
            for dx, dy in ((0, 0), (-1, 0), (1, 0), (0, -1), (0, 1), (0, -2), (0, 2)): fg.pset(sx + dx, sy + dy, 1)

    # ground: grass on brown earth (row 16, solid), stones below (row 17)
    fg.rect(0, 8 * 16, 4 * W, 8 * 18, 1)
    fg.rect(0, 8 * 16, 4 * W, 8 * 16 + 2, 3)
    for x in range(0, 4 * W, 2): fg.pset(x, 8 * 16 + 2, 3)
    for c in range(W):                                    # stones, repeating every 4 tiles
        for x, y in (((c * 3) % 4, 2 + c % 4), ((c * 5 + 1) % 4, 6 - c % 3)): fg.pset(4 * c + x, 8 * 17 + y, 2)
    fg.tiles(0, 16, W, 18, colour=GREEN)
    fg.tiles(0, 16, W, 17, solid=True)

    # scenery, back to front
    for c in (30, 150, 262, 352): castle(c, 14)
    for c in range(8, W - 6, 23):
        if not any(cc - 6 <= c <= cc + 16 for cc in (30, 150, 262, 352)): tree(c, 6)
    L.spot_platforms(platform)

    # parallax: snowy mountains (rows 2..6, every 11 tiles), a dark forest line (rows 7..9)
    par = L.par
    for c in range(11 * 4):
        x = c
        h = 18 + 10 * abs(((x % 44) - 22) / 22.0) ** 1.5      # peak in the middle of each 44-pixel stretch
        top = int(8 * 2 + h)
        for y in range(top, 8 * 7):
            par.pset(x, y, 3 if y < top + 6 else 2)
    par.tiles(0, 2, 11, 7, colour=WHITE)
    for x in range(44):
        top = 8 * 7 + 3 + (2 if (x // 3) % 2 else 0) - (3 if x % 11 == 5 else 0)
        for y in range(top, 8 * 10): par.pset(x, y, 3 if (x + y) % 4 else 1)
    par.tiles(0, 7, 11, 10, colour=GREEN)
    for r in range(2, 10): L.par_rows[r] = 11
    return L


# ====================================================================== Mega Mall (replaces level 2)
def mega_mall():
    spots = [(2, 16), (24, 16), (40, 8), (52, 16), (72, 12), (85, 12), (92, 5), (104, 12), (112, 8), (124, 13),
             (138, 6), (147, 16), (154, 16), (173, 16), (188, 16), (82, 12)]
    # multicolour 1 = dark grey, 2 = grey, background = light grey (walls); same above and below
    L = Level("Mega Mall", 2, spots, (160, 239), [DGREY, GREY, LGREY, DGREY, GREY, LGREY])
    fg, rng = L.fg, L.rng
    signs = [RED, CYAN, PURPLE, YELLOW, GREEN]          # one colour per icon, so each sign repeats

    # ceiling: beams with lamps (rows 0..1)
    fg.rect(0, 0, 4 * W, 8 * 2, 1)
    fg.rect(0, 13, 4 * W, 16, 2)
    for c in range(0, W, 6):
        fg.rect(4 * c + 1, 4, 4 * c + 7, 10, 3)
    fg.tiles(0, 0, W, 2, colour=YELLOW)

    # floor: black and white chequer (row 16, solid), skirting (row 17)
    for c in range(W):
        for y in range(8):
            for x in range(4):
                fg.pset(4 * c + x, 8 * 16 + y, 3 if ((c + (y // 4)) % 2) == (x // 2) % 2 else 2)
    fg.rect(0, 8 * 16, 4 * W, 8 * 16 + 1, 1)
    fg.rect(0, 8 * 17, 4 * W, 8 * 18, 1)
    for x in range(0, 4 * W, 8): fg.rect(x, 8 * 17 + 3, x + 4, 8 * 17 + 4, 2)
    fg.tiles(0, 16, W, 18, colour=WHITE)
    fg.tiles(0, 16, W, 17, solid=True)

    def shopfront(c, w, sign, icon):
        fg.rect(4 * c, 8 * 5, 4 * (c + w), 8 * 16, 2)                             # wall
        fg.rect(4 * c, 8 * 6, 4 * (c + w), 8 * 8, 3)                              # sign band
        fg.tiles(c, 6, c + w, 8, colour=sign)
        # the icon on the sign, in white (multicolour... uses dark grey outline)
        mid = 4 * c + 2 * w
        if icon == "bag":
            fg.rect(mid - 5, 8 * 6 + 5, mid + 5, 8 * 8 - 2, 1)
            fg.rect(mid - 3, 8 * 6 + 2, mid - 2, 8 * 6 + 5, 1); fg.rect(mid + 2, 8 * 6 + 2, mid + 3, 8 * 6 + 5, 1)
        elif icon == "cup":
            fg.rect(mid - 4, 8 * 6 + 5, mid + 3, 8 * 8 - 3, 1); fg.rect(mid + 3, 8 * 6 + 7, mid + 5, 8 * 6 + 10, 1)
            fg.rect(mid - 3, 8 * 6 + 2, mid - 2, 8 * 6 + 4, 2); fg.rect(mid, 8 * 6 + 1, mid + 1, 8 * 6 + 4, 2)
        elif icon == "note":
            fg.rect(mid - 2, 8 * 6 + 2, mid - 1, 8 * 8 - 4, 1); fg.rect(mid + 3, 8 * 6 + 2, mid + 4, 8 * 8 - 6, 1)
            fg.rect(mid - 2, 8 * 6 + 2, mid + 4, 8 * 6 + 4, 1)
            fg.rect(mid - 4, 8 * 8 - 5, mid - 1, 8 * 8 - 3, 1); fg.rect(mid + 1, 8 * 8 - 7, mid + 4, 8 * 8 - 5, 1)
        elif icon == "shirt":
            fg.rect(mid - 3, 8 * 6 + 4, mid + 3, 8 * 8 - 2, 1); fg.rect(mid - 6, 8 * 6 + 3, mid + 6, 8 * 6 + 7, 1)
        else:  # "star"
            for d in range(-4, 5): fg.pset(mid + d, 8 * 7, 1); fg.pset(mid, 8 * 7 + d, 1)
            for d in range(-2, 3): fg.pset(mid + d, 8 * 7 + d, 1); fg.pset(mid + d, 8 * 7 - d, 1)
        # windows with glints, and a door
        for wc in range(c + 1, c + w - 1, 4):
            fg.rect(4 * wc, 8 * 9, 4 * wc + 12, 8 * 15, 3)                       # glass
            fg.rect(4 * wc, 8 * 9, 4 * wc + 12, 8 * 9 + 1, 1)
            for k in range(4): fg.pset(4 * wc + 2 + k, 8 * 10 + 4 - k, 0)
            fg.tiles(wc, 9, wc + 3, 15, colour=CYAN)
        d = c + w // 2 - 1
        fg.rect(4 * d, 8 * 11, 4 * d + 8, 8 * 16, 1)
        fg.rect(4 * d + 1, 8 * 11 + 1, 4 * d + 7, 8 * 16, 3)
        fg.rect(4 * d + 4, 8 * 11 + 1, 4 * d + 4 + 1, 8 * 16, 1)
        fg.tiles(d, 11, d + 2, 16, colour=BLACK)

    def pillar(c):
        fg.rect(4 * c, 8 * 2, 4 * c + 8, 8 * 16, 2)
        fg.rect(4 * c + 1, 8 * 2, 4 * c + 2, 8 * 16, 3)
        fg.rect(4 * c, 8 * 2, 4 * c + 8, 8 * 2 + 2, 1)
        fg.tiles(c, 2, c + 2, 16, colour=WHITE)

    def plant(c):
        fg.rect(4 * c + 1, 8 * 15, 4 * c + 7, 8 * 16, 1)                          # pot
        fg.tiles(c, 15, c + 2, 16, colour=RED)
        fg.rect(4 * c + 2, 8 * 15, 4 * c + 6, 8 * 15 + 2, 3)
        for y in range(8 * 12, 8 * 15):
            for x in range(4 * c - 2, 4 * c + 10):
                if ((x - 4 * c - 4) / 6.0) ** 2 + ((y - 8 * 13 - 4) / 10.0) ** 2 < 1 and (x * 5 + y * 3) % 7:
                    fg.pset(x, y, 3)
        fg.tiles(c - 1, 12, c + 3, 15, colour=GREEN)

    def escalator(c, r_top):
        """decoration: a moving staircase from the floor up to row r_top"""
        for i in range(16 - r_top):
            x0, y0 = 4 * (c + 2 * i), 8 * (15 - i)
            fg.rect(x0, y0, x0 + 8, y0 + 8, 2)
            fg.rect(x0, y0, x0 + 8, y0 + 1, 1)
            fg.tiles(c + 2 * i, 15 - i, c + 2 * i + 2, 16 - i, colour=BLACK)
            fg.rect(x0, y0 - 6, x0 + 8, y0 - 5, 1)                                # handrail

    def platform(c, r, n, is_shop):
        """a mezzanine slab with a glass rail; the shop one has the wizard's store on it"""
        fg.rect(4 * c, 8 * r, 4 * (c + n), 8 * r + 8, 2)
        fg.rect(4 * c, 8 * r, 4 * (c + n), 8 * r + 2, 3)
        fg.rect(4 * c, 8 * r + 7, 4 * (c + n), 8 * r + 8, 1)
        fg.tiles(c, r, c + n, r + 1, colour=WHITE, solid=True)
        if r < 15 and not is_shop:
            for pc in (c + 1, c + n - 2):
                fg.rect(4 * pc + 2, 8 * (r + 1), 4 * pc + 4, 8 * 16, 1)
                fg.tiles(pc, r + 1, pc + 1, 16, colour=WHITE)
        if is_shop:
            fg.rect(4 * c, 8 * (r - 4), 4 * (c + n), 8 * r, 2)
            fg.rect(4 * c, 8 * (r - 4), 4 * (c + n), 8 * (r - 3), 3)
            fg.tiles(c, r - 4, c + n, r - 3, colour=PURPLE)
            for k in range(0, 4 * n, 6):                                          # little stars on the sign
                fg.pset(4 * c + k + 2, 8 * (r - 4) + 3, 1); fg.pset(4 * c + k + 1, 8 * (r - 4) + 4, 1); fg.pset(4 * c + k + 3, 8 * (r - 4) + 4, 1)
            fg.rect(4 * (c + 2), 8 * (r - 3) + 2, 4 * (c + 4), 8 * r, 0)          # door
            fg.rect(4 * (c + 2) + 1, 8 * (r - 3) + 3, 4 * (c + 4) - 1, 8 * r, 3)
            fg.tiles(c + 2, r - 3, c + 4, r, colour=PURPLE)

    # the shops along the back, in threes, with open atrium gaps (where the parallax shows) holding
    # a short escalator and a plant
    x, k = 2, 0
    icons = ["bag", "cup", "note", "shirt", "star"]
    while x + 18 < W:
        shopfront(x, 18, signs[k % len(signs)], icons[k % len(icons)])
        pillar(x + 18)
        x += 20
        k += 1
        if k % 3 == 0 and x + 12 < W:
            escalator(x + 1, 12)
            plant(x + 10)
            x += 13
    L.spot_platforms(platform)

    # parallax: the floor above, seen across the atrium: shop windows (rows 4..6), a railing (rows 7..9)
    par = L.par
    for x in range(44):
        for y in range(8 * 4, 8 * 7):
            par.pset(x, y, 2)
        if 4 <= x % 22 <= 18:
            for y in range(8 * 4 + 3, 8 * 6 + 5): par.pset(x, y, 3 if (x // 2 + y // 4) % 5 else 1)
    par.tiles(0, 4, 11, 7, colour=BLUE)
    for x in range(44):
        for y in range(8 * 7, 8 * 10):
            yy = y - 8 * 7
            par.pset(x, y, 3 if yy < 2 or (x % 4 == 0 and yy < 16) else (1 if yy >= 18 else 0))
    par.tiles(0, 7, 11, 10, colour=WHITE)
    for r in range(4, 10): L.par_rows[r] = 11
    return L


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "example-levels"
    for make in (elder_kingdom, mega_mall):
        lvl = make().build()
        d = lvl.write(out)
        print(f"{lvl.name}: level {lvl.slot}, {lvl.fg_used} tiles + {lvl.par_used} parallax tiles -> {d}")
        if "--preview" in sys.argv: lvl.preview(os.path.join(out, f"{lvl.name} preview.png"))
