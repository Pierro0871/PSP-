#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <psprtc.h>
#include <psputility.h>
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

// ---------- reglages ----------
// probe.cfg : marque, taille, reglages, somme de controle. L'ancien fichier devient probe.bak a chaque sauvegarde.
Config cfg; char app_dir[256] = "ms0:/PSP/GAME/PROBE";
#define CFG_MAGIC 0x50524231                                     // ancien format, sans somme de controle
#define CFG_MAGIC2 0x50524232
static unsigned int somme(const unsigned char *p, int n) { unsigned int h = 2166136261u; while (n-- > 0) h = (h ^ *p++) * 16777619u; return h; }
static int cfg_read(const char *name) {
    char p[300]; int len, ok = 0, m, sz; snprintf(p, sizeof p, "%s/%s", app_dir, name);
    unsigned char *b = (unsigned char *)slurp(p, &len); if (!b) return 0;
    if (len >= 8) {
        memcpy(&m, b, 4); memcpy(&sz, b + 4, 4); int k = m == CFG_MAGIC2 ? 4 : 0;
        if ((m == CFG_MAGIC || k) && sz >= 900 && sz < 65536 && len >= 8 + sz + k) {
            unsigned int s = 0; if (k) memcpy(&s, b + 8 + sz, 4);
            if (!k || s == somme(b + 8, sz)) { memcpy(&cfg, b + 8, sz < (int)sizeof cfg ? sz : (int)sizeof cfg); ok = 1; }   // un fichier plus ancien est plus court : le reste garde sa valeur par defaut
        }
    }
    free(b); return ok;
}
static void lim(int *v, int a, int b) { if (*v < a) *v = a; if (*v > b) *v = b; }
static void cfg_defaults(void) {
    memset(&cfg, 0, sizeof cfg);
    cfg.night = 2; cfg.repeat = 1; cfg.autoplay = 1; cfg.gps = 1; cfg.mode7 = 1; cfg.alert = 1; cfg.beep = 1; cfg.zoom = 2; cfg.autooff = 1; cfg.conso = 90; cfg.tank = 58; cfg.voix = 1; cfg.fondu = 4; cfg.hsv[0] = 357; cfg.hsv[1] = 84; cfg.hsv[2] = 82; cfg.zones = cfg.pause = cfg.trace = cfg.paroles = 1; cfg.ecran = 2;
    cfg.voixvol = 2; cfg.aide = 1;
}
static void cfg_check(void) {                                   // un reglage hors limites ne doit jamais faire planter
    cfg.last[511] = 0; cfg.map[63] = 0; lim(&cfg.nfav, 0, 8); lim(&cfg.nrec, 0, 6); cfg.dest.name[47] = 0; cfg.prenom[23] = 0; cfg.queue[255] = 0;
    for (int i = 0; i < 8; i++) cfg.fav[i].name[27] = 0;
    for (int i = 0; i < 6; i++) cfg.rec[i].name[47] = 0;
    for (int i = 0; i < 4; i++) cfg.step[i].name[47] = 0;
    lim(&cfg.theme, 0, 3); lim(&cfg.car, 0, 6); lim(&cfg.night, 0, 4); lim(&cfg.eq, 0, 6); lim(&cfg.repeat, 0, 2); lim(&cfg.gps, 0, 2); lim(&cfg.scene, 0, 7); lim(&cfg.zoom, 0, 9);
    lim(&cfg.conso, 40, 200); lim(&cfg.tank, 30, 90); if (cfg.fuelm < 0) cfg.fuelm = 0; if (cfg.lastpos < 0) cfg.lastpos = 0; lim(&cfg.odom, 0, 999);
    lim(&cfg.route, 0, 3); lim(&cfg.hdelta, -2000000000, 2000000000); lim(&cfg.nstep, 0, 4); lim(&cfg.fondu, 0, 6); lim(&cfg.meteo, 0, 4); lim(&cfg.paroles, 0, 2); lim(&cfg.ecran, 0, 3); lim(&cfg.gros, 0, 2); lim(&cfg.facade, 0, 2);
    lim(&cfg.eco, 0, 2); lim(&cfg.depart, 0, 3); lim(&cfg.dernier, 0, 3); lim(&cfg.aide, 0, 2); lim(&cfg.voixvol, 0, 4); if (cfg.jours < 0) cfg.jours = 0;
    lim(&cfg.hsv[0], 0, 359); lim(&cfg.hsv[1], 0, 100); lim(&cfg.hsv[2], 10, 100);
    for (int i = 0; i < 5; i++) lim(&cfg.band[i], -12, 12);
    int *b[] = {&cfg.scan, &cfg.shuffle, &cfg.autoplay, &cfg.mode7, &cfg.alert, &cfg.beep, &cfg.loud, &cfg.autooff, &cfg.voix, &cfg.zones, &cfg.pause, &cfg.trace, &cfg.going, &cfg.sat}; for (int i = 0; i < 14; i++) *b[i] = !!*b[i];
    if (!(cfg.odo >= 0 && cfg.odo < 1e7f)) cfg.odo = 0;
    if (!(cfg.best >= 0 && cfg.best < 100)) cfg.best = 0;
}
static int ecris(const char *p, const void *a, int na, const void *b, int nb, const void *c, int nc);
void cfg_load(void) {
    char p[300], q[300]; snprintf(p, sizeof p, "%s/probe.cfg", app_dir); snprintf(q, sizeof q, "%s/probe.tmp", app_dir);
    cfg_defaults();
    if (cfg_read("probe.cfg")) cfg_check();
    else if (cfg_read("probe.tmp")) { cfg_check(); sceIoRemove(p); sceIoRename(q, p); }        // contact coupe entre les deux renommages : on finit le travail
    else {
        int fd, existe = (fd = sceIoOpen(p, PSP_O_RDONLY, 0777)) >= 0; if (existe) sceIoClose(fd);
        cfg_defaults();
        if (cfg_read("probe.bak")) {                              // la copie de secours remplace tout de suite le fichier abime, et reste la
            cfg_check(); int m = CFG_MAGIC2, sz = sizeof cfg; unsigned int s = somme((const unsigned char *)&cfg, sz); ecris(p, (int[]){m, sz}, 8, &cfg, sz, &s, 4);
            rapport("Reglages %s : repris de la copie de secours", existe ? "abimes" : "absents");
        } else { if (existe) rapport("Reglages illisibles : remis a zero"); cfg_defaults(); cfg_check(); }
    }
}
void cfg_usine(void) {                                          // reglages d'usine : on garde les lieux, les compteurs, la musique et le trajet
    Config k = cfg; cfg_defaults();
    memcpy(cfg.last, k.last, sizeof cfg.last); cfg.lastpos = k.lastpos; memcpy(cfg.map, k.map, sizeof cfg.map); memcpy(cfg.queue, k.queue, sizeof cfg.queue);
    cfg.nfav = k.nfav; memcpy(cfg.fav, k.fav, sizeof cfg.fav); cfg.nrec = k.nrec; memcpy(cfg.rec, k.rec, sizeof cfg.rec);
    cfg.odo = k.odo; cfg.odom = k.odom; cfg.conso = k.conso; cfg.tank = k.tank; cfg.fuelm = k.fuelm; cfg.best = k.best;
    cfg.going = k.going; cfg.dest = k.dest; cfg.nstep = k.nstep; memcpy(cfg.step, k.step, sizeof cfg.step);
    memcpy(cfg.prenom, k.prenom, sizeof cfg.prenom); cfg.jours = k.jours; cfg.jour = k.jour; cfg.dernier = k.dernier;
    cfg_check();
}
static int ecris(const char *p, const void *a, int na, const void *b, int nb, const void *c, int nc) {
    int fd = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777); if (fd < 0) return 0;
    int ok = sceIoWrite(fd, a, na) == na && sceIoWrite(fd, b, nb) == nb && sceIoWrite(fd, c, nc) == nc; sceIoClose(fd); return ok;
}
// ecrit name.tmp, puis name devient name.bak et name.tmp devient name : jamais de fichier a moitie ecrit
static int remplace(const char *dir, const char *name, const void *a, int na, const void *b, int nb, const void *c, int nc) {
    char p[300], q[310], k[310]; snprintf(p, sizeof p, "%s/%s", dir, name); snprintf(q, sizeof q, "%s.tmp", p); snprintf(k, sizeof k, "%s.bak", p);
    if (!strcmp(name, "probe.cfg")) { snprintf(q, sizeof q, "%s/probe.tmp", dir); snprintf(k, sizeof k, "%s/probe.bak", dir); }
    if (!ecris(q, a, na, b, nb, c, nc)) { sceIoRemove(q); return 0; }
    sceIoRemove(k); if (sceIoRename(p, k) < 0) sceIoRemove(p);
    if (sceIoRename(q, p) >= 0) return 1;
    int ok = ecris(p, a, na, b, nb, c, nc); sceIoRemove(q); return ok;   // carte qui refuse le renommage : ecriture directe
}
int file_put(const char *name, const void *b, int n) { return remplace(app_dir, name, b, n, "", 0, "", 0); }
char *file_get(const char *name, int *len) {                    // le fichier, ou sa copie de secours s'il manque
    char p[300]; snprintf(p, sizeof p, "%s/%s", app_dir, name); char *b = slurp(p, len); if (b) return b;
    snprintf(p, sizeof p, "%s/%s.bak", app_dir, name); return slurp(p, len);
}
char *file_get_ok(const char *name, int *len, unsigned int m1, unsigned int m2) {   // idem, mais il doit commencer par la bonne marque
    char p[300]; int abime = 0;
    for (int i = 0; i < 2; i++) {
        snprintf(p, sizeof p, i ? "%s/%s.bak" : "%s/%s", app_dir, name);
        char *b = slurp(p, len); unsigned int m = 0; if (b && *len >= 4) memcpy(&m, b, 4);
        if (b && (m == m1 || m == m2)) { if (abime) rapport("%s abime : repris de la copie de secours", name); return b; }
        if (b) abime = 1; free(b);
    }
    if (abime) rapport("%s illisible : remis a zero", name); return 0;
}
void (*cfg_filtre)(Config *c);                                 // la demo y remet ce qu'elle a change pour un moment
void cfg_save(void) {
    static Config old, c; static int known; c = cfg; if (cfg_filtre) cfg_filtre(&c);
    if (known && !memcmp(&old, &c, sizeof c)) return;          // rien de neuf : on menage la carte memoire
    int m = CFG_MAGIC2, sz = sizeof c; unsigned int s = somme((const unsigned char *)&c, sz);
    if (remplace(app_dir, "probe.cfg", (int[]){m, sz}, 8, &c, sz, &s, 4)) { old = c; known = 1; }
}

// ---------- rapport de problemes : rapport.txt, une ligne datee par souci, sans doublon ----------
#define NRQ 8
static char rq[NRQ][120]; static volatile int rq_w, rq_r; static unsigned int vus[48]; static int nvus; int rapport_n;
void rapport(const char *fmt, ...) {                            // appelable depuis n'importe quel fil : la boucle principale ecrit
    char m[120]; va_list a; va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a);
    unsigned int h = somme((const unsigned char *)m, strlen(m)); int k = nvus; if (k >= 48) return;     // 48 soucis differents par demarrage, pas plus
    for (int i = 0; i < k; i++) if (vus[i] == h) return; vus[k] = h; nvus = k + 1;
    int w = rq_w; if (w - rq_r >= NRQ) return; snprintf(rq[w % NRQ], sizeof rq[0], "%s", m); rq_w = w + 1; rapport_n++;
}
void rapport_ecris(void) {
    if (rq_r == rq_w) return;
    char p[300], q[300], l[160]; snprintf(p, sizeof p, "%s/rapport.txt", app_dir);
    int fd = sceIoOpen(p, PSP_O_RDONLY, 0777), sz = 0; if (fd >= 0) { sz = sceIoLseek32(fd, 0, PSP_SEEK_END); sceIoClose(fd); }
    if (sz > 32000) { snprintf(q, sizeof q, "%s/rapport.old", app_dir); sceIoRemove(q); sceIoRename(p, q); }   // on garde la fin de l'histoire
    fd = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT, 0777); if (fd < 0) { rq_r = rq_w; return; }
    sceIoLseek32(fd, 0, PSP_SEEK_END); ScePspDateTime d; heure(&d);
    while (rq_r != rq_w) { int n = snprintf(l, sizeof l, "%04d-%02d-%02d %02d:%02d  %s\r\n", d.year, d.month, d.day, d.hour, d.minute, rq[rq_r % NRQ]); sceIoWrite(fd, l, n); rq_r++; }
    sceIoClose(fd);
}
int rapport_lis(char l[][100], int max) {                         // les dernieres lignes, la plus recente d'abord
    char p[300]; int len, n = 0; snprintf(p, sizeof p, "%s/rapport.txt", app_dir); char *b = slurp(p, &len); if (!b) return 0;
    for (char *e = b + len; e > b && n < max;) {
        while (e > b && (e[-1] == '\n' || e[-1] == '\r')) *--e = 0;
        char *s = e; while (s > b && s[-1] != '\n') s--;
        if (*s) { snprintf(l[n], 100, "%s", s); n++; } e = s;
    }
    free(b); return n;
}
void rapport_efface(void) { char p[300]; snprintf(p, sizeof p, "%s/rapport.txt", app_dir); sceIoRemove(p); rapport_n = 0; nvus = 0; }

// ---------- heure : celle de la PSP, corrigee par le GPS (cfg.hdelta secondes de plus) ----------
static long jours_de(int y, int m, int d) {                     // jours depuis le 1er janvier 1970
    y -= m <= 2; long era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
static void date_de(long z, int *y, int *m, int *d) {
    z += 719468; long era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153; *d = doy - (153 * mp + 2) / 5 + 1; *m = mp < 10 ? mp + 3 : mp - 9; *y = yoe + era * 400 + (*m <= 2);
}
static long long secondes(const ScePspDateTime *t) { return (long long)jours_de(t->year, t->month, t->day) * 86400 + t->hour * 3600 + t->minute * 60 + t->second; }
void heure(ScePspDateTime *t) {
    sceRtcGetCurrentClockLocalTime(t); if (!cfg.hdelta) return;
    long long s = secondes(t) + cfg.hdelta; long z = (long)(s >= 0 ? s / 86400 : (s - 86399) / 86400); int r = (int)(s - (long long)z * 86400), y, m, d;
    date_de(z, &y, &m, &d); t->year = y; t->month = m; t->day = d; t->hour = r / 3600; t->minute = r / 60 % 60; t->second = r % 60;
}
int heure_gps(int an, int mois, int jour, int h, int mi, int s) {     // heure UTC du GPS ; 1 si l'horloge avait 2 minutes d'ecart ou plus
    if (an < 2024 || an > 2100 || mois < 1 || mois > 12 || jour < 1 || jour > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60) return 0;
    int tz = 60, ete = 0; if (sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_TIMEZONE, &tz) < 0 || tz < -720 || tz > 840) tz = 60;
    if (sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_DAYLIGHTSAVINGS, &ete) < 0) ete = 0;
    long long u = (long long)jours_de(an, mois, jour) * 86400 + h * 3600 + mi * 60 + s;
    if (tz == 0 || tz == 60 || tz == 120) {                       // Europe : heure d'ete du dernier dimanche de mars au dernier dimanche d'octobre, a 1 h UTC
        long a = jours_de(an, 3, 31), b = jours_de(an, 10, 31); a -= (a + 4) % 7; b -= (b + 4) % 7;   // le 1/1/1970 etait un jeudi
        ete = u >= a * 86400LL + 3600 && u < b * 86400LL + 3600;
    }
    ScePspDateTime t; sceRtcGetCurrentClockLocalTime(&t);
    long long d = u + (tz + (ete ? 60 : 0)) * 60LL - secondes(&t); if (d > 2000000000LL || d < -2000000000LL) return 0;
    int n = d > -60 && d < 60 ? 0 : (int)d, avant = cfg.hdelta; cfg.hdelta = n;      // moins d'une minute : la PSP est a l'heure
    return n - avant >= 120 || avant - n >= 120;
}

// ---------- carte memoire ----------
int libre_ko(void) {                                             // place libre, en Ko ; -1 si on ne sait pas
    struct { unsigned int max_clusters, free_clusters, max_sectors, sector_size, sector_count; } c; void *p = &c; char dev[8] = "ms0:";
    if (app_dir[0] && app_dir[3] == ':') snprintf(dev, sizeof dev, "%.4s", app_dir);       // ef0: sur PSP Go
    memset(&c, 0, sizeof c); if (sceIoDevctl(dev, 0x02425818, &p, sizeof p, 0, 0) < 0 || !c.sector_size) return -1;
    long long k = (long long)c.free_clusters * c.sector_count * c.sector_size / 1024; return k > 0x7fffffff ? 0x7fffffff : (int)k;
}

// ---------- demarrage de secours : probe.run compte les lancements qui n'ont pas tenu 30 secondes ----------
static void run_ecris(int n) {
    char p[300], b[8]; snprintf(p, sizeof p, "%s/probe.run", app_dir); int fd = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd >= 0) { int l = snprintf(b, sizeof b, "%d", n); sceIoWrite(fd, b, l); sceIoClose(fd); }
}
int demarrage(void) {                                            // > 0 : le lancement d'avant s'est arrete en route
    char p[300]; int len, n = 0; snprintf(p, sizeof p, "%s/probe.run", app_dir); char *b = slurp(p, &len);
    if (b) { n = atoi(b); free(b); } if (n < 0 || n > 99) n = 0;
    run_ecris(n + 1); return n;
}
void demarrage_ok(void) { run_ecris(0); }
