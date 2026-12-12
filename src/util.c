#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <stdio.h>
#include <stdlib.h>
#include "app.h"

// ---------- fichiers ----------
int mf_open(MFile *f, const char *p) {
    snprintf(f->path, sizeof f->path, "%s", p);
    f->fd = sceIoOpen(p, PSP_O_RDONLY, 0777); f->pos = 0;
    if (f->fd < 0) return -1;
    f->size = sceIoLseek32(f->fd, 0, PSP_SEEK_END); sceIoLseek32(f->fd, 0, PSP_SEEK_SET);
    return 0;
}
int mf_read(MFile *f, void *b, int n) {
    for (int i = 0; i < 25; i++) {
        int r = f->fd >= 0 ? sceIoRead(f->fd, b, n) : -1;
        if (r >= 0) { f->pos += r; return r; }
        // apres une veille le descripteur est mort : on rouvre au meme endroit
        if (f->fd >= 0) sceIoClose(f->fd);
        sceKernelDelayThread(150000);
        f->fd = sceIoOpen(f->path, PSP_O_RDONLY, 0777);
        if (f->fd >= 0) sceIoLseek32(f->fd, f->pos, PSP_SEEK_SET);
    }
    return -1;
}
int mf_seek(MFile *f, int p) { if (p < 0 || p > f->size) return -1; f->pos = p; if (f->fd >= 0) sceIoLseek32(f->fd, p, PSP_SEEK_SET); return p; }
void mf_close(MFile *f) { if (f->fd >= 0) sceIoClose(f->fd); f->fd = -1; }

// ---------- texte ----------
void to_latin1(const char *in, char *out, int n) {
    const unsigned char *s = (const unsigned char *)in; int k = 0, ok = 1;
    for (const unsigned char *p = s; *p && ok;) {               // UTF-8 valide ?
        int c = *p++, m = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
        if (m < 0) ok = 0;
        while (m-- > 0) if ((*p++ & 0xc0) != 0x80) { ok = 0; break; }
    }
    while (*s && k < n - 1) {
        int c = *s++;
        if (ok && c >= 0x80) {
            int m = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1; c &= 0x3f >> m;
            while (m--) c = c << 6 | (*s++ & 0x3f);
            if (c >= 0x300 && c < 0x370) {                        // accents decomposes (noms venant d'un Mac)
                static const char base[] = "aeiouAEIOUcCn";
                static const unsigned char acc[5][14] = {"\xe0\xe8\xec\xf2\xf9\xc0\xc8\xcc\xd2\xd9", "\xe1\xe9\xed\xf3\xfa\xc1\xc9\xcd\xd3\xda",
                    "\xe2\xea\xee\xf4\xfb\xc2\xca\xce\xd4\xdb", "\xe4\xeb\xef\xf6\xfc\xc4\xcb\xcf\xd6\xdc", "aeiouAEIOU\xe7\xc7n"};
                int r = c == 0x300 ? 0 : c == 0x301 ? 1 : c == 0x302 ? 2 : c == 0x308 ? 3 : c == 0x327 ? 4 : -1;
                const char *q = k ? strchr(base, out[k - 1]) : 0;
                if (r >= 0 && q && *q && (r == 4 || q - base < 10)) out[k - 1] = acc[r][q - base];
                continue;
            }
            if (c == 0x2019 || c == 0x2018) c = '\''; else if (c == 0x201c || c == 0x201d) c = '"';
            else if (c == 0x2013 || c == 0x2014) c = '-'; else if (c == 0x2026) c = '.';
            else if (c == 0x152 || c == 0x153) { out[k++] = c == 0x152 ? 'O' : 'o'; if (k >= n - 1) break; c = c == 0x152 ? 'E' : 'e'; }
            else if (c > 255) c = '?';
        }
        if (c >= 32) out[k++] = c;
    }
    out[k] = 0;
}

// ---------- bibliotheque ----------
Track *tracks; int ntracks; Dir *dirs; int ndirs;
#define MAXT 5000
#define MAXD 500
static int is_music(const char *n) {
    const char *e = strrchr(n, '.');
    return n[0] != '.' && e && (!strcasecmp(e, ".mp3") || !strcasecmp(e, ".flac") || !strcasecmp(e, ".wav"));
}
static int cmpt(const void *a, const void *b) { return strcasecmp(((Track *)a)->path, ((Track *)b)->path); }
static void scan(const char *path, int depth) {
    SceUID d = sceIoDopen(path); if (d < 0) return;
    static char buf[512]; char **sub = 0; int nsub = 0, first = ntracks;
    SceIoDirent e; memset(&e, 0, sizeof e);
    while (sceIoDread(d, &e) > 0) {
        if (e.d_name[0] == '.') { memset(&e, 0, sizeof e); continue; }
        snprintf(buf, sizeof buf, "%s/%s", path, e.d_name);
        if (FIO_S_ISDIR(e.d_stat.st_mode)) { if (depth < 5) { sub = realloc(sub, (nsub + 1) * sizeof *sub); sub[nsub++] = strdup(buf); } }
        else if (is_music(e.d_name) && ntracks < MAXT && ndirs < MAXD) { tracks[ntracks].path = strdup(buf); tracks[ntracks++].dir = ndirs; }
        memset(&e, 0, sizeof e);
    }
    sceIoDclose(d);
    if (ntracks > first) {
        qsort(tracks + first, ntracks - first, sizeof *tracks, cmpt);
        dirs[ndirs].path = strdup(path); dirs[ndirs].first = first; dirs[ndirs++].count = ntracks - first;
    }
    for (int i = 0; i < nsub; i++) {                            // sous-dossiers par ordre alphabetique
        int m = i; for (int j = i + 1; j < nsub; j++) if (strcasecmp(sub[j], sub[m]) < 0) m = j;
        char *t = sub[i]; sub[i] = sub[m]; sub[m] = t;
        scan(sub[i], depth + 1); free(sub[i]);
    }
    free(sub);
}
void lib_scan(void) {
    tracks = malloc(MAXT * sizeof *tracks); dirs = malloc(MAXD * sizeof *dirs);
    scan("ms0:/MUSIC", 0); scan("ms0:/PSP/MUSIC", 0);
}
const char *lib_name(const char *path, char *out, int n) {
    char t[300]; const char *b = strrchr(path, '/'); snprintf(t, sizeof t, "%s", b ? b + 1 : path);
    char *e = strrchr(t, '.'); if (e && is_music(t)) *e = 0;
    to_latin1(t, out, n); return out;
}

// ---------- reglages ----------
Config cfg; char app_dir[256] = "ms0:/PSP/GAME/PROBE";
#define CFG_MAGIC 0x50524231
static int cfg_read(const char *name) {
    char p[300]; snprintf(p, sizeof p, "%s/%s", app_dir, name);
    int fd = sceIoOpen(p, PSP_O_RDONLY, 0777), m = 0, sz = 0, ok = 0; static Config c;
    if (fd < 0) return 0;
    c = cfg;                                                     // un fichier plus ancien est plus court : le reste garde sa valeur par defaut
    if (sceIoRead(fd, &m, 4) == 4 && m == CFG_MAGIC && sceIoRead(fd, &sz, 4) == 4 && sz >= 900 && sz < 65536) { int n = sz < (int)sizeof c ? sz : (int)sizeof c; ok = sceIoRead(fd, &c, n) == n; }
    sceIoClose(fd); if (ok) cfg = c;
    return ok;
}
static void lim(int *v, int a, int b) { if (*v < a) *v = a; if (*v > b) *v = b; }
void cfg_load(void) {
    memset(&cfg, 0, sizeof cfg);
    cfg.night = 2; cfg.repeat = 1; cfg.autoplay = 1; cfg.gps = 1; cfg.mode7 = 1; cfg.alert = 1; cfg.beep = 1; cfg.zoom = 2; cfg.autooff = 1; cfg.conso = 90; cfg.tank = 58;
    if (!cfg_read("probe.cfg")) cfg_read("probe.tmp");           // contact coupe juste avant le renommage
    cfg.last[511] = 0; cfg.map[63] = 0; lim(&cfg.nfav, 0, 8); lim(&cfg.nrec, 0, 6); cfg.dest.name[47] = 0;
    for (int i = 0; i < 8; i++) cfg.fav[i].name[27] = 0;
    for (int i = 0; i < 6; i++) cfg.rec[i].name[47] = 0;
    lim(&cfg.theme, 0, 3); lim(&cfg.car, 0, 5); lim(&cfg.night, 0, 2); lim(&cfg.eq, 0, 5); lim(&cfg.repeat, 0, 2); lim(&cfg.gps, 0, 2); lim(&cfg.scene, 0, 2); lim(&cfg.zoom, 0, 9);
    lim(&cfg.conso, 40, 200); lim(&cfg.tank, 30, 90); if (cfg.fuelm < 0) cfg.fuelm = 0;
    int *b[] = {&cfg.scan, &cfg.shuffle, &cfg.autoplay, &cfg.mode7, &cfg.alert, &cfg.beep, &cfg.loud, &cfg.autooff}; for (int i = 0; i < 8; i++) *b[i] = !!*b[i];
    if (!(cfg.odo >= 0 && cfg.odo < 1e7f)) cfg.odo = 0;
    if (!(cfg.best >= 0 && cfg.best < 100)) cfg.best = 0;
}
void cfg_save(void) {
    static Config old; static int known; if (known && !memcmp(&old, &cfg, sizeof cfg)) return;   // rien de neuf : on menage la carte memoire
    char p[300], q[300]; snprintf(p, sizeof p, "%s/probe.cfg", app_dir); snprintf(q, sizeof q, "%s/probe.tmp", app_dir);
    int fd = sceIoOpen(q, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777), m = CFG_MAGIC, sz = sizeof cfg;
    if (fd < 0) return;
    int ok = sceIoWrite(fd, &m, 4) == 4 && sceIoWrite(fd, &sz, 4) == 4 && sceIoWrite(fd, &cfg, sz) == sz;
    sceIoClose(fd);
    if (!ok) return;
    old = cfg; known = 1;
    sceIoRemove(p);                                              // pas de fichier tronque si le contact est coupe
    if (sceIoRename(q, p) < 0 && (fd = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777)) >= 0) {
        sceIoWrite(fd, &m, 4); sceIoWrite(fd, &sz, 4); sceIoWrite(fd, &cfg, sz); sceIoClose(fd);
    }
}
