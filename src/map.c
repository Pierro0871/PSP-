// Carte vectorielle hors ligne (format .pmp cree par tools/make_map.py), vue 2D ou facon Mode 7.
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include "gfx.h"
#include "app.h"

#define WORLD 268435456.0
typedef struct { unsigned int key, off, size; } TIdx;
typedef struct { unsigned int magic, ver, ntiles, o_idx, nnodes, o_nodes, nedges, o_first, o_edges, nsearch, o_search, names, o_names;
                 int cx, cy, x0, y0, x1, y1, nbans, o_bans, nzones, o_zones, feat; } Hdr;   // feat : MF_PEAGE...
typedef struct { unsigned char cls, max; unsigned short n; unsigned int name; short x0, y0, x1, y1; } Way;   // suivi de n x 2 short
typedef struct { short x, y; unsigned int type, name; } Poi;
enum { W_WOOD, W_PARK, W_WATER, W_LAND, W_RIVER, W_RAIL, W_MINOR, W_TERT, W_SEC, W_PRIM, W_TRUNK, W_MOTOR, W_BATI, W_POI = 16 };
#define NCACHE 48
static struct { unsigned int key, age; unsigned char *d; int size; } cache[NCACHE];
static unsigned int tickn; static int cache_bytes, budget;

int map_ok, map_cx, map_cy, map_nnodes, map_nedges, map_nsearch, map_feat;
Node *map_nodes; unsigned int *map_first; Edge *map_edges; Search *map_search; char *map_names; Ban *map_bans; int map_nbans; Zone *map_zones; int map_nzones;
static TIdx *idx; static int nidx; static MFile mf; static unsigned int names_size;
static const int lz[3] = {14, 11, 8};

double world_mpu(int y) { return 40075016.686 / WORLD / cosh(M_PI * (1 - 2 * y / WORLD)); }
void ll_to_world(double lat, double lon, int *x, int *y) {
    double r = lat * M_PI / 180; *x = (lon + 180) / 360 * WORLD; *y = (1 - log(tan(r) + 1 / cos(r)) / M_PI) / 2 * WORLD;
}
void world_to_ll(int x, int y, double *lat, double *lon) { *lon = x / WORLD * 360 - 180; *lat = atan(sinh(M_PI * (1 - 2 * y / WORLD))) * 180 / M_PI; }
static float mpu_f(int y) { static int ly = -999999; static float m; if (abs(y - ly) > 20000) { ly = y; m = world_mpu(y); } return m; }  // evite les doubles logiciels
float dist_m(int x0, int y0, int x1, int y1) {
    float m = mpu_f(y0);
    float dx = x1 - x0, dy = y1 - y0; return sqrtf(dx * dx + dy * dy) * m;
}

static void drop_cache(void) { for (int i = 0; i < NCACHE; i++) { free(cache[i].d); cache[i].d = 0; } cache_bytes = 0; }
static void *load(unsigned int off, unsigned int n) {             // morceau du fichier, 0 s'il deborde ou si la memoire manque
    if (!n || n > 64000000 || off > (unsigned)mf.size || n > (unsigned)mf.size - off) return 0;
    void *p = malloc(n); if (!p) { rapport("Memoire pleine en lisant la carte %s", cfg.map); return 0; }
    if (mf_seek(&mf, off) < 0 || mf_read(&mf, p, n) != (int)n) { free(p); p = 0; } return p;
}
#define TROP (1u << 24)                                          // aucun nombre de l'en-tete ne depasse ca
static unsigned int bad[16]; static int nbad;                    // morceaux abimes : on ne les relit pas a chaque image

int map_open(const char *path) {
    Hdr h; const char *nom = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
    if (map_ok) { map_ok = 0; mf_close(&mf); } map_feat = 0; sat_open(0);
    drop_cache(); free(idx); free(map_nodes); free(map_first); free(map_edges); free(map_search); free(map_names); free(map_bans); map_bans = 0; map_nbans = 0; free(map_zones); map_zones = 0; map_nzones = 0;
    idx = 0; map_nodes = 0; map_first = 0; map_edges = 0; map_search = 0; map_names = 0; map_nnodes = map_nedges = map_nsearch = nidx = 0; nbad = 0;
    if (mf_open(&mf, path) < 0) { rapport("Carte %s : impossible d'ouvrir le fichier", nom); return -1; }
    if (mf_read(&mf, &h, sizeof h) != sizeof h || h.magic != 0x32504d50 || h.ver != 1 || h.ntiles >= TROP || h.names >= 64000000) { mf_close(&mf); rapport("Carte %s : ce n'est pas une carte PROBE, ou elle est abimee", nom); return -1; }
    idx = load(h.o_idx, h.ntiles * sizeof *idx); map_names = load(h.o_names, h.names);
    if (!idx || !map_names) { free(idx); free(map_names); idx = 0; map_names = 0; mf_close(&mf); rapport("Carte %s : fichier incomplet", nom); return -1; }
    nidx = h.ntiles; names_size = h.names; map_names[names_size - 1] = 0; map_cx = h.cx; map_cy = h.cy;
    for (int i = 1; i < nidx; i++) if (idx[i].key <= idx[i - 1].key) { nidx = 0; rapport("Carte %s : index abime, carte vide", nom); break; }
    if (h.nsearch < TROP && (map_search = load(h.o_search, h.nsearch * sizeof *map_search))) {
        map_nsearch = h.nsearch; for (int i = 0; i < map_nsearch; i++) if (map_search[i].name + 1 >= names_size) { map_nsearch = 0; rapport("Carte %s : adresses abimees, recherche coupee", nom); break; } }
    if (h.nnodes < TROP && h.nedges < TROP) { map_nodes = load(h.o_nodes, h.nnodes * sizeof *map_nodes); map_first = load(h.o_first, (h.nnodes + 1) * 4); map_edges = load(h.o_edges, h.nedges * sizeof *map_edges); }
    if (map_nodes && map_first && map_edges) {                  // reseau routier : chaque lien doit tomber sur un carrefour qui existe
        int ok = map_first[0] == 0 && map_first[h.nnodes] <= h.nedges;
        for (unsigned int i = 0; ok && i < h.nnodes; i++) if (map_first[i + 1] < map_first[i]) ok = 0;
        for (unsigned int k = 0; ok && k < h.nedges; k++) if (map_edges[k].to >= h.nnodes || (map_edges[k].name & 0xffffff) >= names_size) ok = 0;
        if (ok) { map_nnodes = h.nnodes; map_nedges = h.nedges; } else rapport("Carte %s : reseau routier abime, pas de guidage", nom);
    } else if (h.nnodes) rapport("Carte %s : reseau routier illisible, pas de guidage", nom);
    if (map_nnodes && h.nbans > 0 && h.nbans < TROP && (map_bans = load(h.o_bans, h.nbans * sizeof *map_bans))) {
        int ok = 1; for (int i = 0; i < (int)h.nbans; i++) if (map_bans[i].via >= (unsigned)h.nnodes || map_bans[i].from >= (unsigned)h.nnodes || map_bans[i].to >= (unsigned)h.nnodes) ok = 0;
        if (ok) map_nbans = h.nbans; }
    if (h.nzones > 0 && h.nzones < 20000 && (map_zones = load(h.o_zones, h.nzones * sizeof *map_zones))) map_nzones = h.nzones;
    if (!map_nnodes) { free(map_nodes); free(map_first); free(map_edges); map_nodes = 0; map_first = 0; map_edges = 0; }
    void *probe = malloc(14000000); budget = probe ? 8000000 : 2500000; free(probe);
    map_feat = h.feat < 256 ? h.feat : 0; map_ok = 1; sat_open(path); return 0;
}

void map_list_next(int dir) {
    static char names[32][64]; int n = 0, cur = -1; char p[400]; SceIoDirent e;
    snprintf(p, sizeof p, "%s/maps", app_dir); SceUID d = sceIoDopen(p); if (d < 0) return;
    memset(&e, 0, sizeof e);
    while (sceIoDread(d, &e) > 0 && n < 32) {
        const char *x = strrchr(e.d_name, '.');
        if (e.d_name[0] != '.' && x && !strcasecmp(x, ".pmp") && strlen(e.d_name) < 64) { strcpy(names[n], e.d_name); if (!strcmp(e.d_name, cfg.map)) cur = n; n++; }
        memset(&e, 0, sizeof e);
    }
    sceIoDclose(d);
    if (!n) { cfg.map[0] = 0; return; }
    if (cur < 0) cur = 0; else cur = (cur + dir + n) % n;
    strcpy(cfg.map, names[cur]); snprintf(p, sizeof p, "%s/maps/%s", app_dir, names[cur]); map_open(p);
}

static int tile_ok(const unsigned char *d, unsigned int size) {   // chaque trace et chaque point tient dans le morceau, bien aligne
    if (size < 72) return 0;
    const unsigned int *off = (const unsigned int *)(d + 4); unsigned int npoi = ((const unsigned short *)d)[1];
    for (int c = 0; c < 17; c++) if (off[c] < 72 || off[c] > size || off[c] & 3 || (c && off[c] < off[c - 1])) return 0;
    for (int c = 0; c < 16; c++) for (unsigned int p = off[c]; p < off[c + 1];) {
        if (off[c + 1] - p < sizeof(Way)) return 0;
        unsigned int l = sizeof(Way) + ((const Way *)(d + p))->n * 4u; if (l > off[c + 1] - p) return 0; p += l;
    }
    return npoi * sizeof(Poi) <= size - off[16];
}
static unsigned char *tile_k(unsigned int key, int *loads) {      // morceau de la carte, lu au besoin (loads : lectures permises)
    int a = 0, b = nidx - 1, f = -1;
    for (int i = 0; i < NCACHE; i++) if (cache[i].d && cache[i].key == key) { cache[i].age = tickn; return cache[i].d; }
    while (a <= b) { int m = (a + b) / 2; if (idx[m].key == key) { f = m; break; } if (idx[m].key < key) a = m + 1; else b = m - 1; }
    if (f < 0 || *loads <= 0) return 0;
    for (int i = 0; i < nbad; i++) if (bad[i] == key) return 0;
    (*loads)--;
    for (;;) {                                                   // libere la plus ancienne si besoin
        int o = -1, slot = -1;
        for (int i = 0; i < NCACHE; i++) { if (!cache[i].d) slot = i; else if (cache[i].age != tickn && (o < 0 || cache[i].age < cache[o].age)) o = i; }
        if (slot >= 0 && (cache_bytes + (int)idx[f].size < budget || o < 0)) {
            unsigned char *d = load(idx[f].off, idx[f].size);
            if (d && !tile_ok(d, idx[f].size)) { free(d); d = 0; rapport("Carte %s abimee : un morceau est ignore", cfg.map); }
            if (!d) { bad[nbad++ & 15] = key; if (nbad > 16) nbad = 16; return 0; }
            cache[slot].d = d; cache[slot].key = key; cache[slot].age = tickn; cache[slot].size = idx[f].size; cache_bytes += idx[f].size; return d;
        }
        if (o < 0) return 0;
        cache_bytes -= cache[o].size; free(cache[o].d); cache[o].d = 0;
    }
}

static unsigned char *tile(int l, int x, int y, int *loads) { return tile_k((unsigned)l << 28 | x << 14 | y, loads); }

// ---------- projection ----------
#define D0 70.0f                 // recul de la camera en pixels
#define ZN 38.0f
#define ZF 520.0f
static struct { float ca, sa, sc, hy; const View *v; } P;
static void setup(const View *v) {
    float h = v->hdg / 57.29578f; P.ca = cosf(h); P.sa = sinf(h); P.sc = mpu_f(v->cy) / v->mpp; P.v = v;
    P.hy = v->y0 + (v->cary - v->y0) * .12f;
}
static inline void rot(float dx, float dy, float *rx, float *ry) { *rx = (dx * P.ca + dy * P.sa) * P.sc; *ry = (dy * P.ca - dx * P.sa) * P.sc; }
static inline void persp(float rx, float z, int *sx, int *sy) { float k = D0 / z; *sx = P.v->carx + rx * k; *sy = P.hy + (P.v->cary - P.hy) * k; }
static void seg(float ax, float ay, float bx, float by, float wpx, int wmin, int add, int c) {
    int x0, y0, x1, y1; float w = wpx;
    if (P.v->tilt) {
        float za = D0 - ay, zb = D0 - by;
        if ((za < ZN && zb < ZN) || (za > ZF && zb > ZF)) return;
        if (za < ZN) { float t = (ZN - za) / (zb - za); ax += (bx - ax) * t; za = ZN; } else if (zb < ZN) { float t = (ZN - zb) / (za - zb); bx += (ax - bx) * t; zb = ZN; }
        persp(ax, za, &x0, &y0); persp(bx, zb, &x1, &y1); w *= D0 * 2 / (za + zb);
        if (w < .45f && add == 0 && wmin < 1) return;            // trop loin : on allege
    } else { x0 = P.v->carx + ax; y0 = P.v->cary + ay; x1 = P.v->carx + bx; y1 = P.v->cary + by; }
    int iw = w + .5f; if (iw < wmin) iw = wmin; if (iw < 1) iw = 1; if (iw > 13) iw = 13;
    if (add > 0) { if (iw < 3) return; iw += 2; } else if (add < 0) { if (iw < 7) return; iw = 1; }
    line(x0, y0, x1, y1, iw, c);
}
void map_line(const View *v, int x0, int y0, int x1, int y1, float wm, int wmin, int c) {
    float ax, ay, bx, by; setup(v); rot(x0 - v->cx, y0 - v->cy, &ax, &ay); rot(x1 - v->cx, y1 - v->cy, &bx, &by); seg(ax, ay, bx, by, wm / v->mpp, wmin, 0, c);
}
int map_point(const View *v, int x, int y, int *sx, int *sy) {
    float rx, ry; setup(v); rot(x - v->cx, y - v->cy, &rx, &ry);
    if (v->tilt) { float z = D0 - ry; if (z < ZN || z > ZF) return 0; persp(rx, z, sx, sy); }
    else { *sx = v->carx + rx; *sy = v->cary + ry; }
    return *sx >= v->x0 && *sx < v->x1 && *sy >= v->y0 && *sy < v->y1;
}

static void fill(const short *p, int n, float tx, float ty, float k, int c, int dx) {      // dx : decalage en pixels (ombre, en 2D)
    static float q[1100]; static short o[2300]; int m = 0;
    if (n > 500) n = 500;
    for (int i = 0; i < n; i++) rot(p[i * 2] * k + tx, p[i * 2 + 1] * k + ty, &q[i * 2], &q[i * 2 + 1]);
    if (!P.v->tilt) { for (int i = 0; i < n; i++) { float a = P.v->carx + q[i * 2] + dx, b = P.v->cary + q[i * 2 + 1] + dx; o[i * 2] = a < -9999 ? -9999 : a > 9999 ? 9999 : a; o[i * 2 + 1] = b < -9999 ? -9999 : b > 9999 ? 9999 : b; } m = n; }
    else for (int i = 0, j = n - 1; i < n; j = i++) {            // decoupe au plan proche
        float za = D0 - q[j * 2 + 1], zb = D0 - q[i * 2 + 1], xa = q[j * 2], xb = q[i * 2]; int x, y;
        if ((za < ZN) != (zb < ZN)) { float t = (ZN - za) / (zb - za); persp(xa + (xb - xa) * t, ZN, &x, &y); o[m * 2] = x; o[m++ * 2 + 1] = y; }
        if (zb >= ZN) { persp(xb, zb, &x, &y); o[m * 2] = x < -9999 ? -9999 : x > 9999 ? 9999 : x; o[m++ * 2 + 1] = y; }
    }
    if (m > 2) poly(o, m, c);
}

static void inv(float rx, float ry, float *wx, float *wy) { *wx = (rx * P.ca - ry * P.sa) / P.sc; *wy = (rx * P.sa + ry * P.ca) / P.sc; }

// damier ancre au monde, calcule ligne par ligne comme le Mode 7 de la SNES
static void ground(int ox, int oy, const View *v) {
    float cell = 44 * v->mpp / mpu_f(v->cy); int s = 4; while ((1 << (s + 1)) < cell) s++;
    for (int y = oy; y < v->y1; y++) {
        float z = D0, k = 1, ry = y - v->cary;
        if (v->tilt) { k = (y + .5f - P.hy) / (v->cary - P.hy); z = D0 / k; ry = D0 - z; }
        unsigned char *d = fb + y * STRIDE; if (z > 230) { memset(d + ox, M_LAND, v->x1 - ox); continue; }
        float wx, wy, ex, ey; inv((ox - v->carx) / k, ry, &wx, &wy); inv((ox + 1 - v->carx) / k, ry, &ex, &ey);
        int x0 = wx * 16 + (v->cx & ((2 << s) - 1)) * 16, y0 = wy * 16 + (v->cy & ((2 << s) - 1)) * 16, dx = (ex - wx) * 16, dy = (ey - wy) * 16, q = s + 4;
        for (int x = ox; x < v->x1; x++, x0 += dx, y0 += dy) d[x] = ((x0 >> q) ^ (y0 >> q)) & 1 ? M_FOAM : M_LAND;
    }
}

// vue satellite : photos IGN posees au sol ligne par ligne, comme le damier ; un point de photo par pixel, a chaque distance
static const unsigned char *photo(int lv, int x, int y, int pr, int *sh, int *ou, int *ov) {
    const unsigned char *t = sat_tuile(lv, x, y); int s, a, L, q; *sh = *ou = *ov = 0;
    if (t) return t;
    for (s = 1; s <= 7 && lv - s >= sat_zmin && !(t = sat_tuile(lv - s, x >> s, y >> s)); s++) {}
    if (t) { *sh = s; *ou = (x & ((1 << s) - 1)) << 8; *ov = (y & ((1 << s) - 1)) << 8; }
    for (L = lv; L >= sat_zmin && !sat_existe(L, x >> (lv - L), y >> (lv - L)); L--) {}   // la photo la plus fine qui existe ici
    a = t ? lv - s : -1;
    if (L > a && L >= sat_zmin) {                                // rien d'assez fin : d'abord trois niveaux au-dessus (une image floue vite), puis la bonne
        q = a < L - 3 && L - 3 >= sat_zmin && sat_existe(L - 3, x >> (lv - L + 3), y >> (lv - L + 3)) ? L - 3 : L;
        sat_veut(q, x >> (lv - q), y >> (lv - q), pr);
    }
    return t;
}
static void sat_sol(int ox, int oy, const View *v) {
    float lm = log2f(v->mpp / mpu_f(v->cy));                     // unites monde par pixel pres de la voiture (log 2)
    sat_debut();
    for (int y = oy; y < v->y1; y++) {
        float z = D0, k = 1, ry = y - v->cary;
        if (v->tilt) { k = (y + .5f - P.hy) / (v->cary - P.hy); z = D0 / k; ry = D0 - z; if (z > ZF) continue; }
        int lv = (int)(20.5f - lm - (v->tilt ? log2f(z / D0) : 0)); if (lv > sat_zmax) lv = sat_zmax; if (lv < sat_zmin) continue;
        int s = 20 - lv, pr = abs(y - v->cary), t0x = (v->cx >> (s + 8)) - 32, t0y = (v->cy >> (s + 8)) - 32, ctu = -1, ctv = -1, sh = 0, ou = 0, ov = 0;
        float wx, wy, ex, ey, f = 4096.0f / (1 << s); inv((ox - v->carx) / k, ry, &wx, &wy); inv((ox + 1 - v->carx) / k, ry, &ex, &ey);
        int u = (v->cx - (t0x << (s + 8)) + wx) * f, w = (v->cy - (t0y << (s + 8)) + wy) * f, du = (ex - wx) * f, dw = (ey - wy) * f;   // 1/4096 de point de photo
        unsigned char *d = fb + y * STRIDE; const unsigned char *t = 0;
        for (int x = ox; x < v->x1; x++, u += du, w += dw) {
            if ((u | w) < 0 || (u | w) >= 64 << 20) continue;
            if (u >> 20 != ctu || w >> 20 != ctv) { ctu = u >> 20; ctv = w >> 20; t = photo(lv, t0x + ctu, t0y + ctv, pr, &sh, &ou, &ov); }
            if (t) d[x] = t[(((w >> 12 & 255) + ov) >> sh) << 8 | ((u >> 12 & 255) + ou) >> sh];
        }
    }
    sat_fin();
}

static void bati(const View *v, float lx, float ly, float hx, float hy) {   // batiments : grille du niveau 15 (835 m), cles a part, seulement de pres
    if (!(map_feat & MF_BATI) || v->mpp > (v->tilt ? 1.6f : 2.6f)) return;
    if (v->tilt) {                                               // en Mode 7, pas plus loin que 300 pixels de profondeur : au-dela ils sont minuscules
        float zf = 300, hw = (v->x1 - v->x0) / 2 + 4, cr[4][2] = {{-hw * ZN / D0, D0 - ZN}, {hw * ZN / D0, D0 - ZN}, {-hw * zf / D0, D0 - zf}, {hw * zf / D0, D0 - zf}};
        lx = ly = 1e12f; hx = hy = -1e12f;
        for (int i = 0; i < 4; i++) { float x, y; inv(cr[i][0], cr[i][1], &x, &y); if (x < lx) lx = x; if (x > hx) hx = x; if (y < ly) ly = y; if (y > hy) hy = y; }
    }
    int ax = (v->cx + (int)lx) >> 13, bx = (v->cx + (int)hx) >> 13, ay = (v->cy + (int)ly) >> 13, by = (v->cy + (int)hy) >> 13, loads = 1;
    if (ax < 0 || ay < 0 || (bx - ax + 1) * (by - ay + 1) > 12) return;
    for (int ty = ay; ty <= by; ty++) for (int tx = ax; tx <= bx; tx++) {
        unsigned char *d = tile_k(0xC0000000u | (unsigned)tx << 15 | ty, &loads); if (!d) continue;
        float wx = (tx << 13) - v->cx, wy = (ty << 13) - v->cy, x0 = (lx - wx) * 2, y0 = (ly - wy) * 2, x1 = (hx - wx) * 2, y1 = (hy - wy) * 2;   // vue, en unites du morceau
        const unsigned int *off = (unsigned int *)(d + 4); const unsigned char *p = d + off[W_BATI], *e = d + off[W_BATI + 1];
        while (p < e) {
            const Way *w = (Way *)p; const short *q = (short *)(p + sizeof(Way)); p += sizeof(Way) + w->n * 4;
            if (w->n < 3 || w->x1 < x0 || w->x0 > x1 || w->y1 < y0 || w->y0 > y1) continue;
            if (!v->tilt) fill(q, w->n, wx, wy, .5f, M_BATI2, 1);     // ombre d'un pixel : un peu de relief
            fill(q, w->n, wx, wy, .5f, M_BATI, 0);
        }
    }
}

void map_draw(const View *v, int t) {
    static const unsigned char col[12] = {M_WOOD, M_PARK, M_WATER, M_LAND, M_WATER, M_RAIL, M_MINOR, M_TERT, M_SEC, M_PRIM, M_TRUNK, M_MOTOR};
    static const unsigned char wm[12] = {0, 0, 0, 0, 9, 3, 6, 8, 9, 11, 13, 17};
    static const signed char wmin[12] = {0, 0, 0, 0, 1, 0, 0, 1, 1, 2, 2, 2};
    int ox = v->x0, oy = v->y0; tickn++; setup(v);
    clip_set(v->x0, v->y0, v->x1, v->y1);
    if (v->tilt) {
        int hz = P.hy + (v->cary - P.hy) * D0 / ZF;
        for (int y = oy; y < hz; y++) hline(ox, v->x1 - 1, y, SKY(8 + (y - oy) * 6 / (hz - oy + 1)));
        for (int i = 0; i < v->x1 - ox; i++) { int hh = 2 + ((i + (int)v->hdg * 3) * 7919 >> 4 & 3); for (int k = 0; k < hh; k++) px(ox + i, hz - 1 - k, W(1)); }
        oy = hz;
    }
    ground(ox, oy, v);
    if (!map_ok) { clip_reset(); return; }
    int sat = cfg.sat && sat_ok; if (sat) sat_sol(ox, oy, v);       // photos : les routes restent, en traits fins
    // zone visible en coordonnees monde
    float lx = 1e12f, ly = 1e12f, hx = -1e12f, hy = -1e12f; float cr[4][2];
    if (v->tilt) { float zn = ZN, zf = ZF, hw = (v->x1 - v->x0) / 2 + 4; cr[0][0] = -hw * zn / D0; cr[0][1] = D0 - zn; cr[1][0] = -cr[0][0]; cr[1][1] = D0 - zn; cr[2][0] = -hw * zf / D0; cr[2][1] = D0 - zf; cr[3][0] = -cr[2][0]; cr[3][1] = D0 - zf; }
    else for (int i = 0; i < 4; i++) { cr[i][0] = (i & 1 ? v->x1 : v->x0) - v->carx; cr[i][1] = (i & 2 ? v->y1 : v->y0) - v->cary; }
    for (int i = 0; i < 4; i++) { float x, y; inv(cr[i][0], cr[i][1], &x, &y); if (x < lx) lx = x; if (x > hx) hx = x; if (y < ly) ly = y; if (y > hy) hy = y; }
    int lod = v->mpp < (v->tilt ? 4.5f : 9) ? 0 : v->mpp < 60 ? 1 : 2, sh = 28 - lz[lod]; float k = 1 << (sh - 14);
    int ax = (v->cx + (int)lx) >> sh, bx = (v->cx + (int)hx) >> sh, ay = (v->cy + (int)ly) >> sh, by = (v->cy + (int)hy) >> sh, loads = 2;
    static struct { unsigned char *d; float tx, ty, x0, y0, x1, y1; } T_[40]; int nt = 0, mx = v->cx >> sh, my = v->cy >> sh;
    for (int r = 0; r < 8 && nt < 40; r++) for (int y = my - r; y <= my + r; y++) for (int x = mx - r; x <= mx + r; x++) {   // du centre vers l'exterieur
        if ((abs(x - mx) != r && abs(y - my) != r) || x < ax || x > bx || y < ay || y > by || nt >= 40 || x < 0 || y < 0) continue;
        float wx = (x << sh) - v->cx, wy = (y << sh) - v->cy;
        if (v->tilt) {                                           // hors du cone de vision ?
            float rx, ry, half = (1 << sh) * .5f, rad = half * 1.42f * P.sc; rot(wx + half, wy + half, &rx, &ry); float z = D0 - ry;
            if (z + rad < ZN || z - rad > ZF || fabsf(rx) - rad * 2 > (z > 0 ? z : 0) * 124 / D0) continue;
        }
        unsigned char *d = tile(lod, x, y, &loads); if (!d) continue;
        T_[nt].d = d; T_[nt].tx = wx; T_[nt].ty = wy; T_[nt].x0 = (lx - wx) / k; T_[nt].y0 = (ly - wy) / k; T_[nt].x1 = (hx - wx) / k; T_[nt].y1 = (hy - wy) / k; nt++;
    }
    for (int pass = sat ? 2 : 0; pass < (sat ? 3 : 4); pass++) for (int c = pass ? (pass == 1 ? W_MINOR : pass == 3 ? W_PRIM : sat ? W_MINOR : W_RIVER) : 0; c <= (pass ? W_MOTOR : W_LAND); c++) {
        if (pass == 1 && c == W_MINOR) bati(v, lx, ly, hx, hy);     // sur les surfaces, sous les routes
        if (pass == 1 && v->tilt && c == W_MINOR && v->mpp > 2) continue;
        for (int i = 0; i < nt; i++) {
            const unsigned int *off = (unsigned int *)(T_[i].d + 4); const unsigned char *p = T_[i].d + off[c], *e = T_[i].d + off[c + 1];
            while (p < e) {
                const Way *w = (Way *)p; const short *q = (short *)(p + sizeof(Way)); p += sizeof(Way) + w->n * 4;
                if (w->n < 2 || w->x1 < T_[i].x0 || w->x0 > T_[i].x1 || w->y1 < T_[i].y0 || w->y0 > T_[i].y1) continue;
                if (!pass) { fill(q, w->n, T_[i].tx, T_[i].ty, k, col[c], 0); continue; }
                float px0, py0, px1, py1, wd = wm[c] / v->mpp * (sat ? .4f : 1); rot(q[0] * k + T_[i].tx, q[1] * k + T_[i].ty, &px0, &py0);
                for (int j = 1; j < w->n; j++) { rot(q[j * 2] * k + T_[i].tx, q[j * 2 + 1] * k + T_[i].ty, &px1, &py1);
                    seg(px0, py0, px1, py1, wd, wmin[c], pass == 1 ? 1 : pass == 3 ? -1 : 0, pass == 1 ? M_CASE : pass == 3 ? M_LINE : col[c]); px0 = px1; py0 = py1; }
            }
        }
    }
    // etiquettes : villes, puis les lieux utiles ; de loin, seulement stations-service et aires
    static const unsigned char ordre[] = {1, 2, 3, 8, 11, 9, 12, 13, 10, 14};
    static const Sprite *const ic[] = {&spr_ic_fuel, &spr_ic_park, &spr_ic_tool, &spr_ic_aire, &spr_ic_hosto, &spr_ic_pharma, &spr_ic_wc};
    const unsigned char c1[] = {Y(5), M_WAVE, G(5), G(6), B(5), G(6), N(7)}, c2[] = {N(1), N(1), N(1), N(1), N(7), N(1), N(1)};
    struct { short x0, y0, x1, y1; } used[14]; int nu = 0;
    for (int o = 0; o < (v->mpp < 2.2f ? 10 : 5); o++) for (int i = 0, ty = ordre[o]; i < nt; i++) {
        const unsigned int *off = (unsigned int *)(T_[i].d + 4); const Poi *q = (Poi *)(T_[i].d + off[16]); int n = ((unsigned short *)T_[i].d)[1];
        for (int j = 0; j < n && nu < 14; j++) if ((int)q[j].type == ty) {
            float rx, ry; int sx, sy; rot(q[j].x * k + T_[i].tx, q[j].y * k + T_[i].ty, &rx, &ry);
            if (v->tilt) { float z = D0 - ry; if (z < ZN || z > ZF * .6f) continue; persp(rx, z, &sx, &sy); } else { sx = v->carx + rx; sy = v->cary + ry; }
            if (sx < v->x0 || sx >= v->x1 || sy < oy + 3 || sy >= v->y1) continue;
            const char *s = q[j].name < names_size ? map_names + q[j].name : ""; int w = ty >= 8 ? 11 : w3(s), x = sx - w / 2, y = sy - 3, hit = 0;
            for (int u = 0; u < nu; u++) if (x < used[u].x1 + 3 && x + w + 3 > used[u].x0 && y < used[u].y1 + 3 && y + 9 > used[u].y0) hit = 1;
            if (hit) continue;
            used[nu].x0 = x; used[nu].x1 = x + w; used[nu].y0 = y; used[nu++].y1 = y + (ty >= 8 ? 11 : 6);
            if (ty >= 8) { rect(x - 1, y - 1, 13, 13, K); spr_tint(ic[ty - 8], x, y, c1[ty - 8], c2[ty - 8], 0, 1); }
            else { for (int a = -1; a < 2; a++) for (int b = -1; b < 2; b++) if (a || b) text3(x + a, y + b, s, K); text3(x, y, s, ty == 1 ? Y(6) : M_LABEL); }
        }
    }
    clip_reset();
}

int map_street(int x, int y, char *name, int n, int *limit) {
    name[0] = 0; *limit = 0; int l = 1; if (!map_ok) return 0;
    unsigned char *d = tile(0, x >> 14, y >> 14, &l); if (!d) return 0;
    const unsigned int *off = (unsigned int *)(d + 4); const unsigned char *p = d + off[W_MINOR], *e = d + off[W_POI];
    float mpu = mpu_f(y), best = 28 / mpu, px0 = x & 16383, py0 = y & 16383; best *= best; const Way *bw = 0; int m = 28 / mpu;
    while (p < e) {
        const Way *w = (Way *)p; const short *q = (short *)(p + sizeof(Way)); p += sizeof(Way) + w->n * 4;
        if (w->x1 + m < px0 || w->x0 - m > px0 || w->y1 + m < py0 || w->y0 - m > py0) continue;
        for (int i = 1; i < w->n; i++) {
            float ax = q[i * 2 - 2], ay = q[i * 2 - 1], bx = q[i * 2] - ax, by = q[i * 2 + 1] - ay, t = ((px0 - ax) * bx + (py0 - ay) * by) / (bx * bx + by * by + .001f);
            t = t < 0 ? 0 : t > 1 ? 1 : t; float ex = px0 - ax - bx * t, ey = py0 - ay - by * t, dd = ex * ex + ey * ey; if (dd < best) { best = dd; bw = w; }
        }
    }
    if (!bw) return 0;
    if (bw->name && bw->name < names_size) snprintf(name, n, "%s", map_names + bw->name);
    *limit = bw->max; return 1;
}
