#!/usr/bin/env python3
"""Photos aeriennes inventees pour l'essai 11, sans internet : une couleur par niveau pour voir lequel s'affiche
(16 vert, 15 brun, 14 bleu, au-dessus gris), avec un quadrillage tous les 32 points.
   python3 photos_essai.py DOSSIER   ->   DOSSIER/z/x/y.png sur 1,5 km autour du depart de l'essai (rue de la Gare)
make_map.py --satellite-dossier DOSSIER en fait le .sat de la carte d'essai."""
import math, os, struct, sys, zlib
LAT, LON = 46.80 - 800 / 111320, 4.43
COUL = {16: (64, 136, 60), 15: (156, 112, 64), 14: (72, 96, 160)}

def png(p, lignes):
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    brut = b''.join(b'\0' + l for l in lignes)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'wb') as f: f.write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', 256, 256, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(brut, 6)) + ch(b'IEND', b''))

r = math.radians(LAT); n = 0
for z in range(9, 17):
    c = bytes(COUL.get(z, (128, 128, 128))); f = bytes(v // 2 for v in c)
    trait = f * 256; grille = b''.join(f if x % 32 < 2 else c for x in range(256)); lignes = [trait if y % 32 < 2 else grille for y in range(256)]
    m = 1 << z; cx = (LON + 180) / 360 * m; cy = (1 - math.log(math.tan(r) + 1 / math.cos(r)) / math.pi) / 2 * m
    k = 1500 / (40075016.686 * math.cos(r) / m)
    for y in range(int(cy - k), int(cy + k) + 1):
        for x in range(int(cx - k), int(cx + k) + 1): png(os.path.join(sys.argv[1], str(z), str(x), '%d.png' % y), lignes); n += 1
print(f'{n} photos inventees dans {sys.argv[1]}')
