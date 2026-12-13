// Bibliotheque : toute la carte memoire, favoris, listes M3U, index des titres et recherche.
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <stdio.h>
#include <stdlib.h>
#include "app.h"

Track *tracks; int ntracks; Dir *dirs; int ndirs; char *lists[MAXL]; int nlists; volatile int lib_done;
static short slot[16384];                                        // table de hachage : chemin -> piste + 1

static int ext_is(const char *n, const char *e) { const char *x = strrchr(n, '.'); return x && !strcasecmp(x + 1, e); }
static int is_music(const char *n) { return n[0] != '.' && (ext_is(n, "mp3") || ext_is(n, "flac") || ext_is(n, "wav")); }
static int is_list(const char *n) { return n[0] != '.' && (ext_is(n, "m3u") || ext_is(n, "m3u8")); }

// sans accent, en capitales : pour chercher et pour comparer les noms ecrits par un PC
void fold(const char *in, char *out, int n) {
    static const char t[] = "AAAAAAACEEEEIIIIDNOOOOOXOUUUUYTSAAAAAAACEEEEIIIIDNOOOOOXOUUUUYTY"; int k = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && k < n - 1; p++) out[k++] = *p >= 0xc0 ? t[*p - 0xc0] : *p >= 'a' && *p <= 'z' ? *p - 32 : *p;
    out[k] = 0;
}
static unsigned int hraw(const char *s) { unsigned int h = 2166136261u; for (; *s; s++) { int c = (unsigned char)*s; if (c >= 'a' && c <= 'z') c -= 32; h = (h ^ c) * 16777619u; } return h; }
static unsigned int htail(const char *path, int parts) {         // les 1 ou 2 derniers morceaux du chemin
    char a[400], b[400]; const char *p = path + strlen(path); while (p > path && (p[-1] != '/' || --parts > 0)) p--;
    to_latin1(p, a, sizeof a); fold(a, b, sizeof b); return hraw(b);
}

static int cmpt(const void *a, const void *b) { return strcasecmp(((Track *)a)->path, ((Track *)b)->path); }
static int skip(const char *p) {                                 // MUSIC est deja lu ; les bruitages des jeux ne sont pas de la musique
    static const char *no[] = {"ms0:/MUSIC", "ms0:/PSP/MUSIC", "ms0:/PSP/GAME", "ms0:/PSP/SAVEDATA", "ms0:/PSP/SYSTEM", "ms0:/PSP/COMMON", "ms0:/PSP/THEME", "ms0:/PSP/LICENSE", "ms0:/ISO", "ms0:/seplugins"};
    for (int i = 0; i < 10; i++) if (!strcasecmp(p, no[i])) return 1;
    return 0;
}
static void scan(const char *path, int depth) {
    SceUID d = sceIoDopen(strcmp(path, "ms0:") ? path : "ms0:/"); if (d < 0) return;
    static char buf[512]; char **sub = 0; int nsub = 0, first = ntracks;
    SceIoDirent e; memset(&e, 0, sizeof e);
    while (sceIoDread(d, &e) > 0) {
        if (e.d_name[0] != '.') {
            snprintf(buf, sizeof buf, "%s/%s", path, e.d_name);
            if (FIO_S_ISDIR(e.d_stat.st_mode)) { if (depth < 7 && !skip(buf)) { char **q = realloc(sub, (nsub + 1) * sizeof *sub); if (q) { sub = q; sub[nsub++] = strdup(buf); } } }
            else if (is_music(e.d_name)) {
                if (ntracks >= MAXT || ndirs >= MAXD) rapport("Plus de %d morceaux ou de %d dossiers : les suivants sont ignores", MAXT, MAXD);
                else if (!(tracks[ntracks].path = strdup(buf))) rapport("Memoire pleine pendant la lecture des disques");
                else { Track *t = &tracks[ntracks++]; char *pa = t->path; memset(t, 0, sizeof *t); t->path = pa; t->dir = ndirs; t->size = e.d_stat.st_size; t->ti = t->ar = t->al = "";
                    t->h = hraw(buf); t->h2 = htail(buf, 2); t->h1 = htail(buf, 1); }
            } else if (is_list(e.d_name)) { if (nlists < MAXL && (lists[nlists] = strdup(buf))) nlists++; else rapport("Plus de %d listes M3U : les suivantes sont ignorees", MAXL); }
        }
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
static int by_path(unsigned int h) { for (unsigned int k = h & 16383; slot[k]; k = (k + 1) & 16383) if (tracks[slot[k] - 1].h == h) return slot[k] - 1; return -1; }

const char *lib_name(const char *path, char *out, int n) {
    if (path[0] && path[strlen(path) - 1] == ':') { snprintf(out, n, "Carte m\xe9moire"); return out; }
    char t[300]; const char *b = strrchr(path, '/'); snprintf(t, sizeof t, "%s", b ? b + 1 : path);
    char *e = strrchr(t, '.'); if (e && (is_music(t) || is_list(t))) *e = 0;
    to_latin1(t, out, n); return out;
}
void lib_label(int t, char *out, int n) {                        // "Titre - Artiste", sinon le nom du fichier
    Track *k = &tracks[t]; if (k->ti[0]) snprintf(out, n, k->ar[0] ? "%s - %s" : "%s", k->ti, k->ar); else lib_name(k->path, out, n);
}

char *slurp(const char *p, int *len) {
    MFile f; if (mf_open(&f, p) < 0) return 0;
    char *b = f.size > 0 && f.size < 4000000 ? malloc(f.size + 1) : 0; if (b && mf_read(&f, b, f.size) != f.size) { free(b); b = 0; }
    if (b) { b[f.size] = 0; *len = f.size; } mf_close(&f); return b;
}

// ---------- listes M3U ----------
static int m3u(const char *path, int *out, int max) {
    int len, n = 0; char *b = slurp(path, &len), dir[400], full[900]; if (!b) return 0;
    snprintf(dir, sizeof dir, "%s", path); char *s = strrchr(dir, '/'); if (s) *s = 0;
    char *p = b; if (!memcmp(p, "\xef\xbb\xbf", len > 2 ? 3 : 1)) p += 3;
    while (*p && n < max) {
        char *e = p + strcspn(p, "\r\n"), c = *e; *e = 0;
        while (*p == ' ' || *p == '\t') p++;
        if (*p && *p != '#') {
            for (char *q = p; *q; q++) if (*q == '\\') *q = '/';
            while (!strncmp(p, "./", 2) || !strncmp(p, "../", 3)) p += p[1] == '/' ? 2 : 3;
            if (!strncmp(p, "ms0:", 4)) snprintf(full, sizeof full, "%s", p); else snprintf(full, sizeof full, "%s/%s", dir, p[1] == ':' && p[2] ? p + 3 : p[0] == '/' ? p + 1 : p);
            int t = by_path(hraw(full));                         // sinon dossier + nom, puis le nom seul : la liste vient souvent du PC
            if (t < 0) { unsigned int h = htail(full, 2); for (int i = 0; i < ntracks && t < 0; i++) if (tracks[i].h2 == h) t = i; }
            if (t < 0) { unsigned int h = htail(full, 1); for (int i = 0; i < ntracks && t < 0; i++) if (tracks[i].h1 == h) t = i; }
            if (t >= 0) out[n++] = t;
        }
        if (!c) break; p = e + 1;
    }
    free(b); return n;
}
int lib_list(int i, int *out) { return i >= 0 && i < nlists ? m3u(lists[i], out, ntracks) : 0; }

// ---------- favoris ----------
int lib_favs(int *out) { int n = 0; for (int i = 0; i < ntracks; i++) if (tracks[i].fav) { if (out) out[n] = i; n++; } return n; }
void lib_fav(int t) {
    if (t < 0 || t >= ntracks) return; tracks[t].fav ^= 1; int sz = 16, k;
    for (int i = 0; i < ntracks; i++) if (tracks[i].fav) sz += strlen(tracks[i].path) + 2;
    char *b = malloc(sz); if (!b) return; k = sprintf(b, "#EXTM3U\n");
    for (int i = 0; i < ntracks; i++) if (tracks[i].fav) k += sprintf(b + k, "%s\n", tracks[i].path);
    file_put("favoris.m3u", b, k); free(b);
}

// ---------- les plus ecoutes, et reprise de chaque disque ----------
#define ECO_MAGIC 0x314f4345                                       // ancien fichier, sans la date
#define ECO2_MAGIC 0x324f4345
#define REP_MAGIC 0x31504552
#define MAXREP 200
typedef struct { unsigned int q, t; int ms; } Rep; static Rep rep[MAXREP]; static int nrep, rep_neuf, eco_neuf;
int lib_top(int *out) {
    int n = 0, max = 50; static int l[50];
    for (int i = 0; i < ntracks; i++) { if (tracks[i].plays < 1) continue; int k = n < max ? n++ : tracks[l[max - 1]].plays < tracks[i].plays ? max - 1 : -1; if (k < 0) continue; for (; k > 0 && tracks[l[k - 1]].plays < tracks[i].plays; k--) l[k] = l[k - 1]; l[k] = i; }
    if (out) memcpy(out, l, n * sizeof *l); return n;
}
void lib_play(int t) { if (t >= 0 && t < ntracks) { tracks[t].plays++; tracks[t].vu = jr_now(); eco_neuf = 1; } }
// mix : un favori, un jamais ecoute, un oublie, et on recommence ; les morceaux entendus ce mois-ci ne servent qu'a completer
int lib_mix(int *out) { char p[300]; snprintf(p, sizeof p, "%s/mix.m3u", app_dir); return m3u(p, out, ntracks); }
int lib_mix_new(void) {
    int *p = malloc((ntracks * 4 + 1) * sizeof *p), n[4] = {0}, l[40], m = 0, auj = jr_now(), sz = 16, k; if (!p) return 0; srand(sceKernelGetSystemTimeLow());
    for (int i = 0; i < ntracks; i++) { Track *t = &tracks[i]; int g = t->fav ? 0 : !t->plays ? 1 : abs(auj - t->vu) > OUBLI ? 2 : 3; p[g * ntracks + n[g]++] = i; }
    for (int g = 0; g < 4; g++) for (int i = n[g] - 1; i > 0; i--) { int *q = p + g * ntracks, j = rand() % (i + 1), t = q[i]; q[i] = q[j]; q[j] = t; }
    while (m < 40 && m < ntracks) {
        int g = m % 3; for (int i = 0; i < 2 && !n[g]; i++) g = (g + 1) % 3; if (!n[g]) g = 3;
        int *q = p + g * ntracks, c = n[g] - 1;
        if (m) for (int i = c; i >= 0 && i > c - 12; i--) if (!tracks[q[i]].ar[0] || strcmp(tracks[q[i]].ar, tracks[l[m - 1]].ar)) { c = i; break; }       // pas deux fois de suite le meme artiste
        l[m++] = q[c]; q[c] = q[--n[g]];
    }
    free(p); for (int i = 0; i < m; i++) sz += strlen(tracks[l[i]].path) + 2;
    char *b = malloc(sz); if (!b) return 0; k = sprintf(b, "#EXTM3U\n"); for (int i = 0; i < m; i++) k += sprintf(b + k, "%s\n", tracks[l[i]].path);
    file_put("mix.m3u", b, k); free(b); return m;
}
static unsigned int rep_cle(const char *q, int t) { return q[0] == 'D' ? t >= 0 && t < ntracks ? hraw(dirs[tracks[t].dir].path) : 0 : q[0] ? hraw(q) ^ 0x5a5a : 0; }
void rep_note(void) {
    int t = au_index, ms = au_pos(); if (t < 0 || t >= ntracks) return; unsigned int c = rep_cle(cfg.queue, t); if (!c) return;
    int k = 0; while (k < nrep && rep[k].q != c) k++; if (k < nrep && rep[k].t == tracks[t].h && abs(rep[k].ms - ms) < 1000 && !k) return;
    if (k == nrep) { if (nrep < MAXREP) nrep++; else k = MAXREP - 1; }
    memmove(rep + 1, rep, k * sizeof *rep); rep[0] = (Rep){c, tracks[t].h, ms}; rep_neuf = 1;                             // le plus recent en tete
}
int rep_get(const char *q, int t, int *ms) {
    unsigned int c = rep_cle(q, t); *ms = 0; if (c) for (int i = 0; i < nrep; i++) if (rep[i].q == c) { int k = by_path(rep[i].t); *ms = rep[i].ms < 5000 ? 0 : rep[i].ms; return k; }
    return -1;
}
static void eco_load(void) {
    int len, *b = (int *)file_get_ok("ecoutes.dat", &len, ECO2_MAGIC, ECO_MAGIC);
    int pas = b && len >= 4 ? b[0] == ECO2_MAGIC ? 3 : b[0] == ECO_MAGIC ? 2 : 0 : 0;
    if (pas) for (int i = 1; i + pas <= len / 4; i += pas) { int t = by_path(b[i]); if (t >= 0 && b[i + 1] > 0 && b[i + 1] < 1000000) { tracks[t].plays = b[i + 1]; tracks[t].vu = pas == 3 && b[i + 2] > 0 ? b[i + 2] : 0; } } free(b);
    b = (int *)file_get_ok("reprises.dat", &len, REP_MAGIC, REP_MAGIC);
    if (b && len >= 4 && b[0] == REP_MAGIC) { nrep = (len - 4) / sizeof *rep; if (nrep > MAXREP) nrep = MAXREP; memcpy(rep, b + 1, nrep * sizeof *rep); for (int i = 0; i < nrep; i++) if (rep[i].ms < 0) rep[i].ms = 0; } free(b);
}
// ---------- notes sur 5 ----------
#define NOTE_MAGIC 0x3145544e
static int note_neuf;
void lib_note(int t, int n) { if (t < 0 || t >= ntracks) return; tracks[t].note = n < 0 ? 0 : n > 5 ? 5 : n; note_neuf = 1; }
int lib_best(int *out) {
    int n = 0; for (int s = 5; s >= 4; s--) { int a = n; for (int i = 0; i < ntracks; i++) if (tracks[i].note == s) { int k = n++; if (out) { while (k > a && tracks[out[k - 1]].plays < tracks[i].plays) { out[k] = out[k - 1]; k--; } out[k] = i; } } }
    return n;
}
static void note_load(void) {
    int len, *b = (int *)file_get_ok("notes.dat", &len, NOTE_MAGIC, NOTE_MAGIC);
    if (b && len >= 4 && b[0] == NOTE_MAGIC) for (int i = 1; i + 2 <= len / 4; i += 2) { int t = by_path(b[i]); if (t >= 0 && b[i + 1] >= 0 && b[i + 1] <= 5) tracks[t].note = b[i + 1]; }
    free(b);
}
void lib_save(void) {
    int *b = malloc((ntracks * 3 + 1) * 4 + sizeof rep + 4), n = 1; if (!b) return;
    if (eco_neuf) { b[0] = ECO2_MAGIC; for (int i = 0; i < ntracks; i++) if (tracks[i].plays) { b[n++] = tracks[i].h; b[n++] = tracks[i].plays; b[n++] = tracks[i].vu; } if (file_put("ecoutes.dat", b, n * 4)) eco_neuf = 0; }
    if (note_neuf) { int *c = malloc((ntracks * 2 + 1) * 4), k = 1; if (c) { c[0] = NOTE_MAGIC; for (int i = 0; i < ntracks; i++) if (tracks[i].note) { c[k++] = tracks[i].h; c[k++] = tracks[i].note; } if (file_put("notes.dat", c, k * 4)) note_neuf = 0; free(c); } }
    if (rep_neuf) { b[0] = REP_MAGIC; memcpy(b + 1, rep, nrep * sizeof *rep); if (file_put("reprises.dat", b, 4 + nrep * sizeof *rep)) rep_neuf = 0; }
    free(b);
}

// ---------- index des titres, garde sur la carte pour ne lire chaque fichier qu'une fois ----------
#define IDX_MAGIC 0x31544954
static void idx_load(void) {
    char p[300]; int len, k = 4; snprintf(p, sizeof p, "%s/titres.idx", app_dir); char *b = slurp(p, &len); if (!b) return;   // garde en memoire : les titres pointent dedans
    if (len < 8 || *(int *)b != IDX_MAGIC) { free(b); return; }
    while (k + 11 <= len) {
        unsigned int h; int sz; char *s[3]; memcpy(&h, b + k, 4); memcpy(&sz, b + k + 4, 4); k += 8;
        for (int i = 0; i < 3; i++) { s[i] = b + k; while (k < len && b[k]) k++; if (k >= len) return; k++; }
        int t = by_path(h); if (t >= 0 && tracks[t].size == sz) { tracks[t].ti = s[0]; tracks[t].ar = s[1]; tracks[t].al = s[2]; tracks[t].tagged = 1; }
    }
}
static void idx_save(void) {
    int sz = 4, k = 4; for (int i = 0; i < ntracks; i++) sz += 11 + strlen(tracks[i].ti) + strlen(tracks[i].ar) + strlen(tracks[i].al);
    char *b = malloc(sz); if (!b) return; *(int *)b = IDX_MAGIC;
    for (int i = 0; i < ntracks; i++) { Track *t = &tracks[i]; char *s[3] = {t->ti, t->ar, t->al}; memcpy(b + k, &t->h, 4); memcpy(b + k + 4, &t->size, 4); k += 8; for (int j = 0; j < 3; j++) { int l = strlen(s[j]) + 1; memcpy(b + k, s[j], l); k += l; } }
    file_put("titres.idx", b, k); free(b);
}
static unsigned int le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static void flac_tags(MFile *f, TrackInfo *t) {
    unsigned char h[8]; int at = 4; mf_seek(f, 0); if (mf_read(f, h, 4) != 4 || memcmp(h, "fLaC", 4)) return;
    for (int g = 0; g < 64; g++) {
        if (mf_seek(f, at) < 0 || mf_read(f, h, 4) != 4) return;
        int last = h[0] >> 7, ty = h[0] & 127, l = h[1] << 16 | h[2] << 8 | h[3], end = at + 4 + l;
        if (ty == 4) {
            if (mf_read(f, h, 4) != 4) return; unsigned int v = le32(h); at += 8; if (v > (unsigned)l || mf_seek(f, at += v) < 0 || mf_read(f, h, 4) != 4) return;
            unsigned int n = le32(h); at += 4;
            for (unsigned int i = 0; i < n && i < 200 && at < end; i++) {
                char s[160]; if (mf_seek(f, at) < 0 || mf_read(f, h, 4) != 4) return; v = le32(h); if (v > (unsigned)l) return; at += 4 + v;
                int m = v < sizeof s - 1 ? v : sizeof s - 1; if (mf_read(f, s, m) != m) return; s[m] = 0;
                if (!strncasecmp(s, "TITLE=", 6)) to_latin1(s + 6, t->title, sizeof t->title);
                else if (!strncasecmp(s, "ARTIST=", 7)) to_latin1(s + 7, t->artist, sizeof t->artist);
                else if (!strncasecmp(s, "ALBUM=", 6)) to_latin1(s + 6, t->album, sizeof t->album);
            }
            return;
        }
        if (last) return; at = end;
    }
}
static int indexer(SceSize a, void *arg) {                       // en fond, sans gener la lecture
    static TrackInfo ti; int neuf = 0;
    for (int i = 0; i < ntracks; i++) {
        Track *t = &tracks[i]; if (t->tagged) continue;
        MFile f; memset(&ti, 0, sizeof ti);
        if (mf_open(&f, t->path) >= 0) { int end; if (ext_is(t->path, "mp3")) id3_read(&f, &ti, &end); else if (ext_is(t->path, "flac")) flac_tags(&f, &ti); mf_close(&f); }
        int l0 = strlen(ti.title) + 1, l1 = strlen(ti.artist) + 1, l2 = strlen(ti.album) + 1; char *s = malloc(l0 + l1 + l2);
        if (s) { memcpy(s, ti.title, l0); memcpy(s + l0, ti.artist, l1); memcpy(s + l0 + l1, ti.album, l2); t->ar = s + l0; t->al = s + l0 + l1; __sync_synchronize(); t->ti = s; }
        t->tagged = 1; neuf++; sceKernelDelayThread(4000);
    }
    lib_done = 1; if (neuf) idx_save();
    return 0;
}

// ---------- recherche : tous les mots, dans le titre, l'artiste, l'album ou le nom du fichier ----------
int lib_find(const char *q, int *out, int max) {
    char w[32], *tok[6], s[460], u[460], nm[120]; int nt = 0, n = 0; snprintf(w, sizeof w, "%s", q);
    for (char *p = strtok(w, " "); p && nt < 6; p = strtok(0, " ")) tok[nt++] = p;
    if (!nt) return 0; static unsigned char hit[MAXT]; memset(hit, 0, sizeof hit);
    for (int i = 0; i < ntracks; i++) {
        Track *t = &tracks[i]; int ok = 1; snprintf(s, sizeof s, "%s %s %s %s", t->ti, t->ar, t->al, lib_name(t->path, nm, sizeof nm)); fold(s, u, sizeof u);
        for (int k = 0; k < nt && ok; k++) if (!strstr(u, tok[k])) ok = 0;
        if (ok) { fold(t->ar, s, sizeof s); int l = strlen(tok[0]); hit[i] = !strncmp(u, tok[0], l) || !strncmp(s, tok[0], l) ? 2 : 1; }
    }
    for (int p = 2; p; p--) for (int i = 0; i < ntracks && n < max; i++) if (hit[i] == p) out[n++] = i;   // d'abord ceux qui commencent par le mot
    return n;
}

// file d'attente, memorisee pour le prochain demarrage : "" tout, "D" dossier, "F" favoris, "P" les plus ecoutes, "M" mix, "L..." liste
void lib_queue(const char *q, int t) {
    int *l = malloc((ntracks + 50) * sizeof *l), n = 0; if (q != cfg.queue) rep_note(); if (q != cfg.queue) snprintf(cfg.queue, sizeof cfg.queue, "%s", q);
    if (l && q[0] == 'F') n = lib_favs(l); else if (l && q[0] == 'P') n = lib_top(l); else if (l && q[0] == 'M') n = lib_mix(l); else if (l && q[0] == 'B') n = lib_best(l); else if (l && q[0] == 'L') n = m3u(q + 1, l, ntracks);
    if (n) au_queue_list(l, n); else if (q[0] == 'D' && t >= 0) au_queue_dir(tracks[t].dir); else { au_queue_dir(-1); if (q[0]) cfg.queue[0] = 0; }
    free(l);
}

void lib_scan(void) {
    tracks = malloc(MAXT * sizeof *tracks); dirs = malloc(MAXD * sizeof *dirs);
    if (!tracks || !dirs) { free(tracks); free(dirs); tracks = malloc(sizeof *tracks); dirs = malloc(sizeof *dirs); rapport("Memoire pleine : musique non lue"); lib_done = 1; return; }
    scan("ms0:/MUSIC", 0); scan("ms0:/PSP/MUSIC", 0); scan("ms0:", 0);
    for (int i = 0; i < ntracks; i++) { unsigned int k = tracks[i].h & 16383; while (slot[k]) k = (k + 1) & 16383; slot[k] = i + 1; }
    char p[310]; int *l = malloc((ntracks + 1) * sizeof *l); snprintf(p, sizeof p, "%s/favoris.m3u", app_dir);
    { int fd = sceIoOpen(p, PSP_O_RDONLY, 0777); if (fd >= 0) sceIoClose(fd); else strcat(p, ".bak"); }   // favoris perdus : la copie de secours
    if (l) { int n = m3u(p, l, ntracks); for (int i = 0; i < n; i++) tracks[l[i]].fav = 1; free(l); }
    idx_load(); eco_load(); note_load();
    SceUID t = sceKernelCreateThread("titres", indexer, 0x48, 0x8000, PSP_THREAD_ATTR_USER, 0); if (t >= 0) sceKernelStartThread(t, 0, 0);
}
