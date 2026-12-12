"""Dessin fait main : la cassette. La voiture est dans le dossier art/."""

K = 1
N = lambda i: 2 + i
CH = lambda i: 32 + i
B = lambda i: 48 + i
Y = lambda i: 56 + i
R = lambda i: 64 + i
T = lambda i: 80 + i
C = lambda i: 88 + i

def cassette(Spr):
    s = Spr(112, 70); d = s.d; A = lambda i: 40 + i
    d.rectangle((2, 0, 109, 69), fill=K); d.rectangle((0, 2, 111, 67), fill=K); d.rectangle((2, 2, 109, 67), fill=N(2)); d.rectangle((1, 3, 110, 66), fill=N(2))
    d.line([(3, 2), (108, 2)], fill=N(4)); d.line([(1, 4), (1, 65)], fill=N(3)); d.line([(3, 67), (108, 67)], fill=N(1))
    d.rectangle((7, 6, 104, 51), fill=N(7)); d.rectangle((7, 6, 104, 7), fill=N(5)); d.rectangle((7, 23, 104, 51), fill=N(6))
    for i, c in enumerate((R(4), R(4), N(6), N(6), R(4))): d.rectangle((7, 24 + i * 5, 104, 27 + i * 5), fill=c)
    d.line([(11, 19), (100, 19)], fill=N(5))
    d.rectangle((20, 25, 91, 46), fill=K); d.rectangle((21, 26, 90, 45), fill=N(1)); d.rectangle((42, 28, 69, 43), fill=T(0)); d.rectangle((43, 29, 68, 42), fill=B(0))
    for x in (31, 80): d.ellipse((x - 9, 27, x + 9, 45), fill=K); d.ellipse((x - 8, 28, x + 8, 44), fill=N(6))
    d.polygon([(22, 67), (26, 54), (85, 54), (89, 67)], fill=N(3)); d.line([(26, 54), (85, 54)], fill=N(5)); d.line([(22, 67), (26, 54)], fill=K); d.line([(89, 67), (85, 54)], fill=K)
    for x in (34, 47, 64, 77): d.ellipse((x - 2, 59, x + 2, 63), fill=K)
    for x, y in ((5, 5), (106, 5), (5, 63), (106, 63)): d.rectangle((x - 1, y - 1, x + 1, y + 1), fill=N(4)); s.im.putpixel((x, y), K)
    return s
