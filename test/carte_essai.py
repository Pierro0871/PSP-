#!/usr/bin/env python3
"""Petite carte d'essai, inventee, au format d'Overpass : autoroute a peage avec sortie 27, nationale gratuite,
aires, hopital, pharmacie, toilettes, parkings, batiments. make -C test en fait ESSAI.pmp avec tools/make_map.py --osm."""
import json, math, sys
LAT, LON = 46.80, 4.43                                   # vers Le Creusot ; x vers l'est, y vers le nord, en metres
el = []; nid = [1000]
def pt(x, y, **tags):
    nid[0] += 1; e = {'type': 'node', 'id': nid[0], 'lat': LAT + y / 111320, 'lon': LON + x / (111320 * math.cos(math.radians(LAT)))}
    if tags: e['tags'] = {k.replace('__', ':'): v for k, v in tags.items()}
    el.append(e); return nid[0]
def voie(ids, **tags): nid[0] += 1; el.append({'type': 'way', 'id': nid[0], 'nodes': ids, 'tags': {k.replace('__', ':'): v for k, v in tags.items()}}); return nid[0]
def zone(x, y, r, **tags): ids = [pt(x - r, y - r), pt(x + r, y - r), pt(x + r, y + r), pt(x - r, y + r)]; return voie(ids + ids[:1], **tags)

AUTO = dict(highway='motorway', oneway='yes', toll='yes', ref='A 6', name='Autoroute du Soleil', maxspeed='130')
# nationale N 80, gratuite, a double sens, limitee a 70
n80 = {x: pt(x, -1500) for x in sorted(set(range(-200, 6201, 600)) | {0, 5600})}
voie([n80[x] for x in sorted(n80)], highway='trunk', ref='N 80', name='Route Centre-Europe Atlantique', maxspeed='70')   # traverse des villages : plus lente que l'autoroute
# autoroute A 6, deux chaussees a sens unique
est = {x: pt(x, 270) for x in (0, 600, 1000, 1500, 2000, 2500, 3000, 3500, 4000, 4500)}
est[5000] = pt(5000, 270, highway='motorway_junction', ref='27', name='Le Creusot'); est[5500] = pt(5500, 270); est[6000] = pt(6000, 270)
voie([est[x] for x in sorted(est)], **AUTO)
ouest = {x: pt(x, 300) for x in range(0, 6001, 400)}
voie([ouest[x] for x in sorted(ouest, reverse=True)], **AUTO)
# depart : Torcy, rue de la Gare entre la nationale et l'autoroute
gare = [n80[0], pt(0, -1000), pt(0, -600), pt(0, -100)]
voie(gare, highway='residential', name='Rue de la Gare')
voie([gare[3], pt(300, 120), est[600]], highway='motorway_link', oneway='yes')                     # entree vers l'est
voie([ouest[400], pt(200, 150), gare[3]], highway='motorway_link', oneway='yes', destination='Torcy')   # sortie de la chaussee ouest
# arrivee : sortie 27, avenue de la Republique jusqu'a la mairie, puis la nationale
rep = [pt(5400, -200), pt(5500, -400), pt(5600, -600), pt(5600, -1000), n80[5600]]
voie([est[5000], pt(5150, 240), pt(5300, 100), rep[0]], highway='motorway_link', oneway='yes', destination='Chalon-sur-Saône;Montceau-les-Mines')
voie([rep[0], pt(5700, 0), ouest[5600]], highway='motorway_link', oneway='yes')                     # entree vers l'ouest
voie(rep, highway='residential', name='Avenue de la République')
voie([rep[2], pt(5900, -600)], highway='residential', name='Rue de la Mairie')
# lieux
pt(0, -600, place='village', name='Torcy'); pt(3000, -800, place='town', name='Le Creusot')
pt(3000, 255, highway='rest_area', name='Aire de la Combe'); zone(2000, 240, 15, highway='services', name='Aire du Creusot')
zone(5450, -850, 40, amenity='hospital', name='Hôtel-Dieu'); pt(100, -650, amenity='pharmacy', name='Pharmacie de la Gare'); pt(3000, -1480, amenity='toilets')
pt(5650, -650, amenity='parking', name='Parking de la Mairie', fee='no'); pt(4200, -1450, amenity='parking', name='Parking du Stade')
pt(2500, -1480, amenity='fuel', brand='Total')
# batiments : maisons le long de la rue de la Gare et de la rue de la Mairie, l'hopital ; un abri trop petit et un "building=no", ignores
def bat(x, y, w, h, **tags): ids = [pt(x - w / 2, y - h / 2), pt(x + w / 2, y - h / 2), pt(x + w / 2, y + h / 2), pt(x - w / 2, y + h / 2)]; return voie(ids + ids[:1], **(tags or {'building': 'house'}))
for y in range(-1400, -149, 35):
    if abs(y + 600) > 30: bat(-24, y, 12, 10); bat(24, y + 12, 10, 14)
for x in range(5640, 5900, 30): bat(x, -575, 14, 12); bat(x + 10, -628, 12, 12)
bat(5450, -850, 50, 30, building='hospital'); bat(5530, -560, 30, 18, building='yes', name='Mairie')
bat(45, -900, 3, 3, building='shed'); bat(-60, -900, 12, 12, building='no')
json.dump({'elements': el}, open(sys.argv[1], 'w', encoding='utf-8') if len(sys.argv) > 1 else sys.stdout, ensure_ascii=False)
