// Vue satellite : photos aeriennes de l'IGN, dans un fichier .sat a cote de la carte (tools/make_map.py --satellite).
// Les photos restent en JPEG sur la carte memoire ; une tache a part les lit et les decode, une a la fois.
// L'image n'attend jamais : faute de la bonne photo, la carte montre celle du niveau au-dessus, plus floue.
#include <pspkernel.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "gfx.h"
#include "app.h"

unsigned char *stbi_load_from_memory(const unsigned char *b, int len, int *x, int *y, int *comp, int req);   // cover.c
void stbi_image_free(void *p);

typedef struct { unsigned int zx, y, off, size; } SIdx;          // zx : niveau << 24 | colonne
int sat_ok, sat_zmin, sat_zmax;
static SIdx *ix; static int nix, gen; static char chemin[300];
static unsigned char lut[32768];                                 // couleur sur 15 bits -> case de la palette (130-159, 224-255)
#define NSAT 36
static struct { unsigned int zx, y, age; unsigned char *d; } sc[NSAT];
static int nmax = 14; static unsigned int tick;
static unsigned int bad[16][2]; static int nbad;                 // photos illisibles : on ne les redemande pas
static struct { unsigned int zx, y; int prio; } want;
// la tache : 0 libre, 1 au travail, 2 photo prete, 3 echec ; rq n'est ecrit que quand elle est libre
static volatile int st; static unsigned char *volatile res; static SceUID sema = -1;
static struct { char path[300]; unsigned int zx, y, off, size; int gen; } rq;

static int worker(SceSize a, void *arg) {
    MFile f; int fgen = -1; f.fd = -1;
    for (;;) {
        sceKernelWaitSema(sema, 1, 0);
        unsigned char *t = 0, *b = 0;
        if (fgen != rq.gen) { mf_close(&f); fgen = mf_open(&f, rq.path) < 0 ? -1 : rq.gen; }
        if (fgen == rq.gen && (b = malloc(rq.size)) && mf_seek(&f, rq.off) >= 0 && mf_read(&f, b, rq.size) == (int)rq.size) {
            int w, h, c; unsigned char *p = stbi_load_from_memory(b, rq.size, &w, &h, &c, 3);
            if (p && w == 256 && h == 256 && (t = malloc(65536)))
                for (int i = 0; i < 65536; i++) { const unsigned char *q = p + i * 3; t[i] = lut[(q[0] >> 3) << 10 | (q[1] >> 3) << 5 | q[2] >> 3]; }
            if (p) stbi_image_free(p);
        }
        free(b); res = t; st = t ? 2 : 3;
    }
    return 0;
}

static int trouve(unsigned int zx, unsigned int y) {
    int a = 0, b = nix - 1;
    while (a <= b) { int m = (a + b) / 2; if (ix[m].zx == zx && ix[m].y == y) return m; if (ix[m].zx < zx || (ix[m].zx == zx && ix[m].y < y)) a = m + 1; else b = m - 1; }
    return -1;
}
static void vide(void) { for (int i = 0; i < NSAT; i++) { free(sc[i].d); sc[i].d = 0; } nbad = 0; }
void sat_vide(void) { vide(); }                                 // vue coupee : la memoire revient au reste

void sat_open(const char *carte) {                               // le .sat de la carte, s'il existe ; 0 : plus de photos
    unsigned int hw[64]; unsigned char *h = (unsigned char *)hw; MFile f; char *e; const char *nom;   // aligne : la PSP ne lit pas un mot de travers
    sat_ok = 0; free(ix); ix = 0; nix = 0; vide(); gen++;
    if (st >= 2) { free(res); res = 0; st = 0; }                 // photo finie de l'ancienne carte (la tache attend deja)
    if (!carte) return;
    snprintf(chemin, sizeof chemin - 4, "%s", carte); if (!(e = strrchr(chemin, '.'))) return; strcpy(e, ".sat");
    nom = strrchr(chemin, '/') ? strrchr(chemin, '/') + 1 : chemin;
    if (mf_open(&f, chemin) < 0) return;
    unsigned int *u = hw + 1; int ok = mf_read(&f, h, 256) == 256 && !memcmp(h, "PSAT", 4) && u[0] == 1;
    unsigned int n = u[1], o_idx = u[2], ncol = u[3], o_lut = u[4], z0 = u[5], z1 = u[6];
    ok = ok && n && n < 4000000 && ncol && ncol <= 62 && z0 >= 6 && z0 <= z1 && z1 <= 18 && o_lut <= (unsigned)f.size && (unsigned)f.size - o_lut >= 32768
            && o_idx <= (unsigned)f.size && ((unsigned)f.size - o_idx) / 16 >= n;
    ok = ok && mf_seek(&f, o_lut) >= 0 && mf_read(&f, lut, 32768) == 32768 && (ix = malloc(n * sizeof *ix)) && mf_seek(&f, o_idx) >= 0 && mf_read(&f, ix, n * sizeof *ix) == (int)(n * sizeof *ix);
    for (int i = 0; ok && i < 32768; i++) if (lut[i] < 130 || (lut[i] > 159 && lut[i] < 224)) ok = 0;   // rien d'autre que les cases des photos
    for (unsigned int i = 0; ok && i < n; i++) {                 // index trie, chaque photo dans le fichier
        unsigned int z = ix[i].zx >> 24;
        if (z < z0 || z > z1 || !ix[i].size || ix[i].size > 600000 || ix[i].off > (unsigned)f.size || ix[i].size > (unsigned)f.size - ix[i].off) ok = 0;
        if (i && (ix[i].zx < ix[i - 1].zx || (ix[i].zx == ix[i - 1].zx && ix[i].y <= ix[i - 1].y))) ok = 0;
    }
    mf_close(&f);
    if (!ok) { free(ix); ix = 0; rapport("Photos %s abimees : vue satellite coupee", nom); return; }
    gfx_set_sat((const unsigned char (*)[3])(h + 32), ncol);
    nix = n; sat_zmin = z0; sat_zmax = z1; sat_ok = 1;
    void *probe = malloc(14000000); nmax = probe ? NSAT : 14; free(probe);
    if (sema < 0) {
        sema = sceKernelCreateSema("satellite", 0, 0, 1, 0);
        SceUID t = sceKernelCreateThread("satellite", worker, 0x42, 0x10000, PSP_THREAD_ATTR_USER, 0); if (t >= 0) sceKernelStartThread(t, 0, 0);
    }
}

int sat_teinte(int r, int g, int b) { return lut[(r >> 3) << 10 | (g >> 3) << 5 | b >> 3]; }

void sat_debut(void) {                                           // debut d'image : la photo decodee entre en memoire
    tick++; want.prio = 1 << 30;
    if (st < 2) return;
    unsigned char *t = res; res = 0;
    if (rq.gen != gen) free(t);
    else if (st == 3) { bad[nbad & 15][0] = rq.zx; bad[nbad & 15][1] = rq.y; nbad++; }
    else {
        int s = 0; for (int i = 0; i < nmax; i++) { if (!sc[i].d) { s = i; break; } if (sc[i].age < sc[s].age) s = i; }
        free(sc[s].d); sc[s].d = t; sc[s].zx = rq.zx; sc[s].y = rq.y; sc[s].age = tick;
    }
    st = 0;
}
const unsigned char *sat_tuile(int z, int x, int y) {           // photo deja decodee, sinon 0
    unsigned int zx = (unsigned)z << 24 | x;
    for (int i = 0; i < nmax; i++) if (sc[i].d && sc[i].zx == zx && sc[i].y == (unsigned)y) { sc[i].age = tick; return sc[i].d; }
    return 0;
}
int sat_existe(int z, int x, int y) {
    if (x < 0 || y < 0 || x >= 1 << z || y >= 1 << z) return 0;
    unsigned int zx = (unsigned)z << 24 | x;
    for (int i = 0; i < 16 && i < nbad; i++) if (bad[i][0] == zx && bad[i][1] == (unsigned)y) return 0;
    return trouve(zx, y) >= 0;
}
void sat_veut(int z, int x, int y, int prio) { if (prio < want.prio) { want.zx = (unsigned)z << 24 | x; want.y = y; want.prio = prio; } }
void sat_fin(void) {                                             // fin d'image : la photo la plus utile est demandee
    if (st || want.prio == 1 << 30 || sema < 0) return;
    int i = trouve(want.zx, want.y); if (i < 0) return;
    snprintf(rq.path, sizeof rq.path, "%s", chemin); rq.zx = want.zx; rq.y = want.y; rq.off = ix[i].off; rq.size = ix[i].size; rq.gen = gen;
    st = 1; sceKernelSignalSema(sema, 1);
}
