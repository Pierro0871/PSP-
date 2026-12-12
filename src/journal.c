// Journal des trajets : un trajet se termine apres 20 minutes sans rouler. Cent trajets gardes, et un fichier pour tableur.
#include <pspkernel.h>
#include <psprtc.h>
#include <stdio.h>
#include <stdlib.h>
#include "app.h"
#define JR_MAGIC 0x314c524a
Trip trips[MAXTRIP]; int ntrips; static int dirty; static float acc, secs;

static int days(int y, int m, int d) { y -= m <= 2; int e = y / 400, o = y - e * 400, n = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; return e * 146097 + o * 365 + o / 4 - o / 100 + n - 730425; }   // depuis le 1er janvier 2000
int jr_now(void) { ScePspDateTime t; sceRtcGetCurrentClockLocalTime(&t); return days(t.year, t.month, t.day) * 1440 + t.hour * 60 + t.minute; }
void jr_date(int t, int *y, int *m, int *d) {
    int z = t / 1440 + 730425, e = z / 146097, o = z - e * 146097, a = (o - o / 1460 + o / 36524 - o / 146096) / 365, n = o - (365 * a + a / 4 - a / 100), p = (5 * n + 2) / 153;
    *d = n - (153 * p + 2) / 5 + 1; *m = p < 10 ? p + 3 : p - 9; *y = e * 400 + a + (*m <= 2);
}
void jr_load(void) {
    char p[300]; MFile f; snprintf(p, sizeof p, "%s/journal.dat", app_dir); int h[2]; if (mf_open(&f, p) < 0) return;
    if (mf_read(&f, h, 8) == 8 && h[0] == JR_MAGIC && h[1] > 0 && h[1] <= MAXTRIP && mf_read(&f, trips, h[1] * sizeof *trips) == h[1] * (int)sizeof *trips) ntrips = h[1];
    mf_close(&f);
    for (int i = 0; i < ntrips; i++) { Trip *t = &trips[i]; t->a[27] = t->b[27] = 0; if (t->t0 < 0 || t->t0 > 100 * 366 * 1440 || t->t1 < t->t0 || t->m < 0 || t->s < 0) { ntrips = i; break; } }
}
void jr_save(int csv) {
    if (dirty) { char *b = malloc(8 + sizeof trips); if (b) { int h[2] = {JR_MAGIC, ntrips}; memcpy(b, h, 8); memcpy(b + 8, trips, ntrips * sizeof *trips); if (file_put("journal.dat", b, 8 + ntrips * sizeof *trips)) dirty = 0; free(b); } }
    if (!csv || !ntrips) return; char *b = malloc(80 + ntrips * 140); if (!b) return; int k = sprintf(b, "date;heure;depart;arrivee;km;minutes;moyenne km/h;max km/h\r\n");
    for (int i = ntrips - 1; i >= 0; i--) { Trip *t = &trips[i]; int y, m, d; jr_date(t->t0, &y, &m, &d);
        k += sprintf(b + k, "%02d/%02d/%d;%02d:%02d;%s;%s;%d,%d;%d;%d;%d\r\n", d, m, y, t->t0 / 60 % 24, t->t0 % 60, t->a, t->b, t->m / 1000, t->m / 100 % 10, t->s / 60, t->s ? (int)(t->m * 3.6f / t->s) : 0, t->max); }
    file_put("journal.csv", b, k); free(b);
}
static void nom(char *o, const char *s) { int k = 0; for (; *s && k < 27; s++) o[k++] = *s == ';' ? ',' : *s; o[k] = 0; }
void jr_tick(float dt, const char *rue) {                       // seulement avec le vrai GPS
    if (cfg.gps != 1 || gps.state != GPS_FIX || car_kmh < 5) return;
    int t = jr_now(); Trip *c = trips;
    if (!ntrips || t - c->t1 > 20 || t < c->t1) {
        if (ntrips && c->m < 200) { tr_drop(c->t0); memmove(trips, trips + 1, --ntrips * sizeof *trips); }       // quelques metres sur un parking ne comptent pas
        if (ntrips == MAXTRIP) ntrips--; memmove(trips + 1, trips, ntrips * sizeof *trips); ntrips++;
        memset(c, 0, sizeof *c); c->t0 = t; acc = secs = 0;
    }
    c->t1 = t; acc += car_kmh / 3.6f * dt; secs += dt; if (car_kmh > c->max) c->max = car_kmh;
    if (acc >= 10) { int m = acc; acc -= m; c->m += m; dirty = 1; } if (secs >= 1) { int s = secs; secs -= s; c->s += s; }
    if (rue[0]) { if (!c->a[0]) nom(c->a, rue); nom(c->b, rue); }
}
