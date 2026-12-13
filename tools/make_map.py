#!/usr/bin/env python3
"""Cree une carte hors ligne .pmp pour PROBE a partir d'OpenStreetMap (donnees ODbL).

  python make_map.py --ville "Orleans" --rayon 20
  python make_map.py --centre 47.90,1.90 --rayon 15 --nom maison

Aucune dependance : Python 3.8+ suffit. Copier ensuite le .pmp dans PSP/GAME/PROBE/maps/."""
import argparse, array, collections, json, math, os, random, re, struct, sys, time, unicodedata, urllib.parse, urllib.request

WORLD = 1 << 28
UA = {'User-Agent': 'probe-psp-map/1.0'}
SERVERS = ['https://overpass-api.de/api/interpreter', 'https://overpass.kumi.systems/api/interpreter', 'https://overpass.private.coffee/api/interpreter']
W_WOOD, W_PARK, W_WATER, W_LAND, W_RIVER, W_RAIL, W_MINOR, W_TERT, W_SEC, W_PRIM, W_TRUNK, W_MOTOR = range(12)
ROAD = {'motorway': W_MOTOR, 'trunk': W_TRUNK, 'primary': W_PRIM, 'secondary': W_SEC, 'tertiary': W_TERT, 'unclassified': W_MINOR,
        'residential': W_MINOR, 'living_street': W_MINOR}
ROAD.update({k + '_link': v for k, v in list(ROAD.items()) if v > W_MINOR})
SPEED = {W_MOTOR: 120, W_TRUNK: 95, W_PRIM: 68, W_SEC: 62, W_TERT: 50, W_MINOR: 34}
PLACE = {'city': 1, 'town': 2, 'village': 3, 'suburb': 3}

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
            raw = urllib.request.urlopen(urllib.request.Request(SERVERS[k % 3], data, UA), timeout=300).read(); j = json.loads(raw)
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
            raw = urllib.request.urlopen(urllib.request.Request(SERVERS[k % 3], urllib.parse.urlencode({'data': q}).encode(), UA), timeout=90).read(); j = json.loads(raw)
            if 'runtime error' in j.get('remark', ''): raise RuntimeError(j['remark'])
            open(f, 'wb').write(raw); return j['elements']
        except Exception as e: print('   zones : serveur occupe (%s), nouvel essai...' % str(e)[:70]); time.sleep(4 + 4 * k)
    print('   zones de danger indisponibles : carte creee sans elles.'); return []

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

def build(lat, lon, km, out, cache, osm=None):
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
    tiles = collections.defaultdict(lambda: ([[] for _ in range(12)], []))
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
            for mx, nm, q in (cl[c] if c < 12 else ()):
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
    hdr = struct.pack('<13I6i5i', 0x32504d50, 1, len(idx), o_idx, len(ids), o_nodes, len(E), o_first, o_edges, len(sb), o_search, nsz, o_names, cx, cy, X0, Y0, X1, Y1, len(bans), o_bans, len(zones), o_zones, 7)   # 7 : peages, sorties et lieux connus
    assert len(hdr) == base
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'wb') as f: f.write(hdr); f.write(body); [f.write(p) for p in parts]
    ram = (len(ids) * 20 + len(E) * 12 + len(bans) * 12 + nsz + len(sb) * 12) / 1e6
    peage = sum(e[3] for e in E if e[4] >> 28 & 1) / 1e4
    print(f'{out} : {os.path.getsize(out) / 1e6:.1f} Mo, {len(ids)} carrefours, {len(E)} troncons, {len(bans)} virages interdits, {len(zones)} zones de danger, {len(sb)} adresses, ~{ram:.0f} Mo de RAM, {time.time() - t0:.0f} s')
    print(f'   {peage:.0f} km de peage, {nsortie} sorties numerotees, {nlieux["A"]} aires, {nlieux["H"]} hopitaux, {nlieux["+"]} pharmacies, {nlieux["T"]} toilettes')
    if ram > 26: print('ATTENTION : trop gros pour la memoire de la PSP. Reduis --rayon.')

if __name__ == '__main__':
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--ville'); a.add_argument('--centre', help='lat,lon'); a.add_argument('--rayon', type=float, default=15, help='en km (defaut 15)')
    a.add_argument('--nom'); a.add_argument('--sortie', default='maps'); a.add_argument('--osm', help="fichier JSON d'Overpass deja telecharge (avec --centre)"); o = a.parse_args()
    if o.centre: la, lo = map(float, o.centre.split(','))
    elif o.ville and not o.osm: la, lo = geocode(o.ville)
    else: a.error('avec --osm, indique --centre' if o.osm else 'indique --ville ou --centre')
    nm = re.sub(r'[^A-Z0-9]+', '_', fold(o.nom or o.ville or 'carte')).strip('_')[:40] or 'CARTE'
    cache = os.path.join(o.sortie, 'cache')
    if not o.osm: os.makedirs(cache, exist_ok=True)
    build(la, lo, o.rayon, os.path.join(o.sortie, nm + '.pmp'), cache, o.osm)
