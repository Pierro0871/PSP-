"""La Ford Probe mk2 taillee dans un bloc de 4,54 x 1,77 x 1,33 m, puis photographiee par une camera virtuelle.
x : du nez (0) a la poupe (4,54) ; y : largeur, cote gauche negatif ; z : hauteur. Toutes les vues partagent le meme volume,
donc la meme perspective. Cotes relevees sur des photos de profil et de dos. Necessite numpy."""
import math
import numpy as np

K = 1
N = lambda i: 2 + i
CH = lambda i: 32 + i
Y = lambda i: 56 + i
R = lambda i: 64 + i
T = lambda i: 80 + i
C = lambda i: 88 + i
LEN, HW = 4.54, .885
XF, XR, RW, RA, RJ = .91, 3.68, .325, .362, .232                    # essieux, rayons : pneu, passage de roue, jante
DECK = ([0, .05, .18, .46, .75, 1.03, 1.30, 1.60, 2.86, 3.70, 4.0, 4.30, 4.54], [.56, .62, .70, .79, .855, .895, .91, .905, .93, .965, .985, .965, .93])
ROOF = ([.9, 1.22, 1.30, 1.59, 1.87, 2.09, 2.30, 2.58, 2.86, 3.14, 3.42, 3.70, 3.99, 4.10, 4.4], [.5, .86, .915, 1.07, 1.21, 1.285, 1.315, 1.325, 1.32, 1.29, 1.20, 1.10, .985, .93, .5])
I = lambda v, t: np.interp(v, *t)
smax = lambda a, b, k: np.maximum(a, b) + np.maximum(k - np.abs(a - b), 0) ** 2 / (4 * k)

def body(x, y, z):
    a = np.abs(y); w = HW * I(x, ([0, 1, 2.2, 3.6, 4.54], [.965, .995, 1, 1, .955]))
    side = a - w * I(z, ([.15, .30, .46, .60, .74, .95], [.955, .98, 1, .998, .985, .90]))       # flanc galbe
    u = np.minimum(a / HW, 1.1)
    top = (z - (I(x, DECK) - .075 * u ** 3 * I(x, ([0, .6, 1.4, 1.7, 3.5, 4.0, 4.5], [1, 1.3, .5, .12, .12, .15, 1])))) * .95
    nose = I(z, ([.15, .24, .36, .50, .58, .70, .95], [.13, .05, .015, 0, .03, .15, .9])) + .50 * u ** 3.0 - x
    tail = x - (I(z, ([.15, .30, .42, .56, .655, .675, .88, .95], [4.38, 4.50, 4.54, 4.53, 4.50, 4.46, 4.43, 4.41])) - .30 * u ** 4.5)
    return smax(smax(smax(smax(side, top, .06), nose, .05), tail, .04), I(x, ([0, .5, 4.1, 4.54], [.20, .165, .165, .25])) - z, .02)

def cabin(x, y, z):
    a = np.abs(y); u = np.minimum(a / .8, 1.1)
    return np.maximum(.84 - z, smax((z - I(np.where(x < 2.5, x - .34 * u ** 2.4, x + .16 * u ** 2.4), ROOF)) * .85, a - I(z, ([.85, .93, 1.30], [.825, .795, .555])), .03))

def arch(x, y, z):
    d = np.minimum(np.hypot(x - XF, z - .335), np.hypot(x - XR, z - .335)); return np.where(np.abs(y) > .60, RA - d, -9.)

def wheel(x, y, z):
    a = np.abs(y); d = np.minimum(np.hypot(x - XF, z - RW), np.hypot(x - XR, z - RW)); return np.maximum(d - RW, np.abs(a - .735) - .115)

def mirror(x, y, z): return (np.sqrt(((x - 1.83) / .085) ** 2 + ((np.abs(y) - .90) / .14) ** 2 + ((z - .985) / .062) ** 2) - 1) * .06

def pods(x, y, z, up):                                               # phares escamotables
    h = I(x, DECK) - .035 + .135 * up - (x - .42) * .28 * up
    return np.maximum(np.maximum(np.abs(np.abs(y) - .56) - .155, np.abs(x - .60) - .18), np.maximum(z - h, .5 - z))

def solid(x, y, z, up):
    b = np.maximum(body(x, y, z), arch(x, y, z)); f = np.minimum(np.minimum(b, cabin(x, y, z)), np.minimum(wheel(x, y, z), mirror(x, y, z)))
    return np.minimum(f, pods(x, y, z, up)) if up > 0 else f

def paint(x, y, z, n, up, lit, rot, lum, px):
    """couleur de chaque point : d'abord la tole eclairee, puis les details poses dessus. px = taille d'un pixel en metres"""
    a = np.abs(y); left = np.ones_like(x, bool)
    flank = np.clip((np.abs(n[1]) - .55) * 3, 0, 1) * (z < .93)      # flancs : le ciel se reflete en haut, la route en bas
    lum = lum + flank * np.interp(z, [.16, .24, .30, .425, .44, .58, .69, .71, .80, .90], [-.30, -.22, -.14, -.10, .10, .02, -.04, .08, .16, .24])
    lum = np.where((n[2] > .6) & (x > .2) & (x < 1.5) & (z < .95), lum - np.interp(x + .25 * a, [.5, .9, 1.35], [0, .07, .16]) - .05 * (a < .30), lum)   # capot : creux central, reflet du pare-brise
    q = np.digitize(lum, (.22, .40, .60, .86, 1.005)); c = np.choose(q, [C(1), C(2), C(3), C(4), C(5), C(6)])
    hi = np.zeros_like(left)                                         # details fins a proteger a la reduction
    def put(m, v, fine=False):
        nonlocal c, hi
        c = np.where(m, v, c); hi = np.where(m, fine, hi)
    B, G, W, M = body(x, y, z), cabin(x, y, z), wheel(x, y, z), mirror(x, y, z); P = pods(x, y, z, up) if up > 0 else np.full_like(x, 9.)
    least = np.minimum(np.minimum(np.maximum(B, arch(x, y, z)), G), np.minimum(np.minimum(W, M), P)); e = .004
    isW = W <= least + e; isM = (M <= least + e) & ~isW; isP = (P <= least + e) & ~isW; isG = (G <= least + e) & ~isW & ~isM & ~isP; isB = ~(isW | isG | isM | isP)
    side = isB & (np.abs(n[1]) > .6); fr = isB & (x < .75); re = isB & (x > 4.02); t = max(px * .62, .011)
    # flancs
    put(side & (np.abs(z - .70) < t * .7) & (x > 1.5) & (x < 3.30), C(2), True)
    put(side & (np.abs(z - .435) < t * .6) & (x > XF + RA) & (x < XR - RA), C(5), True)
    rear_door = np.interp(z, [.25, .34, .45, .70, .92], [2.76, 2.85, 2.90, 2.92, 2.86])
    put(side & (np.abs(x - np.interp(z, [.25, .7, .92], [1.53, 1.49, 1.60])) < t) & (z > .25), C(2), True); put(side & (np.abs(x - rear_door) < t) & (z > .25), C(2), True)
    put(side & (np.abs(z - .25) < t * .7) & (x > 1.53) & (x < 2.78), C(1), True)
    put(side & (((x - 2.96) / .075) ** 2 + ((z - .80) / .05) ** 2 < 1), C(5), True); put(side & (np.abs(x - 2.935) < .02) & (np.abs(z - .80) < .035), C(0), True); put(side & (np.abs(np.maximum(np.abs(x - 3.92) / .085, np.abs(z - .79) / .075) - 1) < t / .12) & (x > 3.8), C(3), True); put(side & (np.abs(x - 1.37) < .05) & (np.abs(z - .63) < .018), Y(5), True)
    # capot
    hood = isB & (n[2] > .6) & (x < 1.5) & (x > .22)
    put(hood & (np.abs(a - (.70 - .10 * (x - .3))) < t * .6) & (x > .78), C(3), True)
    if up <= 0: put(hood & (np.maximum(np.abs(a - .56) / .155, np.abs(x - .60) / .18) < 1) & (np.maximum(np.abs(a - .56) / .155, np.abs(x - .60) / .18) > 1 - t / .12), C(3), True)
    # face avant
    lo_, hi_l = .470 + .012 * a, .548 - .03 * np.maximum(0, a - .45)
    slot = fr & (z > lo_) & (z < hi_l) & (n[0] < -.1); put(slot & (a < .50), K); put(slot & (a >= .40) & (a < .74), N(6)); put(slot & (a >= .40) & (a < .74) & (z > .525), N(7)); put(slot & (a >= .74) & (x < .42), Y(5))
    put(fr & (z > .245) & (z < .335 - .05 * np.maximum(0, a - .40)) & (a > .06) & (a < .54) & (n[0] < -.3), K); put(fr & (z > .27) & (z < .315) & (a > .42) & (a < .52) & (n[0] < -.3), N(5))
    put(fr & (a < .27) & (z > .375) & (z < .495) & (n[0] < -.3), K); put(fr & (a < .25) & (z > .39) & (z < .48) & (n[0] < -.3), N(7)); put(fr & (a < .20) & (np.abs(z - .435) < .018) & (np.mod(y * 11, 1) < .62) & (n[0] < -.3), N(1))
    put(fr & (np.hypot(y / 2.1, z - .632) < .026) & (n[0] < -.2), CH(5), True)
    # poupe
    wrap = (x > 3.98) & (a > .55) & (z > .735 - .03 * (x > 4.2)) & (z < np.interp(x, [3.98, 4.15, 4.40], [.75, .815, .868]))
    bz = isB & (((x > 4.15) & (z > .700) & (z < .884 - .02 * (a / .8) ** 2) & ((n[0] > .25) | (a > .60))) | wrap); put(bz, K)
    L = isB & (((x > 4.15) & (z > .722) & (z < .860 - .02 * (a / .8) ** 2) & ((n[0] > .25) | (a > .60))) | (wrap & (x > 4.04) & (z > .748 - .026 * (x > 4.2)) & (z < np.interp(x, [4.04, 4.15, 4.40], [.755, .80, .850]))))
    put(L & (a < .205), R(3)); put(L & (a < .205) & (z > .815), R(4)); put(L & (a > .25) & (a < .345), N(5)); put(L & (a > .25) & (a < .345) & (z > .80), N(6)); put(L & (a >= .345) & (a < .61), R(4)); put(L & (a >= .345) & (a < .61) & (z > .815), R(5)); put(L & (a > .635), Y(4)); put(L & (a > .635) & (z > .79), Y(5))
    rr = re & (n[0] > .3); put(re & (np.abs(z - .665) < t * .7) & (n[0] > .1), C(1), True)
    put(rr & (np.abs(z - .585) < .022) & (a < .70), C(3)); put(rr & (a < .36) & (z > .325) & (z < .50), C(1)); put(rr & (a < .275) & (z > .352) & (z < .482), K); put(rr & (a < .26) & (z > .365) & (z < .470), Y(6))
    put(rr & (y > -.26) & (y < -.215) & (z > .365) & (z < .470), CH(5)); put(rr & (y > -.18) & (y < .24) & (np.abs(z - .418) < .024) & (np.mod(y * 12, 1) < .62), N(1))
    put(rr & (y < -.30) & (y > -.62) & (np.abs(z - .690) < .016) & (np.mod(y * 19, 1) < .55), N(6), True); put(rr & (np.hypot((y - .56) / 2.2, z - .690) < .020), CH(5), True)
    put(rr & (a < .42) & (z < .285), K); put(rr & (np.hypot(np.abs(y - .52) - .075, z - .312) < .062) & (y > .3), N(5)); put(rr & (np.hypot(np.abs(y - .52) - .075, z - .312) < .032) & (y > .3), K)
    # vitrages
    ws = isG & (n[0] < -.28) & (x < 2.6); ha = isG & (n[0] > .25) & (x > 2.9); sd = isG & ~ws & ~ha & (np.abs(n[1]) > .55)
    def glass(m, s):                                                 # reflets en biais
        v = np.mod(s, 1); put(m, np.where(v < .16, N(5), np.where(v < .30, N(4), np.where(v < .55, N(3), N(2)))))
    zr = I(x, ROOF); put(isG & (z < 1.285), N(1))
    g = ws & (z > .935) & (z < 1.275); glass(g, y * .8 + z * 1.1 + .25); put(ws & (z >= .9) & (z <= .945), K)
    g = ha & (z > 1.0) & (z < 1.265); put(ha, N(1)); glass(g, -y * .75 + z * 1.0 + .1); put(ha & (z >= 1.275), C(4))
    put(sd, N(1)); front = np.interp(z, [.90, 1.09, 1.24, 1.285], [1.66, 1.90, 2.15, 2.34]); div = np.interp(z, [.9, 1.3], [2.87, 2.73]); tail = np.interp(z, [.95, 1.0, 1.29], [3.80, 3.72, 3.02])
    seat = sd & (z < 1.12); glass(sd & (x > front + .025) & (x < div - .03) & (z > .935) & (z < 1.268), x * .62 - z * .75 + .62); glass(sd & (x > div + .03) & (x < tail) & (z > .955) & (z < 1.262), x * .62 - z * .75 + .50)
    put(seat & (((x - 2.50) / .13) ** 2 + ((z - 1.0) / .115) ** 2 < 1) & (z > .935), N(1)); put(seat & (((x - 3.20) / .16) ** 2 + ((z - .97) / .09) ** 2 < 1) & (z > .955), N(1)); put(ws & (np.hypot((a - .34) / .13, (z - 1.03) / .10) < 1) & (z > .95), N(1)); put(ha & (np.hypot((a - .30) / .13, (z - 1.05) / .075) < 1), N(1))
    put(isG & (np.abs(n[1]) > .25) & (x < front) & (x < 2.5) & ~(ws & (a < np.interp(z, [.93, 1.28], [.735, .50]))), np.where(lum > .6, C(5), C(4)))     # montants rouges
    put(isG & (z > 1.278) & (x > 2.0) & (x < 3.22), np.where((n[2] > .93) & (a < .45), C(5), C(4)))
    # retros, phares leves
    put(isM, np.where(n[2] > .3, C(5), np.where(n[0] > .5, N(4), C(3))))
    if up > 0: put(isP, np.where(n[2] > .6, C(5), C(3))); f = isP & (n[0] < -.6); put(f, K); put(f & (np.abs(a - .56) < .125) & (z < I(x, DECK) - .035 + .135 * up - .03), Y(7) if lit else N(5))
    # dessous, passages, roues
    d = np.minimum(np.hypot(x - XF, z - .335), np.hypot(x - XR, z - .335)); put(isB & (a > .55) & (d < RA + .012) & (z < .74), K); put(isB & (n[2] < -.6), C(0))
    cx = np.where(np.abs(x - XF) < .5, XF, XR); dx, dz = x - cx, z - RW; r = np.hypot(dx, dz); put(isW, K); put(isW & (r > RW - .02) & (n[2] > .75), T(1))
    face = isW & (np.abs(n[1]) > .7) & (a > .75); th = np.mod(np.degrees(np.arctan2(dz, dx)) - rot, 120)
    put(isW & (np.abs(n[1]) > .7) & (a > .75) & (r > RW - .035) & (r < RW - .015), T(1))
    put(face & (r < RJ), np.where(dz - dx * .4 > -.02, N(6), N(5))); put(face & (r < RJ) & (r > RJ - .022) & (dz < -.05), N(4))
    put(face & (r > .058) & (r < .200) & (th > 27 - r * 30) & (th < 93 - r * 30 + 12), T(0)); put(face & (r < .030), N(3))
    return c, hi

def shoot(Spr, az, S, w, h, base, dist=10., cam=1.75, up=0, lit=False, rot=0, ss=3):
    """az : 0 = profil gauche, 90 = de face, -90 = de dos ; S : pixels par metre au centre ; base : ligne du sol au centre"""
    A = math.radians(az); cx, cy = LEN / 2, 0.
    fwd = np.array([math.sin(A), math.cos(A)]); rgt = np.array([math.cos(A), -math.sin(A)])              # camera a -fwd*dist
    o = np.array([cx, cy]) - fwd * dist; f = S * dist; hy = base - cam * S
    jj, ii = np.mgrid[0:h * ss, 0:w * ss]; u = ((ii + .5) / ss - w / 2) / f; v = (hy - (jj + .5) / ss) / f
    dx, dy, dz = fwd[0] + rgt[0] * u, fwd[1] + rgt[1] * u, v
    s0, s1, st = dist - 2.6, dist + 2.6, .02; t = np.full(u.shape, np.nan); live = np.ones(u.shape, bool)
    for s in np.arange(s0, s1, st):
        ix = np.nonzero(live); x, y, z = o[0] + dx[ix] * s, o[1] + dy[ix] * s, cam + dz[ix] * s
        near = (x > -.1) & (x < 4.7) & (np.abs(y) < 1.1) & (z > -.02) & (z < 1.4); hit = np.zeros(x.shape, bool)
        if near.any(): hit[near] = solid(x[near], y[near], z[near], up) < 0
        t[ix[0][hit], ix[1][hit]] = s; live[ix[0][hit], ix[1][hit]] = False
    ok = ~np.isnan(t); X, Y_, Z = dx[ok], dy[ok], dz[ok]; lo, hi_ = t[ok] - st, t[ok].copy()
    for _ in range(9):
        m = (lo + hi_) / 2; b = solid(o[0] + X * m, o[1] + Y_ * m, cam + Z * m, up) < 0; hi_ = np.where(b, m, hi_); lo = np.where(b, lo, m)
    p = [o[0] + X * hi_, o[1] + Y_ * hi_, cam + Z * hi_]; g = []
    for i in range(3):
        q, r = list(p), list(p); q[i] = p[i] + .012; r[i] = p[i] - .012; g.append(solid(*q, up) - solid(*r, up))
    n = np.array(g); n /= np.linalg.norm(n, axis=0) + 1e-9
    lv = -rgt * .30 - fwd * .45; l = np.array([lv[0], lv[1], .84]); l /= np.linalg.norm(l); lum = .22 + .80 * np.maximum(0, (n * l[:, None]).sum(0))
    col, fine = paint(*p, n, up, lit, rot, lum, 1 / S)
    full = np.zeros(u.shape, int); full[ok] = col; ff = np.zeros(u.shape, bool); ff[ok] = fine; spr = Spr(w, h)
    for j in range(h):
        for i in range(w):
            c = full[j * ss:j * ss + ss, i * ss:i * ss + ss].ravel(); m = ff[j * ss:j * ss + ss, i * ss:i * ss + ss].ravel()
            if (c > 0).sum() * 2 < c.size: continue
            c2 = c[m] if m.sum() * 5 >= c.size * 2 else c[c > 0]; spr.im.putpixel((i, j), int(np.bincount(c2).argmax()))
    return spr
