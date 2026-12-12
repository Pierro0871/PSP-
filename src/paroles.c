// Paroles synchronisees : le fichier .lrc qui porte le nom du morceau, dans le meme dossier.
#include <stdio.h>
#include <stdlib.h>
#include "app.h"
#define MAXP 900
static struct { int ms; char *s; } L[MAXP]; static char *b; int lrc_n;

static int nombre(char **p) { int v = 0; while (**p >= '0' && **p <= '9' && v < 100000) v = v * 10 + *(*p)++ - '0'; return v; }
static int chrono(char **p, int *ms) {                         // "[01:23.45" : renvoie 1 et avance apres le crochet
    char *q = *p + 1; if (*q < '0' || *q > '9') return 0; int m = nombre(&q); if (*q++ != ':') return 0; int s = nombre(&q), f = 0;
    if (*q == '.' || *q == ':') { q++; int k = 0; for (; *q >= '0' && *q <= '9'; q++, k++) if (k < 3) f = f * 10 + *q - '0'; for (; k < 3; k++) f *= 10; }
    if (*q != ']' && *q != '>') return 0; *ms = (m * 60 + s) * 1000 + f; *p = q + 1; return 1;
}
void lrc_load(const char *path) {
    char p[516]; int len, dec = 0; free(b); b = 0; lrc_n = 0; snprintf(p, 512, "%s", path); char *e = strrchr(p, '.'); if (!e || strchr(e, '/')) return;
    strcpy(e, ".lrc"); if (!(b = slurp(p, &len))) { strcpy(e, ".LRC"); if (!(b = slurp(p, &len))) return; }
    char *s = b; if (len > 2 && !memcmp(s, "\xef\xbb\xbf", 3)) s += 3;
    while (*s) {
        char *f = s + strcspn(s, "\r\n"), c = *f; int t[16], n = 0; *f = 0;
        while (*s == ' ') s++;
        while (*s == '[' && n < 16 && chrono(&s, &t[n])) { n++; while (*s == ' ') s++; }
        if (!n && !strncasecmp(s, "[offset:", 8)) dec = atoi(s + 8);
        if (n) {
            char *o = s, *i = s; int x; while (*i) { if (*i == '<' && chrono(&i, &x)) continue; *o++ = *i++; } *o = 0;   // reperes mot a mot retires
            to_latin1(s, s, o - s + 1); for (int k = strlen(s); k > 0 && s[k - 1] == ' '; k--) s[k - 1] = 0;
            for (int k = 0; k < n && lrc_n < MAXP; k++) { int j = lrc_n++; for (; j > 0 && L[j - 1].ms > t[k]; j--) L[j] = L[j - 1]; L[j].ms = t[k]; L[j].s = s; }
        }
        if (!c) break; s = f + 1;
    }
    for (int i = 0; i < lrc_n; i++) L[i].ms -= dec;
    if (!lrc_n) { free(b); b = 0; }
}
int lrc_at(int ms) { int a = 0, z = lrc_n; while (a < z) { int m = (a + z) / 2; if (L[m].ms <= ms) a = m + 1; else z = m; } return a - 1; }   // ligne en cours, -1 avant la premiere
const char *lrc_txt(int i) { return i >= 0 && i < lrc_n ? L[i].s : ""; }
int lrc_ms(int i) { return i >= 0 && i < lrc_n ? L[i].ms : 1 << 30; }
