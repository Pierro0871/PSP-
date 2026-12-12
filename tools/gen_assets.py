#!/usr/bin/env python3
"""Dessine tous les sprites pixel art et genere src/assets.h + ICON0/PIC1.
Necessite Pillow et numpy.  Usage : python tools/gen_assets.py"""
import math, os, re
from PIL import Image, ImageDraw

import sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import probe_art, probe3d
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

def hills():                                                              # chaine de collines lointaine, raccord parfait sur 240 px
    s = Spr(240, 26)
    for x in range(240):
        a = x / 240 * 2 * math.pi; v = 13 + 5 * math.sin(a * 2 + 1) + 3 * math.sin(a * 5) + 2 * math.sin(a * 11 + 2) + 1.3 * math.sin(a * 23); y0 = round(26 - v)
        for y in range(y0, 26): s.im.putpixel((x, y), SKY(5) if y == y0 else SKY(4) if (y - y0 < 5 and (x + y) % 2) else SKY(3))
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
    import unicodedata
    ACC = {0x300: (0x0c, 0x18), 0x301: (0x18, 0x0c), 0x302: (0x1c, 0x36), 0x303: (0x6e, 0x3b), 0x308: (0x36, 0), 0x30a: (0x1c, 0x14)}
    for i in range(32, 96):
        d = unicodedata.normalize('NFD', chr(0xA0 + i))
        if len(d) != 2: continue
        g = list(basic[ord(d[0])]); ac = ord(d[1])
        if ac == 0x327: g[7] = 0x18 if d[0] == 'c' else 0x18; ext[i] = g; continue
        if ac not in ACC: continue
        if d[0].isupper(): g = [0, 0] + g[0:3] + g[4:7]               # capitale raccourcie d'une ligne
        elif d[0] == 'i': g[0] = g[1] = 0
        g[0], g[1] = ACC[ac] if not d[0].isupper() else (ACC[ac][0] | ACC[ac][1], 0)
        if d[0].isupper() and ac in (0x300, 0x301, 0x302): g[0], g[1] = ACC[ac]
        if d[0] == 'E': g = [(0x30, 0x18), (0x0c, 0x18), (0x0c, 0x1e), (0x33, 0)][(0x301, 0x300, 0x302, 0x308).index(ac)] + (0x3f, 0x03, 0x1f, 0x03, 0x3f, 0)   # sans empattement : reste lisible
        ext[i] = list(g)
    FONT = basic + [[0] * 8] * 32 + ext
    SPR = {'mini': probe_art.mini(Spr), 'cassette': probe_art.cassette(Spr)}
    av = lambda up, lit=False: probe3d.shoot(Spr, 35, 35, 176, 68, 58, up=up, lit=lit)
    SPR.update({'av_0': av(0), 'av_1': av(.5), 'av_2': av(1), 'av_3': av(1, True), 'ar_0': probe3d.shoot(Spr, -35, 35, 176, 68, 58)})
    for i in range(3):
        for n, l in (('cote', 0), ('coten', 1)): SPR[f'{n}_{i}'] = probe3d.shoot(Spr, 0, 35, 176, 68, 58, dist=14, cam=1.2, up=l, lit=bool(l), rot=-i * 40)
    SPR['car_rear'] = probe3d.shoot(Spr, -90, 28, 96, 64, 48, dist=7, cam=.95)
    for x in (64, 69): SPR['car_rear'].d.rectangle((x, 46, x + 3, 49), fill=N(5)); SPR['car_rear'].d.rectangle((x + 1, 47, x + 2, 48), fill=K)     # double echappement
    SPR.update({'palm': palm(), 'sign': sign(), 'lamp': lamp(), 'skyline': skyline(), 'hills': hills()})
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
    for n, u, l in (('AV', 'av_2', 'av_3'), ('COTE', 'cote_0', 'coten_0')):     # position des phares, relevee sur les dessins
        p, q = SPR[u].im, SPR[l].im; pts = sorted((x, y) for y in range(q.height) for x in range(q.width) if q.getpixel((x, y)) == Y(7) and p.getpixel((x, y)) != Y(7))
        if not pts:                                                              # de profil : bord avant du phare leve
            o = SPR['cote_0'].im; dif = [(x, y) for y in range(q.height * 2 // 3) for x in range(q.width) if q.getpixel((x, y)) != o.getpixel((x, y))]; x0 = min(x for x, _ in dif); pts = [(x, y + 1) for x, y in dif if x == x0]
        cut = max(range(1, len(pts)), key=lambda k: pts[k][0] - pts[k - 1][0]) if len(pts) > 1 else 1; grp = (pts[:cut], pts[cut:] or pts)
        for k, gr in enumerate(grp): out.append(f'#define PHARE_{n}{k}X {sum(x for x, _ in gr) // len(gr)}'); out.append(f'#define PHARE_{n}{k}Y {sum(y for _, y in gr) // len(gr)}')
    out.append('static const unsigned char base_pal[256][3] = {' + ','.join('{%d,%d,%d}' % c for c in PAL) + '};')
    open(os.path.join(ROOT, 'src/assets.h'), 'w', newline='\n').write('\n'.join(out) + '\n')
    # XMB
    pic = scene(240, 136, 76); paste(pic, SPR['palm'], 8, 50); paste(pic, SPR['palm'], 196, 46); paste(pic, SPR['av_3'], 32, 67)
    title(pic, 40, 10, 'PROBE', 4) if 0 else title(pic, 18, 10, 'PROBE', 5)
    rgb(pic).resize((480, 272), Image.NEAREST).save(os.path.join(ROOT, 'PIC1.PNG'))
    ic = Image.new('P', (144, 80)); sc = scene(144, 80, 44); ic.paste(sc); paste(ic, probe3d.shoot(Spr, 35, 30, 144, 60, 51), 0, 22); title(ic, 12, 5, 'PROBE', 3)
    rgb(ic).save(os.path.join(ROOT, 'ICON0.PNG'))
    sheet = Image.new('P', (240, 480), N(2)); x = y = rowh = 0
    for n, s in SPR.items():
        if x + s.w > 240: x = 0; y += rowh + 2; rowh = 0
        paste(sheet, s, x, y); x += s.w + 3; rowh = max(rowh, s.h)
    return rgb(sheet), rgb(pic)

if __name__ == '__main__':
    import sys
    sheet, pic = main()
    if len(sys.argv) > 1: sheet.resize((960, 1920), Image.NEAREST).save(sys.argv[1])
