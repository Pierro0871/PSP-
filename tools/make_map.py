#!/usr/bin/env python3
"""Cree une carte hors ligne .pmp pour PROBE a partir d'OpenStreetMap (donnees ODbL).

  python make_map.py --ville "Orleans" --rayon 20
  python make_map.py --centre 47.90,1.90 --rayon 15 --nom maison

  python make_map.py --centre 46.80,4.43 --rayon 15 --nom creusot --satellite

Aucune dependance : Python 3.8+ suffit (Pillow, s'il est installe, donne de plus belles couleurs aux photos).
Copier ensuite le .pmp (et le .sat des photos) dans PSP/GAME/PROBE/maps/."""
import argparse, array, collections, concurrent.futures, io, json, math, os, random, re, struct, sys, time, unicodedata, urllib.error, urllib.parse, urllib.request

WORLD = 1 << 28
UA = {'User-Agent': 'probe-psp-map/1.0'}
SERVERS = ['https://overpass-api.de/api/interpreter', 'https://overpass.kumi.systems/api/interpreter', 'https://overpass.private.coffee/api/interpreter',
           'https://maps.mail.ru/osm/tools/overpass/api/interpreter']   # serveurs publics d'OpenStreetMap, l'un apres l'autre quand ils sont occupes
W_WOOD, W_PARK, W_WATER, W_LAND, W_RIVER, W_RAIL, W_MINOR, W_TERT, W_SEC, W_PRIM, W_TRUNK, W_MOTOR, W_BATI = range(13)
ROAD = {'motorway': W_MOTOR, 'trunk': W_TRUNK, 'primary': W_PRIM, 'secondary': W_SEC, 'tertiary': W_TERT, 'unclassified': W_MINOR,
        'residential': W_MINOR, 'living_street': W_MINOR}
ROAD.update({k + '_link': v for k, v in list(ROAD.items()) if v > W_MINOR})
SPEED = {W_MOTOR: 120, W_TRUNK: 95, W_PRIM: 68, W_SEC: 62, W_TERT: 50, W_MINOR: 34}
PLACE = {'city': 1, 'town': 2, 'village': 3, 'suburb': 3}
# photos aeriennes de l'IGN (Licence Ouverte 2.0), en tuiles de 256 points comme les cartes du web
IGN = ('https://data.geopf.fr/wmts?SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0&LAYER=ORTHOIMAGERY.ORTHOPHOTOS&STYLE=normal'
       '&TILEMATRIXSET=PM&TILEMATRIX={z}&TILEROW={y}&TILECOL={x}&FORMAT=image/jpeg')
# 62 couleurs tirees de photos IGN variees (villes, champs, forets, lacs, montagne, mer) : servent quand Pillow manque
SAT_PAL = [0x000000, 0x1b2d39, 0x263522, 0x2c373a, 0x223f49, 0x3a3b3b, 0x354243, 0x384930, 0x39484d,
           0x444744, 0x42504d, 0x33585c, 0x46573c, 0x4e514c, 0x475656, 0x62534c, 0x535a53, 0x516146,
           0x505f5e, 0x5b6059, 0x5f674f, 0x5b6667, 0x64645c, 0x56735b, 0x696966, 0x656e5d, 0x7c645b,
           0x667368, 0x716f61, 0x6f726c, 0x6a7477, 0x6e7b62, 0x76776a, 0x8b7169, 0x767b72, 0x7d7d6e,
           0x787e7e, 0x7f8075, 0x8b7e76, 0x848576, 0x828481, 0x8b8879, 0x888a7e, 0x848a8c, 0x90887e,
           0xa68179, 0x8e8e89, 0x918f81, 0x919392, 0x999286, 0x9e988d, 0x999b9a, 0xbe928a, 0xa79e93,
           0xa4a4a2, 0xb4a79a, 0xb0afac, 0xc2b0a2, 0xbebdba, 0xcfc0b4, 0xd6d1cb, 0xece9e6]

def world(lat, lon):
    r = math.radians(lat)
    return int((lon + 180) / 360 * WORLD), int((1 - math.log(math.tan(r) + 1 / math.cos(r)) / math.pi) / 2 * WORLD)

def mpu(y): return 40075016.686 / WORLD / math.cosh(math.pi * (1 - 2 * y / WORLD))

def geocode(q):
    u = 'https://nominatim.openstreetmap.org/search?' + urllib.parse.urlencode({'q': q, 'format': 'json', 'limit': 1})
    r = json.load(urllib.request.urlopen(urllib.request.Request(u, headers=UA), timeout=30))
    if not r: sys.exit('Ville introuvable : ' + q)
    print('Centre :', r[0]['display_name']); return float(r[0]['lat']), float(r[0]['lon'])

def overpass(bbox, cache):
    b = '%.5f,%.5f,%.5f,%.5f' % bbox
    q = f'''[out:json][timeout:240][bbox:{b}];
(way[highway~"^(motorway|trunk|primary|secondary|tertiary|motorway_link|trunk_link|primary_link|secondary_link|tertiary_link|unclassified|residential|living_street)$"];
way[natural=water];relation[natural=water];way[waterway~"^(river|canal)$"];way[landuse=forest];way[natural=wood];relation[landuse=forest];relation[natural=wood];
way[leisure=park];way[railway=rail][!service];node[place~"^(city|town|village|suburb)$"];node[amenity=fuel];way[amenity=fuel];relation[type=restriction][restriction];
nw[shop=car_repair];nw[amenity=parking][access!~"^(private|no|customers|permit|permissive|delivery|employees|residents)$"][parking!~"^(street_side|lane|on_kerb|half_on_kerb|shoulder)$"];
node[highway=motorway_junction];nw[highway~"^(rest_area|services)$"];nw[amenity~"^(hospital|pharmacy)$"];nw[amenity=toilets][access!~"^(private|no|customers)$"];);
out body;>;out skel qt;'''
    f = os.path.join(cache, re.sub(r'[^0-9.]', '_', b) + '_v3.json')
    if os.path.exists(f): return json.load(open(f, encoding='utf-8'))
    for k in range(9):
        try:
            data = urllib.parse.urlencode({'data': q}).encode()
            raw = urllib.request.urlopen(urllib.request.Request(SERVERS[k % len(SERVERS)], data, UA), timeout=300).read(); j = json.loads(raw)
            if 'runtime error' in j.get('remark', ''): raise RuntimeError(j['remark'])
            open(f, 'wb').write(raw); return j
        except Exception as e:
            print('   serveur occupe (%s), nouvel essai...' % str(e)[:70]); time.sleep(5 + 5 * k)
    sys.exit('Echec du telechargement OpenStreetMap, relance plus tard (les morceaux deja recus sont conserves).')

def radars(bbox, cache):
    """Positions des radars fixes : elles servent seulement a tracer des zones larges, elles ne sont jamais ecrites dans la carte."""
    b = '%.5f,%.5f,%.5f,%.5f' % bbox; f = os.path.join(cache, re.sub(r'[^0-9.]', '_', b) + '_zones.json')
    if os.path.exists(f): return json.load(open(f, encoding='utf-8'))['elements']
    q = f'[out:json][timeout:60][bbox:{b}];node[highway=speed_camera];out body;'
    for k in range(6):
        try:
            raw = urllib.request.urlopen(urllib.request.Request(SERVERS[k % len(SERVERS)], urllib.parse.urlencode({'data': q}).encode(), UA), timeout=90).read(); j = json.loads(raw)
            if 'runtime error' in j.get('remark', ''): raise RuntimeError(j['remark'])
            open(f, 'wb').write(raw); return j['elements']
        except Exception as e: print('   zones : serveur occupe (%s), nouvel essai...' % str(e)[:70]); time.sleep(4 + 4 * k)
    print('   zones de danger indisponibles : carte creee sans elles.'); return []

def batiments(lat, lon, km, cache):
    """Contours des batiments, par morceaux de 4 km car il y en a beaucoup ; la geometrie seule, sans nom."""
    dlat, dlon = km / 111.2, km / 111.2 / math.cos(math.radians(lat)); n = max(1, math.ceil(2 * km / 4)); out = {}; rate = 0
    for i in range(n):
        for j in range(n):
            bb = (lat - dlat + 2 * dlat * i / n, lon - dlon + 2 * dlon * j / n, lat - dlat + 2 * dlat * (i + 1) / n, lon - dlon + 2 * dlon * (j + 1) / n)
            b = '%.5f,%.5f,%.5f,%.5f' % bb; f = os.path.join(cache, re.sub(r'[^0-9.]', '_', b) + '_bati.json'); els = None
            print(f'Batiments {i * n + j + 1}/{n * n}...', flush=True)
            if os.path.exists(f): els = json.load(open(f, encoding='utf-8'))['elements']
            else:
                q = f'[out:json][timeout:180][bbox:{b}];way[building][building!=no];out skel geom qt;'
                for k in range(9):
                    try:
                        raw = urllib.request.urlopen(urllib.request.Request(SERVERS[k % len(SERVERS)], urllib.parse.urlencode({'data': q}).encode(), UA), timeout=240).read(); jj = json.loads(raw)
                        if 'runtime error' in jj.get('remark', ''): raise RuntimeError(jj['remark'])
                        open(f, 'wb').write(raw); els = jj['elements']; break
                    except Exception as e: print('   serveur occupe (%s), nouvel essai...' % str(e)[:70]); time.sleep(5 + 5 * k)
            if els is None: rate += 1; continue
            for e in els:
                if e.get('type') == 'way' and e.get('geometry'): out[e['id']] = [world(p['lat'], p['lon']) for p in e['geometry'] if p]
    if rate: print(f'   {rate} morceau(x) de batiments manquent : relance plus tard pour les avoir (les autres sont gardes).')
    return out

def simplify(p, tol):                       # Douglas-Peucker ; renvoie les indices gardes
    n = len(p)
    if n < 3: return list(range(n))
    keep = bytearray(n); keep[0] = keep[-1] = 1; st = [(0, n - 1)]; t2 = tol * tol
    while st:
        a, b = st.pop(); ax, ay = p[a]; dx, dy = p[b][0] - ax, p[b][1] - ay; L = dx * dx + dy * dy; bd, bi = t2, -1
        for i in range(a + 1, b):
            ex, ey = p[i][0] - ax, p[i][1] - ay
            if L: t = max(0, min(1, (ex * dx + ey * dy) / L)); ex -= dx * t; ey -= dy * t
            d = ex * ex + ey * ey
            if d > bd: bd, bi = d, i
        if bi >= 0: keep[bi] = 1; st += [(a, bi), (bi, b)]
    return [i for i in range(n) if keep[i]]

def clip_line(p, x0, y0, x1, y1):
    out, cur = [], []
    for (ax, ay), (bx, by) in zip(p, p[1:]):
        t0, t1, dx, dy = 0.0, 1.0, bx - ax, by - ay; ok = True
        for d, q0, q1 in ((dx, x0 - ax, x1 - ax), (dy, y0 - ay, y1 - ay)):
            if d == 0:
                if q0 > 0 or q1 < 0: ok = False; break
            else:
                u, v = q0 / d, q1 / d
                if u > v: u, v = v, u
                t0, t1 = max(t0, u), min(t1, v)
        if not ok or t0 > t1:
            if len(cur) > 1: out.append(cur)
            cur = []; continue
        a, b = (ax + dx * t0, ay + dy * t0), (ax + dx * t1, ay + dy * t1)
        if not cur or t0 > 0:
            if len(cur) > 1: out.append(cur)
            cur = [a]
        cur.append(b)
        if t1 < 1: out.append(cur); cur = []
    if len(cur) > 1: out.append(cur)
    return out

def clip_poly(p, x0, y0, x1, y1):
    for ax, lim, s in ((0, x0, 1), (0, x1, -1), (1, y0, 1), (1, y1, -1)):
        o = []
        for i in range(len(p)):
            a, b = p[i - 1], p[i]; da, db = (a[ax] - lim) * s, (b[ax] - lim) * s
            if (da < 0) != (db < 0): t = da / (da - db); o.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
            if db >= 0: o.append(b)
        p = o
        if len(p) < 3: return []
    return p

def fold(s):
    s = s.replace('œ', 'oe').replace('Œ', 'OE').replace('ß', 'ss').replace('’', "'")
    return ''.join(c for c in unicodedata.normalize('NFD', s) if ord(c) < 128).upper()

def limit(t, cls):
    m = t.get('maxspeed', ''); r = re.match(r'^(\d+)\s*(mph)?$', m)
    if r: return min(255, round(int(r[1]) * (1.609 if r[2] else 1)))
    return {'urban': 50, 'rural': 80, 'motorway': 130, 'zone30': 30, 'living_street': 20, 'walk': 10}.get(m.split(':')[-1], 0)

class Names:
    def __init__(s): s.b = bytearray(b'\0'); s.d = {'': 0}
    def add(s, t):
        if t not in s.d: s.d[t] = len(s.b); s.b += t.replace('’', "'").replace('œ', 'oe').replace('Œ', 'OE').encode('latin-1', 'replace') + b'\0'
        return s.d[t]

def rings(rel, ways, role):
    segs = [list(ways[m['ref']]['nodes']) for m in rel['members'] if m['type'] == 'way' and (m['role'] or 'outer') == role and m['ref'] in ways]
    out = []
    while segs:
        r = segs.pop(); go = True
        while r[0] != r[-1] and go:
            go = False
            for i, s in enumerate(segs):
                if s[0] == r[-1]: r += s[1:]
                elif s[-1] == r[-1]: r += s[::-1][1:]
                elif s[-1] == r[0]: r = s[:-1] + r
                elif s[0] == r[0]: r = s[::-1][:-1] + r
                else: continue
                segs.pop(i); go = True; break
        out.append(r)
    return out

def build(lat, lon, km, out, cache, osm=None, kb=0):
    dlat, dlon = km / 111.2, km / 111.2 / math.cos(math.radians(lat)); n = max(1, math.ceil(2 * km / 14)); t0 = time.time()
    nodes, ways, rels, pois = {}, {}, {}, {}
    def lire(elements):
        for e in elements:
            if e['type'] == 'node':
                nodes[e['id']] = world(e['lat'], e['lon'])
                if 'tags' in e: pois[e['id']] = e['tags']
            elif e['type'] == 'way':
                if 'tags' in e or e['id'] not in ways: ways[e['id']] = e
            else: rels[e['id']] = e
    if osm:                                                    # donnees deja sur le disque, au format d'Overpass (essais, ou sans Internet)
        print('Lecture de', osm, flush=True); osm = json.load(open(osm, encoding='utf-8'))['elements']; lire(osm)
    else:
        for i in range(n):
            for j in range(n):
                print(f'Telechargement {i * n + j + 1}/{n * n}...', flush=True)
                bb = (lat - dlat + 2 * dlat * i / n, lon - dlon + 2 * dlon * j / n, lat - dlat + 2 * dlat * (i + 1) / n, lon - dlon + 2 * dlon * (j + 1) / n)
                lire(overpass(bb, cache)['elements'])
    print(f'{len(nodes)} points, {len(ways)} voies')
    M = mpu(world(lat, lon)[1]); names = Names(); cx, cy = world(lat, lon)
    X0, Y0 = world(lat + dlat, lon - dlon); X1, Y1 = world(lat - dlat, lon + dlon)
    # une voie telechargee peut depasser tres loin de la zone : on garde une marge
    mg = int(3000 / M); BX0, BY0, BX1, BY1 = X0 - mg, Y0 - mg, X1 + mg, Y1 + mg
    tiles = collections.defaultdict(lambda: ([[] for _ in range(16)], []))
    def add(lod, cls, pts, name=0, mx=0):
        sh = 28 - (14, 11, 8)[lod]; pts = [pts[i] for i in simplify(pts, (1.5, 18, 120)[lod] / M)]; poly = cls <= W_LAND
        if len(pts) < (4 if poly else 2): return
        xs, ys = [p[0] for p in pts], [p[1] for p in pts]
        if max(xs) < BX0 or min(xs) > BX1 or max(ys) < BY0 or min(ys) > BY1: return
        for ty in range(max(min(ys), BY0) >> sh, (min(max(ys), BY1) >> sh) + 1):
            for tx in range(max(min(xs), BX0) >> sh, (min(max(xs), BX1) >> sh) + 1):
                ox, oy = tx << sh, ty << sh; L = 1 << sh
                for pc in ([clip_poly(pts, ox, oy, ox + L, oy + L)] if poly else clip_line(pts, ox, oy, ox + L, oy + L)):
                    k = 1 << (sh - 14); q = []
                    for x, y in pc:
                        v = (int(min(16384, max(0, (x - ox) / k))), int(min(16384, max(0, (y - oy) / k))))
                        if not q or q[-1] != v: q.append(v)
                    if len(q) < (3 if poly else 2): continue
                    if poly and len(q) > 480: q = q[::len(q) // 480 + 1]
                    for a in range(0, len(q) - 1, 60000): tiles[(lod << 28 | tx << 14 | ty)][0][cls].append((mx, name, q[a:a + 60001]))
    def area(p): return abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, p[1:] + p[:1]))) / 2 * M * M
    def addpoly(cls, ids):
        p = [nodes[i] for i in ids if i in nodes]
        if len(p) < 4: return
        s = area(p)
        if s > 300: add(0, cls, p)
        if s > 60000: add(1, cls, p)
        if s > 4e6: add(2, cls, p)
    def pcls(t): return W_WATER if t.get('natural') == 'water' else W_WOOD if t.get('landuse') == 'forest' or t.get('natural') == 'wood' else W_PARK if t.get('leisure') == 'park' else -1
    for r in rels.values():
        c = pcls(r.get('tags', {}))
        if c >= 0:
            for q in rings(r, ways, 'outer'): addpoly(c, q)
            if c == W_WATER:
                for q in rings(r, ways, 'inner'): addpoly(W_LAND, q)
    drv = []; streets = collections.defaultdict(list); nsortie = 0
    for w in ways.values():
        t = w.get('tags')
        if not t: continue
        hw = ROAD.get(t.get('highway')); ids = [i for i in w['nodes'] if i in nodes]
        if len(ids) < 2: continue
        if hw is None:
            c = pcls(t)
            if c >= 0: addpoly(c, ids)
            elif t.get('waterway'): [add(l, W_RIVER, [nodes[i] for i in ids]) for l in (0, 1, 2)]
            elif t.get('railway'): add(0, W_RAIL, [nodes[i] for i in ids])
            continue
        if t.get('area') == 'yes': continue
        link = t['highway'].endswith('_link'); ref = t.get('ref', '').split(';')[0].strip(); nm = t.get('name', '')
        nm = ref + (' ' + nm if nm else '') if hw >= W_PRIM and ref and not link else nm or ref
        if link:                                               # bretelle : numero de sortie et directions, comme sur les panneaux
            jt = pois.get(w['nodes'][0], {}); jref = (t.get('junction:ref') or (jt.get('ref', '') if jt.get('highway') == 'motorway_junction' else '')).split(';')[0].strip()
            dst = ' / '.join(d.strip() for d in t.get('destination', '').split(';')[:2] if d.strip()); dref = t.get('destination:ref', '').split(';')[0].strip()
            dst = (dref + ' ' + dst).strip()
            if jref: nm = 'Sortie ' + jref + (' - ' + (dst or nm) if dst or nm else ''); nsortie += 1
            elif dst and not nm: nm = 'Dir. ' + dst
        mx = limit(t, hw); nid = names.add(nm[:60]); pts = [nodes[i] for i in ids]
        add(0, hw, pts, nid, mx)
        if hw >= W_SEC and not link: add(1, hw, pts, nid, mx)
        if hw >= W_PRIM and not link: add(2, hw, pts, nid, mx)
        if t.get('name') and not link: streets[t['name']].append(pts[len(pts) // 2])
        if t.get('motor_vehicle') in ('no', 'private') or t.get('access') in ('no', 'private') and t.get('motor_vehicle') not in ('yes', 'permissive', 'destination'): continue
        rb = t.get('junction') in ('roundabout', 'circular'); ow = t.get('oneway', '')
        ow = -1 if ow == '-1' else 1 if ow in ('yes', 'true', '1') or (ow != 'no' and (rb or t['highway'] in ('motorway', 'motorway_link'))) else 0
        sp = min(SPEED[hw], mx * .92) if mx else SPEED[hw]
        if hw == W_MOTOR and mx: sp = mx * .95
        if link: sp = min(sp, 50)
        if rb: sp = min(sp, 28)
        toll = t.get('toll') == 'yes' or t.get('toll:motorcar') == 'yes'
        drv.append((ids, ow, sp, nid, hw, rb, w['id'], toll))
    # --- graphe routier ---
    use = collections.Counter(i for d in drv for i in set(d[0])); par = {}
    def find(a):
        while par.setdefault(a, a) != a: par[a] = par[par[a]]; a = par[a]
        return a
    E = []; nb = collections.defaultdict(set)                                  # nb[voie, carrefour] : points voisins sur cette voie
    for ids, ow, sp, nid, hw, rb, wid, toll in drv:
        cut = [0] + [i for i in range(1, len(ids) - 1) if use[ids[i]] > 1] + [len(ids) - 1]; kept = []
        for a, b in zip(cut, cut[1:]):
            s = [a + i for i in simplify([nodes[i] for i in ids[a:b + 1]], 3 / M)]; kept += s if not kept else s[1:]
        for a, b in zip(kept, kept[1:]):
            u, v = ids[a], ids[b]
            if u == v: continue
            l = math.hypot(nodes[u][0] - nodes[v][0], nodes[u][1] - nodes[v][1]) * M
            if l > 6500: pass
            tm = max(1, min(65535, round(l / sp * 36))); ln = max(1, min(65535, round(l * 10))); nf = nid | (hw << 24) | (toll << 28) | (rb << 31)
            if ow >= 0: E.append((u, v, tm, ln, nf))
            if ow <= 0: E.append((v, u, tm, ln, nf))
            par[find(u)] = find(v); nb[wid, u].add(v); nb[wid, v].add(u)
    comp = collections.Counter(find(e[0]) for e in E); big = comp.most_common(1)[0][0] if comp else None
    E = [e for e in E if find(e[0]) == big]; ids = sorted({e[0] for e in E} | {e[1] for e in E}, key=lambda i: (nodes[i][1] >> 12, nodes[i][0])); ix = {n: i for i, n in enumerate(ids)}
    E = sorted((ix[a], ix[b], t, l, nf) for a, b, t, l, nf in E); first = [0] * (len(ids) + 1)
    for e in E: first[e[0] + 1] += 1
    for i in range(len(ids)): first[i + 1] += first[i]
    # --- interdictions de tourner : (carrefour, d'ou l'on vient, ou l'on ne peut pas aller) ---
    nxt = collections.defaultdict(set); bans = set()
    for e in E: nxt[e[0]].add(e[1])
    for r in rels.values():
        t = r.get('tags', {}); kind = t.get('restriction', '')
        if t.get('type') != 'restriction' or not re.match('(no|only)_', kind) or re.search('motorcar|motor_vehicle', t.get('except', '')): continue
        ro = lambda q, ty: [m['ref'] for m in r['members'] if m['role'] == q and m['type'] == ty]
        via = ro('via', 'node')
        if len(via) != 1 or via[0] not in ix: continue                       # un carrefour decrit par une voie entiere est ignore
        v = ix[via[0]]; fr = {ix[n] for w in ro('from', 'way') for n in nb.get((w, via[0]), ()) if n in ix and v in nxt[ix[n]]}
        to = {ix[n] for w in ro('to', 'way') for n in nb.get((w, via[0]), ()) if n in ix}
        if not to: continue
        for a in fr: bans |= {(v, a, c) for c in (nxt[v] - to if kind[0] == 'o' else nxt[v] & to) if c != a}
    bans = sorted(bans)
    # --- zones de danger : larges et decalees au hasard, pour ne jamais donner la position d'un radar ---
    zones = []; grid = collections.defaultdict(list); seen_z = []
    for ids_, ow, sp, nid, hw, rb, wid, toll in drv:
        for a, b in zip(ids_, ids_[1:]): grid[nodes[a][0] >> 12, nodes[a][1] >> 12].append((nodes[a], hw, sp))
    for e in ([e for e in osm if e['type'] == 'node' and e.get('tags', {}).get('highway') == 'speed_camera'] if osm else radars((lat - dlat, lon - dlon, lat + dlat, lon + dlon), cache)):
        x, y = world(e['lat'], e['lon']); near = [(math.hypot(q[0] - x, q[1] - y), hw, sp) for i in (-1, 0, 1) for j in (-1, 0, 1) for q, hw, sp in grid.get(((x >> 12) + i, (y >> 12) + j), ())]
        if not near: continue
        d, hw, sp = min(near); r = 2000 if hw == W_MOTOR else 1000 if sp > 50 else 300; rnd = random.Random(); a = rnd.uniform(0, 2 * math.pi); s = rnd.uniform(.25, .8) * r / M
        zx, zy = int(x + s * math.cos(a)), int(y + s * math.sin(a))
        if any(k == hw // W_MOTOR and math.hypot(zx - u, zy - v) * M < r * .7 for u, v, w, k in seen_z): continue       # deux zones presque confondues n'en font qu'une
        seen_z.append((zx, zy, r, hw // W_MOTOR))
    zones = seen_z
    # --- lieux, stations, index de recherche ---
    places = []; search = []
    for i, t in pois.items():
        x, y = nodes[i]
        if t.get('place') in PLACE and t.get('name'): places.append((x, y, PLACE[t['place']], t['name'], t['place']))
    def categorie(t):                                          # C carburant, P parking, G garage, A aire, H hopital, + pharmacie, T toilettes
        if t.get('amenity') == 'fuel': return 8, 'C', t.get('brand') or t.get('name') or 'Station'
        if t.get('amenity') == 'parking': return 9, 'P', ('Parking ' + t['name'] if t.get('name') and 'parking' not in t['name'].lower() else t.get('name', 'Parking')) + {'no': ' gratuit', 'yes': ' payant'}.get(t.get('fee'), '')
        if t.get('shop') == 'car_repair': return 10, 'G', t.get('name') or t.get('brand') or 'Garage'
        if t.get('highway') in ('rest_area', 'services'):
            nm = t.get('name') or ('Aire de service' if t['highway'] == 'services' else 'Aire de repos'); return 11, 'A', nm if nm.lower().startswith('aire') else 'Aire ' + nm
        if t.get('amenity') == 'hospital': return 12, 'H', t.get('name') or 'H\u00f4pital'
        if t.get('amenity') == 'pharmacy': return 13, '+', t.get('name') or 'Pharmacie'
        if t.get('amenity') == 'toilets': return 14, 'T', t.get('name') or 'Toilettes'
    def milieu(w): p = [nodes[i] for i in w['nodes'] if i in nodes]; return (sum(x for x, _ in p) // len(p), sum(y for _, y in p) // len(p)) if p else None
    svc = [(nodes[i], k) for i, t in pois.items() for k in [categorie(t)] if k] + [(m, k) for w in ways.values() if 'tags' in w for k in [categorie(w['tags'])] if k for m in [milieu(w)] if m]
    def poi(x, y, ty, nm, lods):
        for l in lods:
            sh = 28 - (14, 11, 8)[l]; tiles[(l << 28 | (x >> sh) << 14 | y >> sh)][1].append(((x & (1 << sh) - 1) >> sh - 14, (y & (1 << sh) - 1) >> sh - 14, ty, nm))
    for x, y, ty, nm, _ in places:
        poi(x, y, ty, names.add(nm), (0, 1, 2) if ty == 1 else (0, 1)); search.append(('V' + fold(nm), x, y))
    nlieux = collections.Counter()
    for (x, y), (ty, c, nm) in svc:
        nm = nm[:50]; poi(x, y, ty, names.add(nm), (0,)); search.append((c + fold(nm), x, y)); nlieux[c] += 1
    # --- batiments : contours seuls, dans des morceaux a part (grille de 835 m), que la PSP ne lit que de pres ---
    nbati = 0
    if kb > 0:
        bati = {w['id']: [nodes[i] for i in w['nodes'] if i in nodes] for w in ways.values() if 'building' in w.get('tags', {}) and w['tags']['building'] != 'no'} if osm else batiments(lat, lon, kb, cache)
        dla, dlo = kb / 111.2, kb / 111.2 / math.cos(math.radians(lat)); bx0, by0 = world(lat + dla, lon - dlo); bx1, by1 = world(lat - dla, lon + dlo)
        for p in bati.values():
            if len(p) > 1 and p[0] == p[-1]: p = p[:-1]
            if len(p) < 3 or area(p) < 15: continue                # abris de jardin et autres tout petits
            r = p + [p[0]]; p = [r[i] for i in simplify(r, .7 / M)][:-1]
            if len(p) < 3: continue
            mx_, my_ = sum(x for x, _ in p) // len(p), sum(y for _, y in p) // len(p)
            if not (bx0 <= mx_ <= bx1 and by0 <= my_ <= by1): continue
            tx, ty = mx_ >> 13, my_ >> 13; ox, oy = tx << 13, ty << 13
            q = [(max(-32000, min(32000, (x - ox) * 2)), max(-32000, min(32000, (y - oy) * 2))) for x, y in p]
            tiles[0xC0000000 | tx << 15 | ty][0][W_BATI].append((0, 0, q)); nbati += 1
    towns = [p for p in places if p[4] != 'suburb'] or places
    w8 = {'city': .25, 'town': .6, 'village': 1, 'suburb': 1}; seen = set()
    for nm, pts in streets.items():
        for x, y in pts:
            c = min(towns, key=lambda p: ((p[0] - x) ** 2 + (p[1] - y) ** 2) * w8[p[4]] ** 2)[3] if towns else ''
            if (nm, c) not in seen: seen.add((nm, c)); search.append(('R' + fold(nm)[:34] + (', ' + fold(c) if c else ''), x, y))
    search.sort(key=lambda s: ('VRCPGAH+T'.index(s[0][0]), s[0])); sb = [(x, y, names.add(s)) for s, x, y in search]
    if len(names.b) >= 1 << 24: sys.exit('Zone trop grande : reduis le rayon.')
    # --- ecriture ---
    body = bytearray(); idx = []; base = 96
    for key in sorted(tiles):
        cl, pl = tiles[key]; data = bytearray(4 + 17 * 4); off = []
        for c in range(16):
            off.append(len(data))
            for mx, nm, q in cl[c]:
                xs, ys = [p[0] for p in q], [p[1] for p in q]
                data += struct.pack('<BBHI4h', c, mx, len(q), nm, min(xs), min(ys), max(xs), max(ys)) + array.array('h', [v for p in q for v in p]).tobytes()
        off.append(len(data))
        for x, y, ty, nm in pl: data += struct.pack('<hhII', x, y, ty, nm)
        struct.pack_into('<HH17I', data, 0, 0, len(pl), *off); idx.append((key, base + len(body), len(data))); body += data
    o = base + len(body); parts = []
    def part(b):
        nonlocal o
        b += b'\0' * (-len(b) % 4); r = o; parts.append(b); o += len(b); return r
    o_idx = part(b''.join(struct.pack('<III', *i) for i in idx)); o_nodes = part(b''.join(struct.pack('<ii', *nodes[i]) for i in ids))
    o_first = part(struct.pack('<%dI' % len(first), *first)); o_edges = part(b''.join(struct.pack('<IHHI', e[1], *e[2:]) for e in E))
    o_bans = part(b''.join(struct.pack('<III', *b) for b in bans)); o_search = part(b''.join(struct.pack('<iiI', *s) for s in sb)); nsz = len(names.b); o_names = part(bytes(names.b))
    o_zones = part(b''.join(struct.pack('<iiii', *z) for z in zones))
    hdr = struct.pack('<13I6i5i', 0x32504d50, 1, len(idx), o_idx, len(ids), o_nodes, len(E), o_first, o_edges, len(sb), o_search, nsz, o_names, cx, cy, X0, Y0, X1, Y1, len(bans), o_bans, len(zones), o_zones, 7 | (8 if nbati else 0))   # 7 : peages, sorties et lieux connus ; 8 : batiments
    assert len(hdr) == base
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'wb') as f: f.write(hdr); f.write(body); [f.write(p) for p in parts]
    ram = (len(ids) * 20 + len(E) * 12 + len(bans) * 12 + nsz + len(sb) * 12) / 1e6
    peage = sum(e[3] for e in E if e[4] >> 28 & 1) / 1e4
    print(f'{out} : {os.path.getsize(out) / 1e6:.1f} Mo, {len(ids)} carrefours, {len(E)} troncons, {len(bans)} virages interdits, {len(zones)} zones de danger, {len(sb)} adresses, ~{ram:.0f} Mo de RAM, {time.time() - t0:.0f} s')
    print(f'   {peage:.0f} km de peage, {nsortie} sorties numerotees, {nlieux["A"]} aires, {nlieux["H"]} hopitaux, {nlieux["+"]} pharmacies, {nlieux["T"]} toilettes, {nbati} batiments')
    if ram > 26: print('ATTENTION : trop gros pour la memoire de la PSP. Reduis --rayon.')

# ---------- vue satellite : fichier .sat (photos telles quelles, la PSP les decode) ----------
def sat_liste(lat, lon, km, rmax):
    """Photos a prendre : niveau 16 (1,6 m par point) dans km, puis 41 % de rayon en plus a chaque niveau, jusqu'au 9 (toute la carte)."""
    out = []; r = math.radians(lat)
    for z in range(9, 17):
        n = 1 << z; cx = (lon + 180) / 360 * n; cy = (1 - math.log(math.tan(r) + 1 / math.cos(r)) / math.pi) / 2 * n
        rt = min(km * 2 ** ((16 - z) / 2), rmax) / (40075.016686 * math.cos(r) / n)     # rayon en tuiles
        for y in range(int(cy - rt), int(cy + rt) + 1):
            for x in range(int(cx - rt), int(cx + rt) + 1):
                dx, dy = max(x - cx, 0, cx - x - 1), max(y - cy, 0, cy - y - 1)
                if dx * dx + dy * dy <= rt * rt and 0 <= x < n and 0 <= y < n: out.append((z, x, y))
    return out

def sat_photo(z, x, y, cache, dossier):
    """Octets de la photo (JPEG ou PNG) ; None hors de la couverture de l'IGN ; False si le telechargement a echoue."""
    if dossier:
        for e in ('jpg', 'jpeg', 'png'):
            p = os.path.join(dossier, str(z), str(x), '%d.%s' % (y, e))
            if os.path.exists(p): return open(p, 'rb').read()
        return None
    p = os.path.join(cache, 'sat', str(z), str(x), '%d.jpg' % y)
    if os.path.exists(p): return open(p, 'rb').read() or None    # fichier vide : pas de photo ici
    for k in range(5):
        try:
            d = urllib.request.urlopen(urllib.request.Request(IGN.format(z=z, x=x, y=y), headers=UA), timeout=20).read()   # le serveur se fige parfois : on reessaie
            if d[:3] != b'\xff\xd8\xff': raise ValueError('pas une photo')
            break
        except urllib.error.HTTPError as e:
            if e.code in (400, 404): d = b''; break
            time.sleep(2 + 3 * k)
        except Exception: time.sleep(2 + 3 * k)
    else: return False
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p + '.tmp', 'wb') as f: f.write(d)
    os.replace(p + '.tmp', p); return d or None

def sat_palette(photos):
    """62 couleurs : celles de la region si Pillow est installe, sinon celles de la France entiere."""
    try: from PIL import Image
    except ImportError: return [(c >> 16, c >> 8 & 255, c & 255) for c in SAT_PAL], 0
    ims = []
    for k in random.Random(1).sample(sorted(photos), min(len(photos), 96)):
        try: ims.append(Image.open(io.BytesIO(photos[k])).convert('RGB').resize((64, 64)))
        except Exception: pass
    if not ims: return [(c >> 16, c >> 8 & 255, c & 255) for c in SAT_PAL], 0
    mos = Image.new('RGB', (64 * 12, 64 * ((len(ims) + 11) // 12)), ims[0].getpixel((0, 0)))
    for i, im in enumerate(ims): mos.paste(im, (i % 12 * 64, i // 12 * 64))
    q = mos.quantize(62, method=getattr(Image, 'Quantize', Image).MEDIANCUT, kmeans=3).getpalette()[:186]
    return [tuple(q[i:i + 3]) for i in range(0, len(q) - 2, 3)], 1

def sat_lut(pal):
    """Pour chaque couleur sur 15 bits, la case de palette la plus proche : 130 a 159, puis 224 a 255 (libres sur la PSP)."""
    pr = [(r, g, b, 130 + i if i < 30 else 194 + i) for i, (r, g, b) in enumerate(pal)]; lut = bytearray(32768)
    for r5 in range(32):
        dr = [3 * (r5 * 8 + 4 - p[0]) ** 2 for p in pr]
        for g5 in range(32):
            drg = [a + 4 * (g5 * 8 + 4 - p[1]) ** 2 for a, p in zip(dr, pr)]
            for b5 in range(32):
                b = b5 * 8 + 4; lut[r5 << 10 | g5 << 5 | b5] = pr[min(range(len(pr)), key=lambda i: drg[i] + 2 * (b - pr[i][2]) ** 2)][3]
    return bytes(lut)

def satellite(lat, lon, km, rmax, out, cache, dossier=None):
    t0 = time.time(); liste = sat_liste(lat, lon, km, rmax); photos = {}; rate = 0
    print(f'Vue satellite : {len(liste)} photos ' + (f'cherchees dans {dossier}' if dossier else "de l'IGN (la premiere fois, quelques minutes de telechargement)"), flush=True)
    with concurrent.futures.ThreadPoolExecutor(1 if dossier else 4) as ex:
        for i, (k, d) in enumerate(zip(liste, ex.map(lambda t: sat_photo(*t, cache, dossier), liste))):
            if d is False: rate += 1
            elif d: photos[k] = d
            if not dossier and i % 250 == 249: print(f'   {i + 1} / {len(liste)}', flush=True)
    if not photos: print("Vue satellite : aucune photo (hors de France, ou pas d'internet ?)"); return
    pal, region = sat_palette(photos); pal = (pal + pal[:1] * 62)[:62]
    keys = sorted(photos, key=lambda t: (t[0] << 24 | t[1], t[2])); n = len(keys); o_idx = 256 + 32768; off = o_idx + 16 * n; idx = []
    for k in keys: idx.append(struct.pack('<4I', k[0] << 24 | k[1], k[2], off, len(photos[k]))); off += len(photos[k])
    hdr = struct.pack('<4s7I', b'PSAT', 1, n, o_idx, len(pal), 256, min(k[0] for k in keys), max(k[0] for k in keys)) + bytes(c for p in pal for c in p)
    with open(out + '.tmp', 'wb') as f:
        f.write(hdr.ljust(256, b'\0')); f.write(sat_lut(pal)); f.write(b''.join(idx)); [f.write(photos[k]) for k in keys]
    os.replace(out + '.tmp', out)
    print(f'{out} : {os.path.getsize(out) / 1e6:.1f} Mo, {n} photos, couleurs ' + ('de la region' if region else 'de France (installe Pillow pour celles de ta region)') + f', {time.time() - t0:.0f} s')
    if rate: print(f'   {rate} photos manquent (serveur de l\'IGN occupe) : relance plus tard, celles deja prises sont gardees.')
    print('   Photos aeriennes : IGN, Licence Ouverte 2.0')

if __name__ == '__main__':
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--ville'); a.add_argument('--centre', help='lat,lon'); a.add_argument('--rayon', type=float, default=15, help='en km (defaut 15)')
    a.add_argument('--nom'); a.add_argument('--sortie', default='maps'); a.add_argument('--osm', help="fichier JSON d'Overpass deja telecharge (avec --centre)")
    a.add_argument('--batiments', type=float, default=-1, help='rayon des batiments en km (defaut : 12 km au plus ; 0 : sans batiments)')
    a.add_argument('--satellite', type=float, nargs='?', const=6, default=0, help='vue satellite : photos IGN nettes dans ce rayon en km (defaut 6), plus floues au-dela')
    a.add_argument('--satellite-dossier', help='photos deja sur le disque, en DOSSIER/z/x/y.jpg ou .png (au lieu de les telecharger)'); o = a.parse_args()
    if o.centre: la, lo = map(float, o.centre.split(','))
    elif o.ville and not o.osm: la, lo = geocode(o.ville)
    else: a.error('avec --osm, indique --centre' if o.osm else 'indique --ville ou --centre')
    nm = re.sub(r'[^A-Z0-9]+', '_', fold(o.nom or o.ville or 'carte')).strip('_')[:40] or 'CARTE'
    cache = os.path.join(o.sortie, 'cache')
    if not o.osm: os.makedirs(cache, exist_ok=True)
    kb = min(o.rayon, 12) if o.batiments < 0 else min(o.batiments, o.rayon)
    build(la, lo, o.rayon, os.path.join(o.sortie, nm + '.pmp'), cache, o.osm, kb)
    if o.satellite > 0 or o.satellite_dossier: satellite(la, lo, o.satellite or 6, o.rayon, os.path.join(o.sortie, nm + '.sat'), cache, o.satellite_dossier)
