// Trace du trajet : un fichier GPX par trajet du journal, lisible sur PC et sur la carte. Le pied de page est reecrit a chaque ajout.
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <psprtc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "app.h"
#define FIN "</trkseg></trk></gpx>\n"
static char buf[6000]; static int nb, t0 = -1, pos = -1, lx, ly, vierge = 1; static float lc, age;

static void nom(int t, char *o, int n) { int y, m, d; jr_date(t, &y, &m, &d); snprintf(o, n, "%s/traces/%04d-%02d-%02d_%02dh%02d.gpx", app_dir, y, m, d, t / 60 % 24, t % 60); }
static int deg(char *o, double v) { int u = lround(v * 1e6); return sprintf(o, "%s%d.%06d", u < 0 ? "-" : "", abs(u) / 1000000, abs(u) % 1000000); }

void tr_flush(void) {
    char p[340]; if (nb <= 0 || t0 < 0) return; age = 0; nom(t0, p, sizeof p);
    if (pos < 0) {                                             // premier ajout : reprend derriere le dernier point complet du fichier
        char q[300]; MFile f; pos = 0; snprintf(q, sizeof q, "%s/traces", app_dir); sceIoMkdir(q, 0777);
        if (mf_open(&f, p) >= 0) {
            char b[401]; int a = f.size > 400 ? f.size - 400 : 0, n; mf_seek(&f, a); n = mf_read(&f, b, 400); b[n > 0 ? n : 0] = 0;
            for (char *s = b; (s = strstr(s, "</trkpt>\n")); s += 9) pos = a + (s - b) + 9; mf_close(&f);
        }
    }
    int fd = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT, 0777); if (fd < 0) { if (nb > 5000) nb = 0; pos = -1; return; }
    static const char tete[] = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<gpx version=\"1.1\" creator=\"PROBE\" xmlns=\"http://www.topografix.com/GPX/1/1\"><trk><name>Trajet</name><trkseg>\n";
    int ok = 1, n = pos ? 0 : sizeof tete - 1; sceIoLseek32(fd, pos, PSP_SEEK_SET);
    if (n) ok = sceIoWrite(fd, tete, n) == n;
    ok = ok && sceIoWrite(fd, buf, nb) == nb && sceIoWrite(fd, FIN, sizeof FIN - 1) == sizeof FIN - 1; sceIoClose(fd);
    if (ok) { pos += n + nb; nb = 0; } else { pos = -1; if (nb > 5000) nb = 0; }
}
void tr_tick(float dt) {                                       // un point tous les 60 m, et a chaque changement de cap
    age += dt; if (nb && age > 45) tr_flush();
    if (!cfg.trace || cfg.gps != 1 || gps.state != GPS_FIX || car_kmh < 5 || !ntrips || !car_ok) return;
    if (trips[0].t0 != t0) { tr_flush(); nb = 0; t0 = trips[0].t0; pos = -1; vierge = 1; }
    float d = vierge ? 1e9f : dist_m(lx, ly, car_x, car_y), c = fabsf(fmodf(car_hdg - lc + 900, 360) - 180); if (d < 60 && (d < 8 || c < 8)) return;
    double la, lo; ScePspDateTime t; world_to_ll(car_x, car_y, &la, &lo); sceRtcGetCurrentClockLocalTime(&t); vierge = 0; lx = car_x; ly = car_y; lc = car_hdg;
    if (nb > 5800) tr_flush(); if (nb > 5800) return;
    nb += sprintf(buf + nb, "<trkpt lat=\""); nb += deg(buf + nb, la); nb += sprintf(buf + nb, "\" lon=\""); nb += deg(buf + nb, lo);
    nb += sprintf(buf + nb, "\"><ele>%d</ele><time>%04d-%02d-%02dT%02d:%02d:%02d</time></trkpt>\n", (int)gps.alt, t.year, t.month, t.day, t.hour, t.minute, t.second);
}
void tr_drop(int t) { char p[340]; nom(t, p, sizeof p); sceIoRemove(p); if (t == t0) { nb = 0; t0 = -1; pos = -1; } }
static double lire(const char *s) { int neg = *s == '-', k = 0; double v = 0, u = 1; if (neg) s++; for (; *s >= '0' && *s <= '9'; s++) v = v * 10 + *s - '0'; if (*s == '.') for (s++; *s >= '0' && *s <= '9' && k < 8; s++, k++) { u *= 10; v = v * 10 + *s - '0'; } v /= u; return neg ? -v : v; }
int tr_load(int t, Node **out) {                               // points du trajet, en unites monde ; a liberer
    char p[340]; int len, n = 0, max = 0; Node *o = 0; *out = 0; if (t == t0) tr_flush(); nom(t, p, sizeof p); char *b = slurp(p, &len); if (!b) return 0;
    for (char *s = b; (s = strstr(s, "lat=\"")) && n < 60000;) {
        double la = lire(s += 5); if (!(s = strstr(s, "lon=\""))) break; double lo = lire(s += 5); if (fabs(la) > 85 || fabs(lo) > 180) continue;
        if (n == max) { Node *q = realloc(o, (max = max ? max * 2 : 512) * sizeof *q); if (!q) break; o = q; }
        ll_to_world(la, lo, &o[n].x, &o[n].y); n++;
    }
    free(b); if (n < 2) { free(o); return 0; } *out = o; return n;
}
