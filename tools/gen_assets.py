#!/usr/bin/env python3
"""Dessine tous les sprites pixel art et genere src/assets.h + ICON0/PIC1.
La Probe vient des PNG de art/ : on peut les redessiner en gardant leur taille. Necessite Pillow.  Usage : python tools/gen_assets.py"""
import math, os, re
from PIL import Image, ImageDraw

import sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import probe_art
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
W = lambda i: 120 + i    # paysage : arbres 0..2, herbe 3..4, collines 5..6, ombre des nuages 7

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
    p[1] = h('07080a')
    def put(base, cols):
        for i, c in enumerate(cols): p[base + i] = c
    put(2, [h(x) for x in ('14161a', '24272c', '3a3e45', '5c6169', '868b92', 'b0b4b8', 'd8dada', 'ffffff')])
    put(10, [h(x) for x in ('0e1316', '28343b', '465760', '6b7f89', '98abb4', 'c6d4da')])     # vitrages
    put(16, ramp([h(x) for x in sky], 16))
    put(32, [h(x) for x in ('2a2d32', '5a6067', '8d949b', 'b9bfc4', '1c3c8c', '2f62c8', 'd6dbde', 'ffffff')])
    put(40, ramp([h(x) for x in accA], 8))
    put(48, ramp([h(x) for x in accB], 8))
    put(56, ramp([h(x) for x in ('3a1e0a', 'a85010', 'f8a818', 'ffe878')], 8))
    put(64, ramp([h(x) for x in ('2c0614', '98102c', 'f03038', 'ff9c80')], 8))
    put(72, ramp([h(x) for x in ('06241c', '10704a', '38c860', 'c8ff90')], 8))
    put(80, ramp([h(x) for x in ('191b1e', '35383c', '55585c', '7e8184')], 8))
    put(88, ramp([h(x) for x in car], 8))
    put(120, [h(x) for x in ('1a2c20', '2c4a2c', '47683a', '55763e', '5f8246', '6d8a88', '86a09c', 'ccd6dc')])
    return p

SKIES = {'jour': ('3c70a8', '5a8cbc', '86aecc', 'b4ccda', 'd4dedf', 'e8e8de')}
CAR_RED = ('22060e', '5c0c1c', 'a41424', 'dc2430', 'ff7058', 'ffd0b8')
PAL = palette(SKIES['jour'], ('0a2016', '14623e', '36b874', 'c4ffdc'), ('241404', '74440c', 'e09828', 'ffe8b0'), CAR_RED)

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

def arbre():                                                              # platane de bord de route
    import random; rnd = random.Random(16); s = Spr(40, 64); d = s.d
    d.rectangle((18, 34, 21, 63), fill=N(2)); d.line([(21, 34), (21, 63)], fill=N(4)); d.line([(19, 40), (11, 28)], fill=N(2), width=2); d.line([(20, 38), (29, 27)], fill=N(2), width=2)
    blobs = [(20, 12, 11), (11, 20, 10), (29, 19, 10), (20, 25, 11), (8, 29, 7), (32, 28, 7)]
    for x, y, q in blobs: d.ellipse((x - q, y - q, x + q, y + q), fill=W(0))
    for x, y, q in blobs: d.ellipse((x - q, y - q - 1, x + q - 3, y + q - 5), fill=W(1))
    for x, y, q in blobs[:5]: d.ellipse((x - q + 2, y - q, x + q - 8, y + q - 12), fill=W(2))
    for _ in range(90):
        x, y = rnd.randrange(40), rnd.randrange(40)
        if s.im.getpixel((x, y)) in (W(0), W(1), W(2)): s.im.putpixel((x, y), W(rnd.randrange(3)))
    return s

def sign():                                                               # balise de virage francaise : chevrons blancs sur bleu
    s = Spr(34, 34); d = s.d
    d.rectangle((6, 18, 8, 33), fill=N(4)); d.rectangle((25, 18, 27, 33), fill=N(4))
    d.rectangle((0, 0, 33, 19), fill=N(7)); d.rectangle((1, 1, 32, 18), fill=CH(5))
    for x in (5, 14, 23):
        for i in range(7):
            d.line([(x + i // 1 * .8, 3 + i), (x + i * .8 + 3, 3 + i)], fill=N(7)); d.line([(x + i * .8, 16 - i), (x + i * .8 + 3, 16 - i)], fill=N(7))
    return s

def hills():                                                              # collines lointaines, raccord parfait sur 240 px
    s = Spr(240, 26)
    for x in range(240):
        a = x / 240 * 2 * math.pi; v = 13 + 5 * math.sin(a * 2 + 1) + 3 * math.sin(a * 5) + 1.2 * math.sin(a * 9 + 2); y0 = round(26 - v)
        for y in range(y0, 26): s.im.putpixel((x, y), W(6) if y - y0 < 2 or (y - y0 < 7 and (x + y) % 2) else W(5))
    return s

def nuages():
    s = Spr(240, 26)
    for cx, cy, k in ((28, 14, 1.0), (92, 8, .6), (150, 17, 1.25), (214, 9, .8)):
        for c, dy in ((W(7), 2), (N(7), 0)):
            for dx, r0, up in ((-15, 4, 0), (-7, 6, 2), (2, 8, 3), (11, 6, 1), (18, 3, -1)):
                q = r0 * k
                for y in range(26):
                    for x in range(240):
                        if y <= cy + 3 * k and (x - cx - dx * k) ** 2 + ((y - dy - cy + up * k) * 1.5) ** 2 < q * q * 1.6: s.im.putpixel((x, y), c)
    return s

def lamp():
    s = Spr(26, 70); d = s.d
    d.rectangle((20, 4, 22, 69), fill=N(2)); d.line([(22, 4), (22, 69)], fill=N(4)); d.polygon([(22, 3), (6, 0), (4, 2), (22, 6)], fill=N(3))
    d.rectangle((2, 2, 10, 4), fill=N(4)); d.rectangle((3, 4, 9, 5), fill=Y(7)); s.outline(); return s

def skyline():                                                            # lisiere, village et clocher
    s = Spr(240, 30); d = s.d; import random; rnd = random.Random(1994)
    def bois(x0, x1, hmin, hmax):
        x = x0
        while x < x1:
            q = rnd.randint(3, 6); hh = rnd.randint(hmin, hmax)
            d.ellipse((x - q, 30 - hh, x + q, 30 - hh + 2 * q), fill=W(0)); d.rectangle((x - q, min(29, 30 - hh + q), x + q, 29), fill=W(0)); d.ellipse((x - q + 1, 30 - hh, x + q - 2, 30 - hh + q), fill=W(1)); s.im.putpixel((max(0, x - 1), 30 - hh + 1), W(2)); x += q + 1
    bois(4, 236, 6, 11)
    def maison(x, w, hh, toit):
        d.rectangle((x, 30 - hh, x + w, 29), fill=N(6)); d.rectangle((x + w - 2, 30 - hh, x + w, 29), fill=N(5)); d.polygon([(x - 1, 30 - hh), (x + 2, 25 - hh), (x + w - 2, 25 - hh), (x + w + 1, 30 - hh)], fill=toit)
        for q in range(x + 2, x + w - 2, 4): d.rectangle((q, 32 - hh, q + 1, 33 - hh), fill=Y(5) if rnd.random() < .35 else N(2))
    for x, w, hh, t in ((60, 12, 8, Y(2)), (74, 10, 10, R(2)), (96, 13, 8, Y(2)), (111, 9, 7, R(2)), (186, 12, 8, Y(2))): maison(x, w, hh, t)
    d.rectangle((87, 12, 92, 29), fill=N(5)); d.line([(87, 12), (87, 29)], fill=N(6)); d.polygon([(86, 12), (89, 2), (90, 2), (93, 12)], fill=N(3)); d.rectangle((89, 15, 90, 17), fill=N(2))
    bois(50, 125, 2, 5); bois(180, 205, 2, 5)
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

def art(n):                                                               # dessin PNG transparent du dossier art/, converti vers la palette de l'appli
    im = Image.open(os.path.join(ROOT, 'art', n + '.png')).convert('RGBA'); s = Spr(*im.size); memo = {}; ids = list(range(1, 16)) + list(range(32, 40)) + list(range(56, 72)) + list(range(88, 96))
    for y in range(s.h):
        for x in range(s.w):
            v = im.getpixel((x, y))
            if v[3] < 128: continue
            if v not in memo: memo[v] = min(ids, key=lambda k: sum((a - b) ** 2 for a, b in zip(PAL[k], v)))
            s.im.putpixel((x, y), memo[v])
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

def scene(w, hh, hor):                                                    # route de campagne, pour le menu de la PSP
    im = Image.new('P', (w, hh), 0); bayer = ((0, 2), (3, 1))
    for y in range(hor):
        for x in range(w):
            v = y / hor * 15; f = v - int(v); im.putpixel((x, y), SKY(min(15, int(v) + (f * 4 > bayer[y & 1][x & 1] + .5))))
    for n, y0 in (('nuages', hor - 62), ('hills', hor - 26), ('skyline', hor - 26)):
        sk = SPR[n].im
        for x in range(w):
            for y in range(sk.height):
                v = sk.getpixel((x % 240, y))
                if v and 0 <= y0 + y < hor + 4: im.putpixel((x, y0 + y), v)
    for y in range(hor, hh):
        for x in range(w): im.putpixel((x, y), W(3 + (y - hor) // 2 % 2) if y < hor + 5 else N(7) if y == hor + 8 else T(3) if (x * 7 + y * 13) % 31 == 0 else T(2))
    return im

def paste(im, spr, x, y):
    for j in range(spr.h):
        for i in range(spr.w):
            v = spr.im.getpixel((i, j))
            if v and 0 <= x+i < im.width and 0 <= y+j < im.height: im.putpixel((x + i, y + j), v)

CHG = lambda n: (lambda y: CH([7, 7, 6, 6, 3, 3, 2, 2, 1, 1][min(9, y * 10 // n)]))

def title(im, x, y, st, scale):
    for dx in (-1, 0, 1, 2):
        for dy in (-1, 0, 1, 2): text(im, x + dx, y + dy, st, K, scale)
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
    for n in ('av_0', 'av_1', 'av_2', 'av_3', 'ar_0', 'cote_0', 'cote_1', 'cote_2', 'coten_0', 'coten_1', 'coten_2', 'car_rear', 'car_rear_n'): SPR[n] = art(n)
    SPR.update({'arbre': arbre(), 'nuages': nuages(), 'sign': sign(), 'lamp': lamp(), 'skyline': skyline(), 'hills': hills()})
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
    pic = scene(240, 136, 76); paste(pic, SPR['arbre'], 2, 20); paste(pic, SPR['arbre'], 202, 18); paste(pic, SPR['av_3'], 32, 64)
    title(pic, 40, 10, 'PROBE', 4) if 0 else title(pic, 18, 10, 'PROBE', 5)
    rgb(pic).resize((480, 272), Image.NEAREST).save(os.path.join(ROOT, 'PIC1.PNG'))
    ic = Image.new('P', (144, 80)); sc = scene(144, 80, 44); ic.paste(sc); paste(ic, art('icone'), 0, 26); title(ic, 12, 5, 'PROBE', 3)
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
