#!/usr/bin/env python3
"""Dessine tous les sprites pixel art et genere src/assets.h + ICON0/PIC1.
Necessite Pillow.  Usage : python tools/gen_assets.py"""
import math, os, re
from PIL import Image, ImageDraw

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
# --- index de palette (identiques a gfx.h) ---
K = 1
N = lambda i: 2 + i      # neutres 0..7
SKY = lambda i: 16 + i   # 0..15
CH = lambda i: 32 + i    # chrome 0..7
A = lambda i: 40 + i     # magenta
B = lambda i: 48 + i     # cyan
Y = lambda i: 56 + i     # ambre
R = lambda i: 64 + i     # rouge
G = lambda i: 72 + i     # vert
T = lambda i: 80 + i     # bitume
C = lambda i: 88 + i     # carrosserie

def ramp(stops, n):
    out = []
    for i in range(n):
        t = i / (n - 1) * (len(stops) - 1)
        k = min(int(t), len(stops) - 2); f = t - k
        out.append(tuple(round(a + (b - a) * f) for a, b in zip(stops[k], stops[k + 1])))
    return out

def h(s): return tuple(int(s[i:i+2], 16) for i in (0, 2, 4))

def palette(sky, accA, accB, car):
    p = [(0, 0, 0)] * 256
    p[1] = h('0a0714')
    def put(base, cols):
        for i, c in enumerate(cols): p[base + i] = c
    put(2, [h(x) for x in ('171230', '28204a', '40366b', '655c8f', '8f89b3', 'b9b6d3', 'dedded', 'ffffff')])
    put(16, ramp([h(x) for x in sky], 16))
    put(32, [h(x) for x in ('2a1c3c', '7a4a3a', 'd89a5c', 'fff0c8', '2c3f86', '5c86d0', 'a8d4f6', 'ffffff')])
    put(40, ramp([h(x) for x in accA], 8))
    put(48, ramp([h(x) for x in accB], 8))
    put(56, ramp([h(x) for x in ('3a1e0a', 'a85010', 'f8a818', 'ffe878')], 8))
    put(64, ramp([h(x) for x in ('2c0614', '98102c', 'f03038', 'ff9c80')], 8))
    put(72, ramp([h(x) for x in ('06241c', '10704a', '38c860', 'c8ff90')], 8))
    put(80, ramp([h(x) for x in ('1c1a2a', '3a3848', '5c5a68', '84828c')], 8))
    put(88, ramp([h(x) for x in car], 8))
    return p

SKIES = {'sunset': ('140c3c', '3c1464', '8c1c78', 'e04468', 'fc9048', 'ffdc78')}
CAR_RED = ('22060e', '5c0c1c', 'a41424', 'dc2430', 'ff7058', 'ffd0b8')
PAL = palette(SKIES['sunset'], ('3a0838', 'a01878', 'f848a0', 'ffb8e0'),
              ('06203c', '0c6c8c', '20c8cc', 'b8fff0'), CAR_RED)

class Spr:
    def __init__(s, w, hh):
        s.im = Image.new('P', (w, hh), 0); s.d = ImageDraw.Draw(s.im); s.w = w; s.h = hh
    def half(s, pts, c, outline=None):           # polygone + miroir
        s.d.polygon(pts, fill=c, outline=outline if outline is not None else c)
        s.d.polygon([(s.w - 1 - x, y) for x, y in pts], fill=c, outline=outline if outline is not None else c)
    def hline(s, x0, x1, y, c): s.half([(x0, y), (x1, y)], c)
    def outline(s, c=K):
        src = s.im.copy().load(); px = s.im.load()
        for y in range(s.h):
            for x in range(s.w):
                if src[x, y] == 0 and any(0 <= x+a < s.w and 0 <= y+b < s.h and src[x+a, y+b]
                                          for a, b in ((1,0),(-1,0),(0,1),(0,-1))): px[x, y] = c

def wheel_pair(s, x0, x1, y0, y1):
    s.half([(x0, y0), (x1, y0), (x1, y1 - 1), (x1 - 1, y1), (x0 + 1, y1), (x0, y1 - 1)], K)
    s.half([(x0 + 2, y1 - 2), (x1 - 2, y1 - 2)], T(1))

def car_rear():
    w, hh = 92, 46; s = Spr(w, hh); m = w // 2 - 1 + 1
    s.half([(m, 43), (9, 43), (12, 45), (m, 45)], K)                      # ombre
    wheel_pair(s, 8, 20, 32, 45)
    # pavillon et montants
    s.half([(m, 2), (32, 2), (27, 4), (17, 17), (m, 17)], C(3))
    s.hline(33, m, 2, C(6)); s.hline(29, m, 3, C(5))
    # lunette arriere bulle
    s.half([(m, 5), (31, 5), (22, 16), (m, 16)], B(0))
    s.half([(m, 6), (32, 6), (30, 8), (m, 8)], B(1))
    s.half([(m, 12), (27, 12), (23, 16), (m, 16)], K)
    for i in range(5):                                                   # reflets diagonaux
        s.d.line([(36 + i, 14), (43 + i, 6)], fill=B(2 if i in (0, 4) else 3))
    s.d.line([(58, 14), (64, 7)], fill=B(2))
    # epaules / hayon
    s.half([(m, 17), (17, 17), (9, 20), (6, 24), (m, 24)], C(4))
    s.hline(18, m, 17, C(6)); s.hline(13, m, 18, C(5))
    # becquet
    s.half([(m, 14), (25, 14), (22, 15), (21, 17), (m, 17)], C(4)); s.hline(25, m, 14, C(7)); s.hline(22, m, 17, C(1))
    s.half([(44, 15), (47, 15)], R(6)); s.half([(43, 15), (44, 15)], R(7))
    # flancs
    s.half([(m, 24), (6, 24), (5, 28), (5, 34), (7, 38), (m, 38)], C(3))
    # bandeau de feux pleine largeur
    s.half([(m, 22), (9, 22), (7, 25), (7, 29), (m, 29)], K)
    s.half([(28, 23), (10, 23), (8, 25), (8, 28), (28, 28)], R(3))
    s.half([(27, 23), (11, 23), (10, 24), (27, 24)], R(5))
    s.half([(17, 25), (9, 25), (9, 27), (17, 27)], R(6))
    s.half([(24, 25), (19, 25), (19, 27), (24, 27)], Y(5))
    s.half([(m, 23), (30, 23), (30, 28), (m, 28)], R(1)); s.hline(30, m, 23, R(2))

    letters = {'P': ('111', '101', '111', '100'), 'R': ('110', '101', '110', '101'), 'O': ('111', '101', '101', '111'),
               'B': ('110', '111', '101', '111'), 'E': ('111', '110', '100', '111')}
    x = m - 10
    for ch in 'PROBE':
        for j, row in enumerate(letters[ch]):
            for i, v in enumerate(row):
                if v == '1': s.im.putpixel((x + i, 24 + j), N(6))
        x += 4
    # bouclier
    s.hline(6, m, 30, C(5)); s.hline(5, m, 31, C(4))
    s.half([(m, 35), (6, 35), (7, 38), (11, 40), (m, 40)], C(1)); s.hline(6, m, 35, C(2))
    s.half([(m, 31), (36, 31), (36, 36), (m, 36)], K)                     # plaque
    s.half([(m, 32), (37, 32), (37, 35), (m, 35)], Y(5))
    for x in (40, 42, 45, 47, 50, 52): s.d.line([(x, 33), (x, 34)], fill=K)
    s.half([(m, 40), (22, 40), (25, 42), (m, 42)], T(0))
    s.d.rectangle((66, 40, 71, 42), fill=CH(6)); s.d.rectangle((67, 41, 70, 41), fill=K)  # echappement
    s.outline(); return s

def car_front():
    w, hh = 112, 52; s = Spr(w, hh); m = w // 2
    s.half([(m, 49), (12, 49), (15, 51), (m, 51)], K)
    wheel_pair(s, 9, 23, 36, 51)
    s.half([(m, 1), (38, 1), (33, 3), (22, 18), (m, 18)], C(3)); s.hline(39, m, 1, C(6)); s.hline(35, m, 2, C(5))
    s.half([(m, 4), (37, 4), (25, 17), (m, 17)], B(0)); s.half([(m, 5), (38, 5), (34, 9), (m, 9)], B(1))
    for i in range(7): s.d.line([(40 + i, 16), (52 + i, 4)], fill=B(3 if 0 < i < 6 else 2))
    for i in range(2): s.d.line([(70 + i, 16), (79 + i, 7)], fill=B(2))
    s.d.line([(45, 17), (60, 14)], fill=K); s.d.line([(66, 17), (81, 14)], fill=K)     # essuie-glaces
    s.half([(21, 14), (13, 14), (11, 16), (12, 19), (21, 19)], C(4)); s.hline(13, 20, 14, C(6))   # retros
    # capot plongeant
    s.half([(m, 18), (23, 18), (13, 24), (9, 30), (m, 33)], C(4))
    s.half([(m, 18), (40, 18), (32, 31), (m, 32)], C(5)); s.hline(26, m, 18, C(6))
    s.half([(48, 20), (45, 29)], C(6))
    s.half([(m, 30), (8, 30), (6, 34), (6, 40), (10, 45), (m, 45)], C(3)); s.hline(9, m, 30, C(6)); s.hline(8, m, 31, C(5))
    # trappes de phares
    s.half([(34, 22), (17, 22), (13, 29), (33, 29)], C(3)); s.half([(33, 23), (18, 23), (15, 28), (32, 28)], C(4))
    # bouche, antibrouillards, clignotants
    s.half([(m, 37), (36, 37), (33, 42), (m, 42)], K); s.hline(36, m, 39, T(2)); s.hline(35, m, 41, T(1))
    s.half([(30, 37), (19, 37), (19, 41), (28, 41)], K); s.half([(27, 38), (21, 38), (21, 40), (27, 40)], Y(4)); s.hline(22, 25, 38, Y(7))
    s.half([(17, 35), (8, 35), (8, 38), (15, 38)], Y(3)); s.hline(9, 15, 35, Y(5))
    s.half([(m, 43), (12, 43), (14, 46), (m, 46)], C(1))
    s.half([(m, 33), (51, 33), (51, 35), (m, 35)], CH(5)); s.hline(52, m, 33, CH(7))     # badge neutre
    s.half([(m, 46), (18, 46), (20, 48), (m, 48)], T(0))
    s.outline(); return s

def popup():                                                               # phare escamotable
    s = Spr(22, 12)
    s.d.polygon([(3, 0), (18, 0), (21, 3), (21, 11), (0, 11), (0, 3)], fill=C(4)); s.d.line([(3, 0), (18, 0)], fill=C(7)); s.d.line([(2, 1), (19, 1)], fill=C(5))
    s.d.rectangle((2, 3, 19, 11), fill=K); s.d.rectangle((3, 4, 18, 10), fill=N(5)); s.d.rectangle((4, 4, 17, 6), fill=N(7))
    for x in (7, 10, 14): s.d.line([(x, 4), (x, 10)], fill=N(4))
    return s

def popup_on():
    s = popup(); s.d.rectangle((3, 4, 18, 10), fill=Y(7)); s.d.rectangle((6, 5, 15, 9), fill=N(7)); return s

def palm():
    s = Spr(40, 64); d = s.d
    for y in range(18, 64):
        x = 19 + round(5 * math.sin((y - 18) / 46 * 1.6)) - 2
        wd = 2 + (y > 40) + (y > 58); d.line([(x, y), (x + wd, y)], fill=A(1) if y % 4 else A(0)); s.im.putpixel((x + wd, y), A(3))
    cx, cy = 18, 17
    for ang, ln, dr in ((-165, 17, 9), (-140, 17, 6), (-108, 14, 3), (-72, 14, 3), (-40, 17, 6), (-15, 18, 9), (15, 13, 8), (165, 13, 8)):
        px0 = py0 = None
        for i in range(ln + 1):
            t = i / ln; a = math.radians(ang)
            x = cx + math.cos(a) * ln * 1.08 * t; y = cy + math.sin(a) * ln * t + dr * t * t * 1.5
            th = max(1, round(3.4 * (1 - t)))
            d.line([(x, y), (x, y + th)], fill=G(2) if ang in (-140, -72, -15, 165) else G(1))
            s.im.putpixel((max(0, min(39, round(x))), max(0, min(63, round(y)))), G(4) if i % 3 else G(3))
    d.rectangle((16, 17, 18, 19), fill=Y(2)); d.rectangle((20, 18, 21, 20), fill=Y(1))
    s.outline(); return s

def sign():
    s = Spr(34, 34); d = s.d
    d.rectangle((6, 18, 8, 33), fill=N(3)); d.rectangle((25, 18, 27, 33), fill=N(3))
    d.rectangle((0, 0, 33, 19), fill=K); d.rectangle((1, 1, 32, 18), fill=B(3)); d.rectangle((2, 2, 31, 17), fill=B(1))
    for x in (6, 14, 22):
        for i in range(5):
            d.line([(x + i, 5 + i), (x + i + 2, 5 + i)], fill=Y(6)); d.line([(x + i, 14 - i), (x + i + 2, 14 - i)], fill=Y(6))
    return s

def lamp():
    s = Spr(26, 70); d = s.d
    d.rectangle((20, 4, 22, 69), fill=N(2)); d.line([(22, 4), (22, 69)], fill=N(4)); d.polygon([(22, 3), (6, 0), (4, 2), (22, 6)], fill=N(3))
    d.rectangle((2, 2, 10, 4), fill=N(4)); d.rectangle((3, 4, 9, 5), fill=Y(7)); s.outline(); return s

def skyline():
    s = Spr(240, 30); d = s.d; import random; rnd = random.Random(1994); x = 0
    while x < 240:
        w = rnd.choice((8, 10, 12, 14, 18)); hh = rnd.randint(6, 20) if rnd.random() < .8 else rnd.randint(20, 28)
        c = rnd.choice((0, 1)); d.rectangle((x, 30 - hh, x + w - 1, 29), fill=SKY(1 + c)); d.line([(x, 30 - hh), (x, 29)], fill=SKY(3 + c))
        if hh > 19: d.line([(x + w // 2, 30 - hh - 3), (x + w // 2, 30 - hh)], fill=SKY(3))
        for yy in range(32 - hh, 29, 3):
            for xx in range(x + 2, x + w - 2, 3):
                if rnd.random() < .42: s.im.putpixel((min(239, xx), yy), rnd.choice((Y(5), Y(6), A(5), B(5))))
        x += w
    return s

ICONS = {  # 11x11 ; # = couleur 1, o = couleur 2
 'prev': ['.#.......#.', '.#......##.', '.#.....###.', '.#...#####.', '.#.#######.', '.#########.', '.#.#######.', '.#...#####.', '.#.....###.', '.#......##.', '.#.......#.'],
 'play': ['..#........', '..###......', '..####.....', '..######...', '..#######..', '..#########', '..#######..', '..######...', '..####.....', '..###......', '..#........'],
 'pause': ['...........', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '...........'],
 'sat': ['##.......##', '###.....###', '.###.#.###.', '..#.###.#..', '...#####...', '....###....', '...#.#.#...', '..#..#..#..', '.....#.....', '...#####...', '...........'],
 'fuel': ['.######....', '.#oooo#.#..', '.#oooo#..#.', '.#oooo#..##', '.######..##', '.######.#.#', '.######.#.#', '.######.#.#', '.########.#', '.######.##.', '########...'],
 'cd': ['...#####...', '..#ooo###..', '.#oo#####..'.replace('..', '#.', 1) if 0 else '.#oo#####o.', '#oo######o#', '#o###.###o#', '####...####', '#o###.###o#', '#o######oo#', '.o#####oo#.', '..###ooo#..', '...#####...'],
 'flag': ['.##........', '.########..', '.#o#o#o##..', '.##o#o#o#..', '.#o#o#o##..', '.##o#o#o#..', '.########..', '.##........', '.##........', '.##........', '####.......'],
 'straight': ['.....#.....', '....###....', '...#####...', '..#######..', '.#########.', '....###....', '....###....', '....###....', '....###....', '....###....', '....###....'],
 'slight': ['....#######', '.....######', '......#####', '.....######', '....###.###', '...###...##', '..###.....#', '..###......', '..###......', '..###......', '..###......'],
 'turn': ['......#....', '......##...', '.########..', '.#########.', '.########..', '.###..##...', '.###..#....', '.###.......', '.###.......', '.###.......', '.###.......'],
 'sharp': ['.###.......', '.####...#..', '.######.##.', '.###.#####.', '.###..####.', '.###.#####.', '.###.......', '.###.......', '.###.......', '.###.......', '.###.......'],
 'uturn': ['..######...', '.########..', '.###..###..', '.###..###..', '.###..###..', '.###.#####.', '.###..###..', '.###...#...', '.###.......', '.###.......', '.###.......'],
 'round': ['....#####..', '...##...##.', '..##.....##', '..##.....##', '..##.....##', '...##...##.', '....#####..', '.....###...', '.....###...', '.....###...', '.....###...'],
}

# mini police 3x5 (capitales, chiffres, signes)
MINI = {
 'A':'757 55','B':'656 56','C':'744 47','D':'655 56','E':'746 47','F':'746 44','G':'745 57','H':'557 55','I':'722 27','J':'111 57',
 'K':'556 55','L':'444 47','M':'577 55','N':'655 55','O':'755 57','P':'757 44','Q':'755 71','R':'756 55','S':'747 17','T':'722 22',
 'U':'555 57','V':'555 52','W':'557 75','X':'552 55','Y':'557 22','Z':'712 47','0':'755 57','1':'262 27','2':'717 47','3':'717 17',
 '4':'557 11','5':'747 17','6':'747 57','7':'711 22','8':'757 57','9':'757 17','.':'000 02','-':'007 00',':':'020 20','/':'112 44',
 '%':'512 45',"'":'220 00','(':'244 42',')':'211 12','+':'027 20','!':'222 02','?':'712 02','>':'421 24','<':'124 21',',':'000 24',
 '*':'525 20','=':'070 70','#':'575 75','&':'252 53','_':'000 07'}

def parse_font(path, n):
    t = open(path, encoding='utf-8').read(); t = t[t.index('= {'):]
    rows = re.findall(r'\{([^{}]*)\}', t); return [[int(v, 16) for v in re.findall(r'0x([0-9A-Fa-f]{2})', r)] for r in rows[:n]]

def icon_sprite(rows, c1=N(7), c2=N(3)):
    s = Spr(11, 11)
    for y, r in enumerate(rows):
        for x, ch in enumerate(r[:11]):
            if ch != '.': s.im.putpixel((x, y), c1 if ch == '#' else c2)
    return s

def rgb(im):
    q = im.copy(); q.putpalette([v for c in PAL for v in c]); return q.convert('RGB')

FONT = None
def text(im, x, y, st, col, scale=1, grad=None):
    for ch in st:
        g = FONT[ord(ch)]
        for j in range(8):
            for i in range(8):
                if g[j] >> i & 1:
                    c = grad(j * scale) if grad else col
                    for b in range(scale):
                        cc = grad(j * scale + b) if grad else col
                        for a in range(scale):
                            if 0 <= x+i*scale+a < im.width and 0 <= y+j*scale+b < im.height: im.putpixel((x + i * scale + a, y + j * scale + b), cc)
        x += 8 * scale

def scene(w, hh, hor):
    im = Image.new('P', (w, hh), 0); bayer = ((0, 2), (3, 1))
    for y in range(hor):
        for x in range(w):
            v = y / hor * 15; f = v - int(v); im.putpixel((x, y), SKY(min(15, int(v) + (f * 4 > bayer[y & 1][x & 1] + .5))))
    d = ImageDraw.Draw(im); cx = w // 2; r = hor * 5 // 11
    for y in range(-r, r + 1):
        if y > 0 and (y // 2) % 3 == 0: continue
        e = int(math.sqrt(r * r - y * y)); yy = hor - r // 2 + y
        if yy < hor: d.line([(cx - e, yy), (cx + e, yy)], fill=Y(7 - min(3, (y + r) * 4 // (2 * r + 1))))
    sk = SPR['skyline'].im
    for x in range(w):
        for y in range(30):
            v = sk.getpixel((x % 240, y))
            if v: im.putpixel((x, hor - 30 + y), v)
    for y in range(hor, hh):
        z = (hh - hor) / (y - hor + 1.5); st = int(z * 2.2) & 1; half = (y - hor) * w * .0078 * 80 / max(1, hh - hor) * .62 + 3
        for x in range(w):
            dx = abs(x - cx)
            c = (A(1) if st else A(0)) if dx > half * 1.1 else (N(7) if st else R(5)) if dx > half else N(7) if dx < half * .03 and st else T(2 + st)
            im.putpixel((x, y), c)
    return im

def paste(im, spr, x, y):
    for j in range(spr.h):
        for i in range(spr.w):
            v = spr.im.getpixel((i, j))
            if v and 0 <= x+i < im.width and 0 <= y+j < im.height: im.putpixel((x + i, y + j), v)

CHG = lambda n: (lambda y: CH([7, 6, 6, 5, 4, 0, 1, 2, 3, 3][min(9, y * 10 // n)]))

def title(im, x, y, st, scale):
    for dx in (-1, 0, 1, 2):
        for dy in (-1, 0, 1, 2): text(im, x + dx, y + dy, st, K if (dx, dy) != (2, 2) else A(3), scale)
    text(im, x, y, st, 0, scale, CHG(8 * scale - scale))

def main():
    global FONT, SPR
    basic = parse_font(os.path.join(ROOT, 'tools/font8x8_basic.h'), 128); ext = parse_font(os.path.join(ROOT, 'tools/font8x8_ext_latin.h'), 96)
    assert len(basic) == 128 and len(ext) == 96
    FONT = basic + [[0] * 8] * 32 + ext
    SPR = {'car_rear': car_rear(), 'car_front': car_front(), 'popup': popup(), 'popup_on': popup_on(), 'palm': palm(), 'sign': sign(), 'lamp': lamp(), 'skyline': skyline()}
    out = ['/* Genere par tools/gen_assets.py - ne pas modifier */', '#pragma once', 'typedef struct { short w, h; const unsigned char *px; } Sprite;']
    out.append('static const unsigned char font8[256][8] = {' + ','.join('{' + ','.join(map(str, g)) + '}' for g in FONT) + '};')
    mini = [[0] * 5 for _ in range(128)]
    for ch, v in MINI.items(): mini[ord(ch)] = [int(c) for c in v.replace(' ', '')]
    out.append('static const unsigned char font3[128][5] = {' + ','.join('{' + ','.join(map(str, g)) + '}' for g in mini) + '};')
    for n, rows in ICONS.items():
        assert len(rows) == 11 and all(len(r) == 11 for r in rows), n
        SPR['ic_' + n] = icon_sprite(rows)
    for n, s in SPR.items():
        out.append(f'static const unsigned char {n}_px[] = {{' + ','.join(map(str, s.im.tobytes())) + '};')
        out.append(f'static const Sprite spr_{n} = {{{s.w},{s.h},{n}_px}};')
    out.append('static const unsigned char base_pal[256][3] = {' + ','.join('{%d,%d,%d}' % c for c in PAL) + '};')
    open(os.path.join(ROOT, 'src/assets.h'), 'w', newline='\n').write('\n'.join(out) + '\n')
    # XMB
    pic = scene(240, 136, 76); paste(pic, SPR['palm'], 8, 50); paste(pic, SPR['palm'], 196, 46); paste(pic, SPR['car_rear'], 74, 84)
    title(pic, 40, 10, 'PROBE', 4) if 0 else title(pic, 18, 10, 'PROBE', 5)
    rgb(pic).resize((480, 272), Image.NEAREST).save(os.path.join(ROOT, 'PIC1.PNG'))
    ic = Image.new('P', (144, 80)); sc = scene(144, 80, 44); ic.paste(sc); paste(ic, SPR['car_rear'], 26, 34); title(ic, 12, 5, 'PROBE', 3)
    rgb(ic).save(os.path.join(ROOT, 'ICON0.PNG'))
    sheet = Image.new('P', (240, 300), N(2)); x = y = rowh = 0
    for n, s in SPR.items():
        if x + s.w > 240: x = 0; y += rowh + 2; rowh = 0
        paste(sheet, s, x, y); x += s.w + 3; rowh = max(rowh, s.h)
    return rgb(sheet), rgb(pic)

if __name__ == '__main__':
    import sys
    sheet, pic = main()
    if len(sys.argv) > 1: sheet.resize((960, 1200), Image.NEAREST).save(sys.argv[1])
