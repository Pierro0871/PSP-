#!/usr/bin/env python3
"""Dessine tous les sprites pixel art et genere src/assets.h + ICON0/PIC1.
La Probe vient des PNG de art/ : on peut les redessiner en gardant leur taille. Necessite Pillow.  Usage : python tools/gen_assets.py"""
import math, os, re
from PIL import Image, ImageDraw, ImageFilter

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
W = lambda i: 120 + i    # 0..2 arbres de la carte, 3..7 fond studio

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
    put(120, [h(x) for x in ('1a2c20', '2c4a2c', '47683a', '8f8b7d', 'a29e8f', 'b0ac9c', 'bdb9aa', 'cbc7b9')])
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

LETTRES = {  # lettrage facon monogramme de coffre : large, carre, penche. Cases de 40 x 24
 'P': [(0, 0, 8, 24), (0, 0, 40, 6), (32, 0, 40, 16), (12, 10, 40, 16)], 'R': [(0, 0, 8, 24), (0, 0, 40, 6), (32, 0, 40, 16), (12, 10, 40, 16), [(20, 14), (31, 14), (41, 24), (30, 24)]],
 'O': [(0, 0, 40, 6), (0, 18, 40, 24), (0, 0, 8, 24), (32, 0, 40, 24)], 'B': [(0, 0, 8, 24), (0, 0, 38, 6), (0, 9, 38, 15), (0, 18, 40, 24), (30, 0, 38, 12), (32, 12, 40, 24)],
 'E': [(0, 0, 8, 24), (0, 0, 40, 6), (12, 9, 36, 15), (0, 18, 40, 24)], '2': [(0, 0, 40, 6), (32, 0, 40, 15), (0, 9, 40, 15), (0, 9, 8, 24), (0, 18, 40, 24)], '0': [(0, 0, 40, 6), (0, 18, 40, 24), (0, 0, 8, 24), (32, 0, 40, 24)],
 '1': [(14, 0, 24, 24), (6, 0, 24, 6)], '6': [(0, 0, 40, 6), (0, 0, 8, 24), (0, 9, 40, 15), (32, 9, 40, 24), (0, 18, 40, 24)], 'V': [[(0, 0), (10, 0), (21, 17), (31, 0), (41, 0), (26, 24), (16, 24)]], '.': [(0, 17, 8, 24)]}
def lettre(ch, hh, bord, teinte):                                         # hh : hauteur en pixels ; bord : lisere noir ; teinte(y) : couleur
    q = 8; k = hh * q / 24; m = 2; w = round(42 * hh / 24 + hh * .28) + 2 * m; im = Image.new('L', (w * q, (hh + 2 * m) * q), 0); d = ImageDraw.Draw(im)
    f = lambda x, y: (x * k + (24 - y) * .28 * k + m * q, y * k + m * q)
    for p in LETTRES[ch]: d.polygon([f(*c) for c in (p if isinstance(p, list) else [(p[0], p[1]), (p[2], p[1]), (p[2], p[3]), (p[0], p[3])])], fill=255)
    im = im.filter(ImageFilter.GaussianBlur(q * hh / 20)).point(lambda v: 255 if v > 127 else 0).resize((w, hh + 2 * m), Image.BOX); s = Spr(w, hh + 2 * m)
    for y in range(s.h):
        for x in range(w):
            if im.getpixel((x, y)) > 127: s.im.putpixel((x, y), teinte((y - m) / hh))
    if bord: s.outline()
    return s
CHROME = lambda v: N(7) if v < .10 else N(6) if v < .38 else N(5) if v < .46 else N(3) if v < .54 else N(4) if v < .72 else N(5) if v < .9 else N(6)
def mot(t, hh, bord, teinte):                                             # mot entier dans un seul sprite
    L = [(lettre(c, hh, bord, teinte), (14 if c == '.' else 30 if c == '1' else 22 if c == ' ' else 46) * hh // 24) for c in t.replace(' ', '.')]; L = [(None if c == ' ' else l, a) for c, (l, a) in zip(t, L)]
    s = Spr(sum(a for _, a in L) + hh // 3 + 4, hh + 4); x = 0
    for l, a in L:
        if l: paste(s.im, l, x, 0)
        x += a
    return s

ICONS = {  # 11x11 ; # = couleur 1, o = couleur 2
 'prev': ['.#.......#.', '.#......##.', '.#.....###.', '.#...#####.', '.#.#######.', '.#########.', '.#.#######.', '.#...#####.', '.#.....###.', '.#......##.', '.#.......#.'],
 'play': ['..#........', '..###......', '..####.....', '..######...', '..#######..', '..#########', '..#######..', '..######...', '..####.....', '..###......', '..#........'],
 'pause': ['...........', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '.###...###.', '...........'],
 'sat': ['##.......##', '###.....###', '.###.#.###.', '..#.###.#..', '...#####...', '....###....', '...#.#.#...', '..#..#..#..', '.....#.....', '...#####...', '...........'],
 'fuel': ['.######....', '.#oooo#.#..', '.#oooo#..#.', '.#oooo#..##', '.######..##', '.######.#.#', '.######.#.#', '.######.#.#', '.########.#', '.######.##.', '########...'],
 'cd': ['...#####...', '..#ooo###..', '.#oo#####..'.replace('..', '#.', 1) if 0 else '.#oo#####o.', '#oo######o#', '#o###.###o#', '####...####', '#o###.###o#', '#o######oo#', '.o#####oo#.', '..###ooo#..', '...#####...'],
 'flag': ['.##........', '.########..', '.#o#o#o##..', '.##o#o#o#..', '.#o#o#o##..', '.##o#o#o#..', '.########..', '.##........', '.##........', '.##........', '####.......'],
 'park': ['.#########.', '###########', '##......###', '##.####..##', '##.####..##', '##......###', '##.########', '##.########', '##.########', '###########', '.#########.'],
 'tool': ['..##...##..', '.##.....##.', '.##.....##.', '.###...###.', '..#######..', '....###....', '....###....', '....###....', '....###....', '....###....', '.....#.....'],
 'aire': ['....###....', '..#######..', '.#########.', '###########', '###########', '.#########.', '..#######..', '....###....', '....###....', '....###....', '..#######..'],
 'hosto': ['###########', '#oo#####oo#', '#oo#####oo#', '#oo#####oo#', '#ooooooooo#', '#ooooooooo#', '#oo#####oo#', '#oo#####oo#', '#oo#####oo#', '#oo#####oo#', '###########'],
 'pharma': ['...........', '....###....', '....###....', '....###....', '.#########.', '.#########.', '.#########.', '....###....', '....###....', '....###....', '...........'],
 'wc': ['...........', '...........', '#...#..###.', '#...#.#....', '#...#.#....', '#.#.#.#....', '#.#.#.#....', '##.##.#....', '#...#..###.', '...........', '...........'],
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

def scene(w, hh, hor):                                                    # fond studio, pour le menu de la PSP
    im = Image.new('P', (w, hh), 0); bay = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
    for y in range(hh):
        for x in range(w):
            v = 1 - ((x - w / 2) / (w * .62)) ** 2 - ((y - hor * .6) / (hh * .7)) ** 2
            im.putpixel((x, y), (W(7) if v * 16 > bay[y & 3][x & 3] + 4 else W(6)) if y < hor else W(5) if y > hor + 3 or (x + y) % 2 else W(4))
    return im

def paste(im, spr, x, y):
    for j in range(spr.h):
        for i in range(spr.w):
            v = spr.im.getpixel((i, j))
            if v and 0 <= x+i < im.width and 0 <= y+j < im.height: im.putpixel((x + i, y + j), v)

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
    SPR = {'cassette': probe_art.cassette(Spr)}
    for n in ('av_0', 'av_1', 'av_2', 'av_3', 'ar_0', 'cote_0', 'cote_1', 'cote_2', 'coten_0', 'coten_1', 'coten_2', 'car_rear', 'car_rear_n', 'carte_0', 'carte_1', 'carte_2', 'carten_0', 'carten_1', 'carten_2', *(f'tour_{i:02d}' for i in range(25))): SPR[n] = art(n)
    for c in 'PROBE': SPR['lg_' + c] = lettre(c, 26, True, CHROME)
    SPR['lg_16v'] = mot('2.0 16V', 10, False, lambda v: R(4))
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
    pic = scene(240, 136, 92); paste(pic, SPR['av_3'], 32, 64)
    for i, c in enumerate('PROBE'): paste(pic, SPR['lg_' + c], 8 + i * 44, 8)
    paste(pic, SPR['lg_16v'], 82, 44); rgb(pic).resize((480, 272), Image.NEAREST).save(os.path.join(ROOT, 'PIC1.PNG'))
    ic = scene(144, 80, 56); paste(ic, art('icone'), 0, 26); lo = mot('PROBE', 13, True, CHROME); paste(ic, lo, (144 - lo.w) // 2, 5)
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
