# PROBE : l'autoradio GPS pour PSP

Une appli homebrew pour PSP (pensée pour la PSP Street E1000) qui fait lecteur de musique, ordinateur de bord et GPS hors ligne, dans un décor pixel art des années 90. La vedette est une Ford Probe 16V.

![Captures d'écran](docs/captures.png)

*Captures faites sur une PSP simulée, avec la carte d'essai de Londres.*

## Installer

1. La PSP doit avoir un custom firmware : sans lui, aucune appli homebrew ne se lance.
2. Dans l'onglet [Actions](../../actions) du dépôt, ouvre la dernière compilation réussie et télécharge `PROBE-carte-memoire` (il faut être connecté à GitHub).
3. Décompresse, puis copie le dossier `PSP` à la racine de la carte mémoire.
4. Mets ta musique où tu veux sur la carte mémoire : l'appli la cherche partout. Un dossier = un disque. Seuls les dossiers des jeux et du système (`PSP/GAME`, `PSP/SAVEDATA`, `ISO`…) sont ignorés, pour ne pas lire leurs bruitages.
5. Sur la PSP : Jeu → Memory Stick → PROBE.

Formats lus : MP3, FLAC et WAV. Les titres, artistes et pochettes (MP3 et FLAC) sont affichés. L'appli reprend là où tu t'étais arrêté.

## Commandes

| Écran | Touches |
|---|---|
| Partout | L / R : changer d'écran (l'écran glisse). L et R ensemble : menu rapide (son, guidage, gros affichage, éclairage, décor, aléatoire, écran de nuit). START : lecture / pause. SELECT : écran de nuit, presque éteint (sauf sur K7) |
| K7 | Gauche / droite : piste (maintenir : avance rapide). Haut / bas : son. Rond : favori. Carré : aléatoire. Triangle : répétition. SELECT : décor (arrière, profil, cassette, plateau tournant, intérieur, oscilloscope, plasma, barres) |
| DISQUES | Haut / bas, X : ouvrir ou lire, rond : retour. Gauche / droite : lettre précédente ou suivante dans la liste des disques. Triangle : chercher un titre, un artiste ou un album. Carré : lire le disque, ou, une fois le disque ouvert, options du titre (favori, à suivre, note sur 5) |
| CARTE | Gauche / droite : morceau précédent ou suivant (mini-lecteur en bas à gauche). Haut / bas : zoom. Stick : explorer. X : recentrer. Carré : 2D / Mode 7. Triangle : menu GPS. Rond : arrêter le guidage. Avant le départ : X part, rond annule, gauche / droite change de type de trajet. Quand l'appli propose un parking ou une aire : X oui, rond non |
| BORD | X : armer le chrono 0-100. Carré : remettre le trajet à zéro. Triangle : page moyenne et carburant, où X deux fois note le plein, puis journal des trajets, où X montre la trace sur la carte |
| RÉGLAGES | Triangle / carré : rubrique suivante ou précédente (VOITURE, SON, GPS, PLUS, DÉMO). Haut / bas, gauche / droite : changer |

**Aide des touches** : en arrivant sur un écran, trois lignes en bas rappellent les touches. Une touche les cache. Elles s'affichent les cinq premiers jours ; RÉGLAGES → PLUS → Aide des touches : NON, 5 PREMIERS JOURS ou TOUJOURS.

**Écran de départ** : RÉGLAGES → VOITURE → Écran de départ : K7, CARTE, BORD, ou LE DERNIER (celui que tu regardais en coupant le contact).

Les réglages de tous les jours sont dans VOITURE, SON et GPS. Ceux qui servent rarement sont rangés dans PLUS.

## Musique

- **Notes** : de 0 à 5 étoiles, avec carré sur un titre dans DISQUES, ou « Note du morceau » dans le menu rapide (L + R). « Mes meilleurs » dans DISQUES rassemble les 4 et 5 étoiles. Les notes sont gardées dans `notes.dat`.
- **À suivre** : carré sur un titre, puis « À suivre » : il passe juste après le morceau en cours, sans changer la liste. Jusqu'à 32 titres.
- **Favoris** : rond sur K7. Ils se retrouvent en haut de DISQUES et dans `favoris.m3u`.
- **Listes de lecture** : pose un fichier `.m3u` ou `.m3u8` fait sur PC n'importe où sur la carte. Les morceaux sont retrouvés par leur nom si les chemins du PC ne correspondent pas.
- **Les plus écoutés** : dans DISQUES, tes 50 titres préférés. Un morceau compte après 30 secondes d'écoute.
- **Mix automatique** : dans DISQUES. Jusqu'à 40 morceaux, en alternant un favori, un jamais écouté et un oublié (pas entendu depuis un mois). X ouvre le mix en cours, carré en compose un nouveau et le lance.
- **Reprise par disque** : chaque dossier ou liste retient le morceau et l'endroit où tu l'as quitté (« REPREND 2:31 »).
- **Paroles** : pose un fichier `.lrc` à côté du morceau, avec le même nom. RÉGLAGES → Paroles : BANDEAU, PLEIN ÉCRAN ou NON.
- **Fondu** : de 0 à 6 secondes entre deux morceaux (4 au départ).
- **Égaliseur** : RÉGLAGES → Égaliseur, cinq curseurs de -12 à +12. Ton réglage devient le son PERSO.

## GPS

- **Avant de partir** : une fois la destination choisie, la carte montre tout le trajet avec la distance, la durée, l'heure d'arrivée, les kilomètres d'autoroute et, dedans, ceux à péage. X : partir. Gauche / droite : RAPIDE, COURT, SANS AUTOROUTE ou SANS PÉAGE. Rond : annuler. Si tu roules déjà (plus de 20 km/h pendant 4 secondes, avec le PSP-290), le guidage part tout seul.
- **Sans signal** : tu peux choisir la destination avant que le GPS ait trouvé ta position. Le calcul part dès que le signal arrive.
- **Voix** : « Dans deux cents mètres, tournez à droite ». RÉGLAGES → GPS → Guidage sonore : VOIX, BIPS ou MUET, et Volume de la voix : de TRÈS BAS à TRÈS FORT (un exemple se fait entendre). La musique baisse pendant les phrases.
- **Bandeau** : distance, sens, nom de la rue et manœuvre d'après. Quand deux virages se suivent de près, la voix enchaîne : « tournez à droite, puis tournez à gauche ».
- **Panneaux de sortie** : sur autoroute, le bandeau reprend le panneau de la route : fond bleu (vert sur les autres routes), numéro de sortie dans un cadre blanc, puis la direction indiquée. Le bandeau dit « PRENDS LA SORTIE ».
- **Côté de l'arrivée** : quand la destination est en retrait de la route, le bandeau dit si elle est à gauche ou à droite.
- **Détour** : un bouchon, des travaux ? Menu GPS → Détour. Les 3 prochains kilomètres sont évités, un message dit combien de minutes ça coûte, et les routes évitées s'affichent en tirets jaunes et noirs. S'il n'y a pas d'autre chemin, l'appli le dit et garde la route. Les routes évitées sont oubliées à la fin du trajet.
- **Zones de danger** : une alerte à l'entrée d'une zone large (600 m de large au moins, 2 km hors agglomération, 4 km sur autoroute). La position exacte des radars n'est ni affichée ni enregistrée dans la carte, car les avertisseurs de radars sont interdits en France. Il faut refaire la carte avec la nouvelle version de l'outil. À couper dans RÉGLAGES.
- **Diagnostic** : RÉGLAGES → Diagnostic GPS. L'appli relance le PSP-290, montre à quelle étape ça bloque, et écrit `PSP/GAME/PROBE/diagnostic.txt`. Ta position n'y figure pas.
- **Trajet en violet** : le chemin à suivre est un large trait violet, une couleur que rien d'autre n'a sur la carte ni sur les photos.
- **Menu GPS** (triangle sur CARTE) : adresse, derniers trajets, favoris, lieux utiles, détour, étapes, type de trajet, vue 2D / Mode 7, vue satellite, lieux importés, et « Voir tout le trajet » (X sur la carte revient sur la voiture).
- **Bâtiments** : de près, les bâtiments s'affichent au sol, en gris avec une petite ombre, en 2D comme en Mode 7. De plus loin ils s'effacent pour garder la carte lisible. Ils viennent d'OpenStreetMap : refais ta carte pour les avoir (voir plus bas).
- **Vue satellite** : Menu GPS → Vue satellite (ou RÉGLAGES → GPS). Les photos aériennes de l'IGN remplacent le fond de carte, en 2D comme en Mode 7. Les routes restent dessinées en traits fins, le trajet, la voiture et les lieux par-dessus. Le temps de lire une photo, la carte montre une version plus floue. Il faut une carte faite avec `--satellite` (voir plus bas), sinon un message le dit. « PHOTOS IGN » s'affiche dans le coin, comme le demande la licence.
- **Lieux utiles** : stations-service, parkings, garages, aires d'autoroute, hôpitaux, pharmacies et toilettes. Pendant un trajet, ceux qui sont sur ta route passent en premier, en vert, avec la distance par la route. Un lieu déjà dépassé ne compte plus.
- **Parking à l'arrivée** : à un kilomètre de la destination, l'appli propose le parking le plus proche (à moins de 600 m de l'arrivée). La question s'affiche sur l'écran CARTE. X : y aller. Rond : non. Une seule fois par destination.
- **Lieux importés** : exporte tes lieux en GPX sur PC (la plupart des logiciels de cartes et de randonnée le font) et copie le fichier dans `PSP/GAME/PROBE/lieux/`. Menu GPS → Lieux importés, les plus proches en premier. Jusqu'à 200 lieux.
- **Étapes** : choisis un lieu pendant un trajet, l'appli propose de l'ajouter en étape. Quatre au maximum, à retirer avec carré dans « Étapes du trajet ».
- **Trajet** : RAPIDE, COURT, SANS AUTOROUTE ou SANS PÉAGE. Les deux derniers évitent les autoroutes ou les péages autant que possible, sans les interdire : si c'est le seul chemin, il est pris.
- **Interdictions de tourner** : respectées quand elles figurent dans OpenStreetMap. Une carte faite avec une ancienne version de l'outil ne les contient pas, ni les péages, les numéros de sortie, les aires, hôpitaux, pharmacies et toilettes : refais-la. Les listes de lieux vides et le trajet SANS PÉAGE te le rappellent.

## Démo

RÉGLAGES → rubrique DÉMO, pour tout essayer à l'arrêt. Une touche arrête la démo et remet tes réglages.

- **Visite guidée** : décors, météo, façades, disques, carte, bord, gros affichage, menu rapide et écran de veille, trois secondes chacun.
- **Trajet simulé** : la source GPS passe en DÉMO, l'aperçu du trajet s'affiche, puis X fait rouler la voiture vers un point de la carte. À l'arrivée ou à l'arrêt du guidage, le GPS reprend tout seul sa source habituelle (le PSP-290).
- **Écouter la voix**, **Alertes** (vitesse, zone de danger, pause, plein), **Contact coupé** (compte à rebours de 10 s, sans mise en veille), **Écran de veille**, **Revoir le lancement**.

## Ambiance

- **Message d'accueil** : RÉGLAGES → VOITURE → Message d'accueil. Écris ton prénom : « Bonjour », « Bonsoir » ou « Bonne nuit » selon l'heure, au démarrage.
- **Peinture perso** : trois curseurs (teinte, saturation, luminosité) pour retrouver la couleur de ta carrosserie.
- **Façade** : FORD, ALU ou NEON. **Ambiance** : STUDIO, REFLETS, PLUIE, NEIGE ou BROUILLARD.
- **Lumière** : avec Éclairage sur AUTO, le décor suit l'heure (aube, plein jour, couchant, nuit), et les phares escamotables se lèvent à la tombée de la nuit.
- **Intérieur** : le compteur suit la vitesse du GPS. Le régime moteur est **estimé** d'après la vitesse ; sans GPS, son aiguille suit la musique.
- **Visualiseurs** : oscilloscope, plasma et barres géantes, en plein écran, à la suite des décors de K7 (SELECT). Le titre s'affiche quelques secondes à chaque changement de morceau ou appui.
- **Écran de veille** : à l'arrêt, sans toucher à rien pendant 2, 5 ou 10 minutes (ou jamais).
- **Clignotants et feux stop** : ils s'allument avant une manœuvre et au freinage, d'après le GPS.
- **Plateau tournant** : dans les décors, et automatiquement sur K7 après 30 secondes à l'arrêt ou en pause.

## Pensé pour la route

- **Guidage partout** : la prochaine manœuvre s'affiche sur tous les écrans. En mode BIPS, le son descend pour la gauche et monte pour la droite.
- **Gros affichage** : RÉGLAGES → Gros affichage. Sur K7, CARTE et BORD, seulement le titre, la vitesse et la prochaine manœuvre, en très grand. EN ROULANT l'active au-dessus de 12 km/h et le coupe à l'arrêt ; TOUJOURS le garde.
- **Journal** : les cent derniers trajets faits avec le GPS (date, distance, durée, moyenne, vitesse maxi). `PSP/GAME/PROBE/journal.csv` s'ouvre dans un tableur.
- **Trace** : chaque trajet est enregistré dans `PSP/GAME/PROBE/traces/`, en GPX. Le fichier s'ouvre sur PC dans la plupart des logiciels de cartes. À couper dans RÉGLAGES → Trace du trajet.
- **Rappel de pause** : la voix propose une pause après deux heures de conduite, puis toutes les demi-heures. Si une aire est sur ta route dans les 60 km (ou devant toi dans les 20 km, sans guidage), l'appli la propose : X y va, en étape si tu as un trajet. Quinze minutes d'arrêt remettent le compteur à zéro.
- **Trajet repris** : si tu coupes le contact en route, le guidage et la musique reprennent au démarrage suivant. Le menu GPS garde tes six dernières destinations.
- **Contact coupé** : quand le chargeur ne donne plus de courant, la musique se met en pause et la PSP s'endort au bout de 30 secondes. Une touche annule. Réglable dans RÉGLAGES → Arrêt contact coupé.
- **Mode éco** : RÉGLAGES → PLUS. BATTERIE < 30 % (sans chargeur) ou TOUJOURS : processeur ralenti, 30 images par seconde, sans lignes CRT. « ECO » s'affiche en haut.
- **Batterie de la PSP** : son niveau s'affiche en haut. À 10 %, sans chargeur, un bip, un message, l'icône clignote, et tout est enregistré tout de suite.
- **Volume route** : remonte les passages faibles, couverts par le bruit du moteur. À activer dans RÉGLAGES.
- **Carburant** : l'autonomie est une **estimation**, calculée avec les kilomètres du GPS, ta consommation moyenne et la taille du réservoir (à régler, 9 L/100 et 58 L au départ). Garde un œil sur la vraie jauge.

## Fiable

- **Copies de secours** : à chaque enregistrement, l'ancienne version de chaque fichier est gardée à côté (`probe.bak`, `notes.dat.bak`…). Les fichiers sont d'abord écrits à part, puis mis en place : couper le contact pendant une écriture ne les abîme pas. Si un fichier devient quand même illisible (carte mémoire fatiguée), l'appli reprend sa copie sans rien demander.
- **Rapport de problèmes** : RÉGLAGES → PLUS → Rapport de problèmes. Les derniers soucis, datés : morceau illisible, carte abîmée, GPS qui ne répond pas, fichier repris de sa copie. Carré efface. Tout est aussi dans `PSP/GAME/PROBE/rapport.txt`, à envoyer si tu signales un problème.
- **Carte abîmée** : un morceau de carte illisible est sauté, le reste s'affiche. Si le réseau routier est abîmé, la carte reste visible sans guidage.
- **Démarrage de secours** : si la PSP s'est bloquée juste après le lancement (un morceau abîmé, par exemple), le lancement suivant ne reprend ni la musique ni le trajet. Un message le dit, et le rapport de problèmes note le morceau en cause. Le fichier `PSP/GAME/PROBE/probe.run` sert à le savoir : laisse-le.
- **Heure juste** : au premier signal GPS, puis toutes les dix minutes, l'appli compare l'horloge de la PSP à l'heure des satellites, heure d'été comprise. Si la PSP avance ou retarde de plus d'une minute, l'heure affichée est corrigée, et un message le dit au-delà de deux minutes. Le journal, les traces et le rapport prennent l'heure corrigée. L'horloge de la PSP elle-même n'est pas touchée.
- **Carte mémoire pleine** : au lancement, puis toutes les cinq minutes, l'appli regarde la place libre. Sous 2 Mo, un message prévient : les sauvegardes risquent de ne plus passer.
- **Réglages d'usine** : RÉGLAGES → PLUS → Réglages d'usine, X deux fois. Les réglages reviennent à zéro, mais tes lieux, favoris, compteurs, consommation, prénom, musique et trajet en cours sont gardés.

## Faire la carte de ta région

La carte fournie couvre Londres et ne sert qu'aux essais. Pour la tienne, il faut Python 3.8 ou plus sur le PC :

```
python tools/make_map.py --ville "Orléans" --rayon 20
```

Le fichier `.pmp` arrive dans `maps/`. Copie-le dans `PSP/GAME/PROBE/maps/` sur la carte mémoire, puis choisis-le dans RÉGLAGES → Carte. `--centre 47.90,1.90 --nom maison` marche aussi à la place de `--ville`.

La carte contient les routes, les noms de rues, les péages, les numéros et directions de sortie, les stations-service, parkings, garages, aires, hôpitaux, pharmacies et toilettes, et les bâtiments dans 12 km autour du centre (`--batiments 20` pour 20 km, `--batiments 0` pour s'en passer). Une carte faite avec une ancienne version de l'outil marche toujours, mais sans ces nouveautés.

Si tu as déjà la réponse d'Overpass dans un fichier (format JSON), `--osm fichier.json --centre 46.80,4.43` fabrique la carte sans rien télécharger.

**Vue satellite** (France seulement) :

```
python tools/make_map.py --ville "Le Creusot" --rayon 15 --satellite
```

`--satellite` ajoute un fichier `.sat` à côté du `.pmp` : les photos aériennes de l'IGN, nettes (1,6 m par point) dans 6 km autour du centre, de plus en plus floues au-delà jusqu'au bord de la carte. `--satellite 10` les rend nettes sur 10 km. Copie les deux fichiers dans `PSP/GAME/PROBE/maps/`. Pour 6 km, compte environ 1 400 photos, 26 Mo et quelques minutes de téléchargement la première fois. Les photos restent ensuite dans `maps/cache/sat/` : refaire la carte ne les télécharge plus. Si le serveur de l'IGN est occupé, relance plus tard : seules les photos manquantes sont reprises.

Avec [Pillow](https://pypi.org/project/pillow/) installé (`pip install pillow`), les couleurs sont choisies d'après les photos de ta région. Sans Pillow, l'outil prend une palette faite pour toute la France, un peu plus terne. `--satellite-dossier DOSSIER` prend des photos déjà sur le disque (`DOSSIER/z/x/y.jpg` ou `.png`) au lieu de les télécharger.

## Le GPS PSP-290

Branche le module sur la prise USB, puis lance l'appli. La première localisation peut prendre plusieurs minutes, dehors et à l'arrêt.

**Sur PSP Street, la compatibilité n'est pas prouvée.** Le vendeur que j'ai consulté annonce seulement les PSP-1000, 2000 et 3000. La Street a bien une prise d'accessoires alimentée, mais je n'ai trouvé aucune confirmation officielle pour le GPS. En cas d'échec, lance RÉGLAGES → Diagnostic GPS et garde le fichier `diagnostic.txt`.

Sans module, RÉGLAGES → Source GPS → DEMO simule une voiture qui roule sur la carte.

## Dans la voiture

- **Son** : un câble jack 3,5 mm entre la prise casque de la PSP (son haut-parleur est mono) et l'entrée AUX de l'autoradio, ou un adaptateur cassette.
- **Courant** : le GPS occupe la prise USB, donc alimente la PSP par sa prise ronde DC IN 5 V.
- **Fixation** : hors de la zone des airbags et du champ de vision. Règle l'itinéraire à l'arrêt.

## Limites connues

- L'itinéraire dépend d'OpenStreetMap : il peut manquer un sens unique ou une interdiction. Les panneaux ont toujours raison.
- Les limitations de vitesse viennent d'OpenStreetMap et peuvent manquer ou être fausses.
- Pas de trafic en direct : tout est hors ligne.
- La vue satellite ne couvre que la France : les photos viennent de l'IGN. Elles ont quelques années et ne montrent pas les travaux récents.

## Compiler soi-même

Avec [pspdev](https://github.com/pspdev/pspdev) : `make`. Les graphismes se régénèrent avec `python tools/gen_assets.py`.

`make -C test` (sous Linux) fait tourner toute l'appli sur une PSP simulée : musique, itinéraire, bâtiments, vue satellite (avec des photos inventées), coupure de contact, fichiers, carte et photos abîmés, batterie faible, touches au hasard. GitHub le lance à chaque envoi. `GRAINE=3 ACTIONS=3000 test/banc 8 dossier` appuie au hasard plus longtemps, sur une copie de `test/racine`.

## Crédits

- Cartes : © les contributeurs [OpenStreetMap](https://www.openstreetmap.org/copyright), licence ODbL.
- Photos aériennes : © IGN, [Licence Ouverte 2.0](https://www.etalab.gouv.fr/licence-ouverte-open-licence/).
- Décodeurs [dr_libs](https://github.com/mackron/dr_libs) et [stb_image](https://github.com/nothings/stb), police font8x8 : domaine public.
- Voix : synthèse [Piper](https://github.com/rhasspy/piper), modèle français entraîné sur le corpus [SIWIS](https://datashare.ed.ac.uk/handle/10283/2353), licence [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Pour mettre ta propre voix : `tools/voix.py`.

Projet personnel, sans lien avec Ford ni Sony.

## Redessiner la voiture

Tous les dessins de la Probe sont des PNG transparents dans le dossier `art/` : ouvre-les dans Photoshop, modifie-les au crayon
(outil 1 pixel) en gardant leur taille, puis lance `python tools/gen_assets.py`. `av_0` à `av_3` : 3/4 avant (phares fermés, à mi-course,
levés, allumés) ; `ar_0` : 3/4 arrière ; `cote_*` / `coten_*` : profil jour / nuit, trois positions de roue ; `car_rear` / `car_rear_n` : dos, feux éteints / allumés ; `carte_*` / `carten_*` : vue de 3/4 dessus pour la carte, trois angles, jour / nuit ; `tour_00` à `tour_24` : plateau tournant, du dos à l'avant.
