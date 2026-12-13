// Les cinq ecrans : K7, DISQUES, CARTE, BORD, REGLAGES + animation de demarrage.
#include <pspkernel.h>
#include <psprtc.h>
#include <psppower.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "gfx.h"
#include "app.h"
#include "ui.h"

enum { S_K7, S_DISC, S_MAP, S_DASH, S_SET, NSCREEN };
static int scr, T, toast_t, veille, volet, eco_on; static float fps = 60;
static int aide_t, aide_scr = -1, aide_ici, vrap, set_dans, bat_bas, sauver;   // aide des touches (images restantes, ecran) ; rapport ouvert ; sous-ecran des reglages ; batterie a 10 %
static float roadpos;
static char t1[96], t2[96];
enum { NSCENE = 8 };                                            // 5 a 7 : visualiseurs plein ecran
static int limit;                                               // limitation de la rue, 0 si inconnue
static const float zooms[10] = {1, 1.6f, 2.5f, 4, 7, 12, 25, 50, 110, 260};

static const char *const nuits[5] = {"JOUR", "NUIT", "AUTO", "AUBE", "COUCHANT"};
static int moment;                                             // 0 plein jour, 1 aube, 2 couchant
static float arc;                                              // place de la lumiere : -1 a gauche le matin, 1 a droite le soir
int ui_is_night(void) {
    static const float rise[12] = {8.6f, 8, 7.1f, 7.1f, 6.3f, 5.8f, 6, 6.7f, 7.4f, 8.1f, 7.7f, 8.4f};
    static const float set[12] = {17.3f, 18.1f, 18.9f, 20.6f, 21.3f, 21.9f, 21.7f, 21, 20, 18.9f, 17.1f, 16.9f};
    moment = cfg.night == 3 ? 1 : cfg.night == 4 ? 2 : 0; arc = moment == 1 ? -1 : moment == 2 ? 1 : 0; gfx_moment(moment); if (cfg.night != 2) return cfg.night == 1;
    ScePspDateTime d; heure(&d);
    int m = (d.month + 11) % 12; float h = d.hour + d.minute / 60.0f;
    arc = (h - rise[m]) / (set[m] - rise[m]) * 2 - 1; if (arc < -1) arc = -1; if (arc > 1) arc = 1;
    moment = h < rise[m] + 1.2f ? 1 : h > set[m] - 1.5f ? 2 : 0; gfx_moment(moment); return h < rise[m] || h > set[m];
}

void ui_toast(const char *a, const char *b) { snprintf(t1, sizeof t1, "%s", a); snprintf(t2, sizeof t2, "%s", b); toast_t = 240; }

static void mmss(char *o, int ms) {
    int s = ms / 1000;
    if (s >= 3600) sprintf(o, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else sprintf(o, "%d:%02d", s / 60, s % 60);
}
static void fdist(char *o, float m) {
    if (!(m > 0)) m = 0;
    if (m < 975) sprintf(o, "%d M", m > 300 ? (int)(m / 50 + .5f) * 50 : (int)(m / 10 + .5f) * 10);
    else if (m < 20000) sprintf(o, "%d.%d KM", (int)(m / 1000), (int)(m / 100) % 10);
    else sprintf(o, "%d KM", (int)(m / 1000));
}

// ---------- analyseur de spectre ----------
#define NB 16
static float band[NB], peak[NB], energy;
static void spectrum(void) {
    static float re[512], im[512], cr[256], ci[256], win[512]; static int init; static short s[1024];
    if (!init) {
        init = 1;
        for (int i = 0; i < 256; i++) { cr[i] = cosf(i * 6.2831853f / 512); ci[i] = -sinf(i * 6.2831853f / 512); }
        for (int i = 0; i < 512; i++) win[i] = .5f - .5f * cosf(i * 6.2831853f / 512);
    }
    memcpy(s, au_vis, sizeof s);
    for (int i = 0; i < 512; i++) {
        int r = 0; for (int b = 0; b < 9; b++) r |= (i >> b & 1) << (8 - b);
        re[r] = (s[i * 2] + s[i * 2 + 1]) * win[i] / 65536; im[r] = 0;
    }
    for (int n = 2; n <= 512; n <<= 1) for (int i = 0; i < 512; i += n) for (int k = 0; k < n / 2; k++) {
        int a = i + k, b = a + n / 2, w = k * (512 / n);
        float tr = re[b] * cr[w] - im[b] * ci[w], ti = re[b] * ci[w] + im[b] * cr[w];
        re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
    }
    static const unsigned char e[NB + 1] = {1, 2, 3, 4, 5, 7, 9, 12, 16, 21, 28, 38, 52, 72, 100, 140, 190};
    float sum = 0;
    for (int b = 0; b < NB; b++) {
        float m = 0;
        for (int k = e[b]; k < e[b + 1]; k++) { float p = re[k] * re[k] + im[k] * im[k]; if (p > m) m = p; }
        float v = m > 1e-6f ? (log10f(m) * 10 + 14 + b * 1.1f) / 52 : 0;
        v = v < 0 ? 0 : v > 1 ? 1 : v;
        band[b] = v > band[b] ? v : band[b] - .035f; if (band[b] < 0) band[b] = 0;
        peak[b] = band[b] > peak[b] ? band[b] : peak[b] - .012f;
        if (b < 4) sum += v;
    }
    energy += (sum / 4 - energy) * .2f;
}

// ---------- decor ----------
static int isnight;
static void studio(int hor, int bot) {                         // fond uni de studio : clair le jour, sombre la nuit ; gris et mouille sous la pluie
    int pl = cfg.meteo == 2, ne = cfg.meteo == 3; rect(0, 0, SW, hor, isnight ? N(0) : W(pl ? 4 : 6)); glow(isnight ? 120 : 120 + arc * 84, hor * 3 / 5 + fabsf(arc) * 10, 112, isnight ? N(1) : W(pl ? 5 : 7), 13);
    if (moment && !isnight && !pl) glow(120 + arc * 104, hor - 4, 34, W(7), 15);                  // soleil bas
    rect(0, hor, SW, bot - hor, isnight ? ne ? N(3) : K : ne ? N(7) : W(pl ? 3 : 5)); dither(0, hor, SW, 2, isnight ? ne ? N(2) : N(0) : ne ? N(6) : W(pl ? 3 : 4));
    if (ne) for (int x = 0; x < SW; x++) { int h = 1 + (int)(sinf(x * .07f) * 1.3f + sinf(x * .19f) * .8f); if (h > 0) rect(x, hor - h, 1, h, isnight ? N(3) : N(7)); }   // congeres
}
static void reflet(const Sprite *s, int x, int by, int flip, int bot) {        // sol brillant : la voiture a l'envers, tramee, qui ondule sous la pluie
    if (cfg.meteo != 1 && cfg.meteo != 2) return;
    for (int y = by; y < bot; y++) {
        int j = s->h - 1 - (y - by) * 5 / 4, o = cfg.meteo == 2 ? (int)(sinf(y * 1.9f + T * .12f) * 1.6f) : 0; if (j < 0) break;
        for (int i = y & 1; i < s->w; i += 2) { int c = s->px[j * s->w + (flip ? s->w - 1 - i : i)]; if (c) px(x + i + o, y, c); }
    }
}
static void pluie(int hor, int bot) {                          // pluie, neige ou brouillard, devant la voiture
    if (cfg.meteo == 3) for (int i = 0; i < 90; i++) {         // flocons : trois tailles, ils tombent en se balancant
        unsigned int q = i * 2654435761u; q ^= q >> 15; int p = i % 3, h = bot - 11, s = (q % 997) + T * (p + 2) / 4, cy = 11 + s % h; unsigned int z = (q + s / h * 40503u) * 2246822519u;
        int cx = (int)((z >> 8) % SW) + sinf(T * .03f + i) * (3 + p * 2); if (p == 2) rect(cx, cy, 2, 2, N(7)); else px(cx, cy, isnight ? N(5 + p) : N(7)); if (!isnight && p == 2) hline(cx, cx + 1, cy + 2, W(4));
    }
    if (cfg.meteo == 4) {                                      // nappes tramees qui derivent, plus epaisses vers le sol
        static const unsigned char bay[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        static float s1[SW], c1[SW], s2[SW], c2[SW]; static int init; if (!init) { init = 1; for (int x = 0; x < SW; x++) { s1[x] = sinf(x * .023f); c1[x] = cosf(x * .023f); s2[x] = sinf(x * .051f); c2[x] = cosf(x * .051f); } }
        for (int y = 11; y < bot; y++) {
            float p = T * .011f + y * .05f, q = y * .11f - T * .017f, a = cosf(p) * 2.6f, b = sinf(p) * 2.6f, c = cosf(q) * 1.7f, d = sinf(q) * 1.7f, e = 1.2f + 4.4f * (y - 11) / (bot - 11);
            for (int x = 0; x < SW; x++) { float v = e + s1[x] * a + c1[x] * b + s2[x] * c + c2[x] * d; if (v > 8) v = 8; if (v > bay[y & 3][x & 3]) px(x, y, isnight ? N(2) : W(6)); }
        }
    }
    if (cfg.meteo != 2) return;
    for (int i = 0; i < 46; i++) {                             // trois profondeurs de gouttes, un peu couchees par le vent
        unsigned int q = i * 2654435761u; q ^= q >> 15; int v = 3 + i % 3, cy = 11 + (q % 97 + T * v) % (bot - 4), n = (T * v + q % 97) / (bot - 4); unsigned int z = (q + n * 40503u) * 2246822519u; int cx = (z >> 8) % (SW + 20) - cy / 5;
        line(cx, cy, cx - 1 - i % 3, cy + 3 + v, 1, i % 3 == 2 ? isnight ? N(5) : N(7) : isnight ? N(3) : N(5));
    }
    for (int i = 0; i < 12; i++) {                             // eclats au sol
        int a = (T + i * 7) % 18, n = (T + i * 7) / 18; unsigned int z = (i * 977u + n * 40503u) * 2246822519u; int x = (z >> 8) % SW, y = hor + 3 + (z >> 20) % (bot - hor - 4), k = a / 3;
        if (a < 12) { px(x - k, y, N(6)); px(x + k, y, N(6)); if (a < 5) px(x, y - 2, N(7)); }
    }
}
static float phare;                                            // phares escamotables : 0 rentres, 1 leves
static void advance(float dt) {                                // vraie vitesse, sinon la musique fait rouler
    static float sv; static int init; if (!init) { init = 1; phare = isnight; }
    phare += isnight ? dt * 1.1f : -dt * 1.1f; phare = phare < 0 ? 0 : phare > 1 ? 1 : phare; float v = car_kmh > 2 ? car_kmh : au_paused ? 0 : 55 + energy * 70;
    sv += (v - sv) * dt * 1.5f; roadpos += sv * dt * .16f; if (roadpos > 4000) roadpos -= 4000;
}

static int cligno, freine;                                     // 1 gauche, 2 droite ; feux stop
static void spr_feux(const Sprite *s, int x, int y, int flip, int stop, int cl) {   // clignotants (ambre) et feux (rouge) surlignes, avec leur halo
    int n[4] = {0}, sx[4] = {0}, sy[4] = {0}; if (T / 20 & 1) cl = 0;
    for (int pass = 0; pass < 2; pass++) {
        if (pass) for (int k = 0; k < 4; k++) if (n[k] > 3) glow(x + sx[k] / n[k], y + sy[k] / n[k], s->w > 60 ? 15 : 8, k < 2 ? Y(6) : R(6), 9);
        for (int j = 0; j < s->h; j++) for (int i = 0; i < s->w; i++) {
            int c = s->px[j * s->w + (flip ? s->w - 1 - i : i)], d = i >= s->w / 2, k = -1; if (!c) continue;
            if (c >= Y(2) && c <= Y(5) && cl >> d & 1) { k = d; c = Y(7); } else if (stop && c >= R(3) && c <= R(7)) { k = 2 + d; c = R(7); }
            if (pass) px(x + i, y + j, c); else if (k >= 0) { n[k]++; sx[k] += i; sy[k] += j; }
        }
    }
}
static void scene_dos(void) {
    int b = !au_paused && energy > .62f, m = cfg.meteo == 1 || cfg.meteo == 2, x = 68, y = (m ? 13 : 22) + b, feux = isnight || au_paused, hor = m ? 62 : 70; const Sprite *s = feux ? &spr_car_rear_n : &spr_car_rear;
    studio(hor, 92); reflet(s, x, y + s->h - 1, 0, 92);
    if (feux) { glow(x + 6, y + 33, 14, R(5), au_paused ? 8 : 5); glow(x + 98, y + 33, 14, R(5), au_paused ? 8 : 5); }   // halo derriere la carrosserie
    spr_feux(s, x, y, 0, freine, cligno);
    if (cfg.meteo == 2) { float a = -1.35f + 2.7f * (.5f - .5f * cosf(T * .055f)); line(x + 52, y + 21, x + 52 + sinf(a) * 17, y + 21 - cosf(a) * 14, 1, K); rect(x + 51, y + 20, 3, 2, K); }   // essuie-glace arriere
    pluie(hor, 92);
}
static void scene_profil(void) {                               // les roues tournent a la vitesse reelle, ou en musique
    static const Sprite *fr[2][3] = {{&spr_cote_0, &spr_cote_1, &spr_cote_2}, {&spr_coten_0, &spr_coten_1, &spr_coten_2}};
    int b = !au_paused && energy > .62f, m = cfg.meteo == 1 || cfg.meteo == 2, y0 = m ? 13 : 22, hor = m ? 62 : 70, w = (int)(roadpos * 1.7f) % 3, leve = phare >= 1, allume = leve && isnight; const Sprite *s = fr[leve][w], *o = fr[0][w]; studio(hor, 92); clip_set(0, 11, SW, 92); reflet(s, 32, y0 + s->h - 3, 0, 92);
    if (isnight) glow(32 + 168, y0 + 36, 12, R(5), 6);
    if (!leve && phare > 0) {                                  // le bloc sort du capot : on le dessine avant la caisse, encore enfonce
        const Sprite *u = fr[1][w]; int d = (1 - phare) * 9 + .5f; for (int j = 24; j < 36; j++) for (int i = 10; i < 30; i++) { int c = u->px[j * u->w + i]; if (c && c != o->px[j * o->w + i]) px(32 + i, y0 - b + j + d, c); }
    }
    spr_feux(s, 32, y0 - b, 0, freine, cligno & 1 ? 3 : 0);          // on voit son cote gauche
    if (allume) {                                             // faisceau trame vers l'avant
        static const unsigned char bay[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        int lx = 32 + PHARE_COTE0X, ly = y0 + PHARE_COTE0Y; for (int x = 0; x < lx; x++) { int s = lx - x; for (int y = ly - 1 - s / 9; y < ly + 2 + s * 5 / 9; y++) if (2 + x * 8 / lx > bay[y & 3][x & 3]) px(x, y, Y(6)); }
        glow(lx, ly, 7, Y(7), 7);
    }
    pluie(hor, 92); clip_reset();
}
static void scene_plateau(void) {                              // salon de l'auto, 25 vues dessinees pour un demi-tour ; va-et-vient entre les deux trois-quarts, jamais de face ni de dos
    static const Sprite *f[25] = {&spr_tour_00,&spr_tour_01,&spr_tour_02,&spr_tour_03,&spr_tour_04,&spr_tour_05,&spr_tour_06,&spr_tour_07,&spr_tour_08,&spr_tour_09,&spr_tour_10,&spr_tour_11,&spr_tour_12,&spr_tour_13,&spr_tour_14,&spr_tour_15,&spr_tour_16,&spr_tour_17,&spr_tour_18,&spr_tour_19,&spr_tour_20,&spr_tour_21,&spr_tour_22,&spr_tour_23,&spr_tour_24};
    const int cx = 120, cy = 63; float v = 11.5f + 8.5f * sinf(T * .0105f), a = v * .1309f; int k = v + .5f; studio(50, 92); clip_set(0, 11, SW, 92);
    for (int j = -18; j <= 18; j++) { int w = sqrtf(1 - j * j / 342.0f) * 84; hline(cx - w, cx + w, cy + j + 4, K); }
    for (int j = -18; j <= 18; j++) { int w = sqrtf(1 - j * j / 342.0f) * 84; hline(cx - w, cx + w, cy + j, isnight ? N(1) : N(4)); if (w > 8) hline(cx - w + 6, cx + w - 6, cy + j, isnight ? N(2) : N(6)); }
    for (int i = 0; i < 24; i++) { float q = a + i * .2618f; px(cx + cosf(q) * 81, cy + sinf(q) * 17, isnight ? Y(5) : N(1)); if (!(i % 6)) line(cx + cosf(q) * 70, cy + sinf(q) * 14.5f, cx + cosf(q) * 78, cy + sinf(q) * 16.4f, 1, isnight ? Y(6) : A(5)); }   // reperes qui tournent avec la voiture
    spr_feux(f[k], cx - f[0]->w / 2, cy - 45, 0, isnight && k < 11, 0); pluie(50, 92); clip_reset();
}
static void spr_plie(const Sprite *s, int cx, int y, float k) { // sprite qui tourne autour de son axe vertical
    int w = s->w * k; for (int i = 0; i < w; i++) { int u = i * s->w / w; for (int j = 0; j < s->h; j++) { int c = s->px[j * s->w + u]; if (c) px(cx - w / 2 + i, y + j, c); } }
    if (w < 10) rect(cx - 4, y + 3, 8, s->h - 6, N(2));        // la tranche
}
static void scene_tape(void) {                                 // cassette, pochette et grand spectre
    static int disque = -2, anim, face; int dq = au_index >= 0 ? tracks[au_index].dir : -1; if (disque == -2) disque = dq; if (dq != disque) { disque = dq; anim = 1; }
    float plie = 1; int saut = 0; if (anim) { int t = anim++; saut = t < 10 ? t / 2 : t < 56 ? 5 : t < 60 ? 60 - t : 0; if (t >= 10 && t < 56) plie = fabsf(cosf((t - 10) * 3.14159f / 46)); if (t == 33) face ^= 1; if (t == 60) au_sfx(2); if (t > 62) anim = 0; }
    rect(0, 11, SW, 81, N(0)); int k7x = cover_ok ? 108 : 64, per = now.ms ? au_pos() / (now.ms / 100 + 1) : 0; char b[32];
    for (int i = 0; i < NB; i++) { int h = band[i] * 74; for (int y = 0; y < h; y += 3) rect(i * 15 + 1, 89 - y, 13, 2, A(2 + y * 4 / 74)); rect(i * 15 + 1, 89 - (int)(peak[i] * 74) / 3 * 3, 13, 1, Y(6)); }
    if (cover_ok) {                                            // boitier de CD
        int x = 28, y = 22; rect(x - 9, y - 4, 64, 58, K); rect(x - 8, y - 3, 62, 56, N(1)); rect(x - 8, y - 3, 6, 56, N(2)); for (int i = 0; i < 12; i++) hline(x - 7, x - 4, y + i * 4, N(0));
        for (int j = 0; j < COVER; j++) memcpy(fb + (y + j) * STRIDE + x, cover_px + j * COVER, COVER);
        for (int i = 0; i < 18; i++) px(x + 46 - i, y + 1 + i, N(7)); for (int i = 0; i < 10; i++) px(x + 46 - i, y + 5 + i, N(6)); frame(x - 1, y - 1, COVER + 2, COVER + 2, K);
    }
    if (plie < 1) { clip_set(0, 11, SW, 92); spr_plie(&spr_cassette, k7x + spr_cassette.w / 2, 17 - saut, plie); clip_reset(); return; }      // elle se retourne
    clip_set(0, 11, SW, 92); spr(&spr_cassette, k7x, 17 - saut); if (saut) { clip_reset(); return; }
    snprintf(b, 24, "%s", now.title); text3(k7x + 11, 17 + 7, b, K); snprintf(b, 21, "%s", now.artist); text3(k7x + 11, 17 + 13, b, R(3)); text3(k7x + 97, 17 + 13, face ? "B" : "A", K); clip_reset();
    for (int s = 0; s < 2; s++) {
        int cx = k7x + (s ? 80 : 31), cy = 17 + 36; float a0 = -roadpos * 1.4f; circle(cx, cy, 5, N(1));
        for (int i = 0; i < 6; i++) { float a = a0 + i * 1.0472f; line(cx + cosf(a) * 6, cy + sinf(a) * 6, cx + cosf(a) * 3.2f, cy + sinf(a) * 3.2f, 2, N(6)); }
        int w = s ? per * 11 / 100 + 1 : 12 - per * 11 / 100; rect(s ? k7x + 69 - w : k7x + 43, 17 + 30, w, 12, T(1)); if (w > 2) rect(s ? k7x + 69 - w : k7x + 43 + w - 1, 17 + 30, 1, 12, T(3));
    }
}

// ---------- poste de conduite ----------
static void cadran(int cx, int cy, int r, int max, int step, float v, int red) {
    circle(cx, cy, r + 1, N(3)); circle(cx, cy, r, K); if (isnight) glow(cx, cy, r, A(1), 9);
    for (int k = 0; k <= max; k += step) { float a = (-225 + k * 270.0f / max) / 57.29578f, c = cosf(a), s = sinf(a); int i = k % (2 * step) ? r - 3 : r - 5; line(cx + c * i, cy + s * i, cx + c * (r - 1), cy + s * (r - 1), 1, k >= red ? R(5) : A(6)); }
    float a = (-225 + (v > max ? max : v) * 270 / max) / 57.29578f; line(cx, cy, cx + cosf(a) * (r - 4), cy + sinf(a) * (r - 4), 2, R(6)); circle(cx, cy, 2, N(2));
}
static int regime(void) {                                      // deduit de la vitesse et d'une boite 5 courante ; sans GPS, l'aiguille suit la musique
    static const float km[5] = {8, 14.5f, 21, 28, 35}; if (gps.state != GPS_FIX) return au_paused ? 0 : 900 + energy * 5200; if (car_kmh < 6) return 850 + (T / 4 & 1) * 30;
    int g = 0; while (g < 4 && car_kmh / km[g] > 2.9f) g++; return car_kmh / km[g] * 1000;
}
static void scene_interieur(float dt) {
    static float rg, br, cap; char b[16]; float tr = regime(); rg += (tr - rg) * (dt * 5 > 1 ? 1 : dt * 5);
    float d = fmodf(car_hdg - cap + 900, 360) - 180; cap = car_hdg; d = dt > 0 ? d / dt * .02f : 0; if (d > .7f) d = .7f; if (d < -.7f) d = -.7f; br += (d - br) * (dt * 4 > 1 ? 1 : dt * 4);   // le volant tourne avec la voiture
    clip_set(0, 11, SW, 46); studio(33, 46); pluie(33, 46); clip_set(0, 11, SW, 92);
    for (int x = 22; x < 226; x++) { float q = (x - 124) / 102.0f; int h = sqrtf(1 - q * q) * 9; rect(x, 42 - h, 1, h + 4, C(3)); px(x, 42 - h, C(6)); if (h > 2) px(x, 43 - h, C(5)); if (abs(x - 124) == 46 || abs(x - 124) == 47) rect(x, 43 - h, 1, h, C(2)); }   // capot
    if (cfg.meteo == 2) for (int s = 0; s < 2; s++) { float a = -2.75f + 1.3f * (.5f - .5f * cosf(T * .055f)); int x = 84 + s * 74; line(x, 42, x + cosf(a) * 40, 42 + sinf(a) * 28, 1, K); }
    short g1[8] = {0, 11, 13, 11, 4, 46, 0, 46}, g2[8] = {239, 11, 227, 11, 236, 46, 239, 46}; poly(g1, 4, N(1)); poly(g2, 4, N(1)); line(13, 11, 4, 46, 1, K); line(227, 11, 236, 46, 1, K);
    rect(122, 11, 2, 2, K); rect(103, 13, 42, 9, K); rect(104, 14, 40, 7, isnight ? N(1) : W(4)); line(108, 20, 116, 14, 1, isnight ? N(3) : W(7)); if (isnight) { px(136, 17, Y(6)); px(139, 17, Y(6)); }          // retroviseur
    for (int x = 0; x < SW; x++) {                             // planche de bord, avec la casquette des compteurs
        float q = (x - 120) / 120.0f, u = (x - 66) / 56.0f; int y = 43 + q * q * 4; if (u > -1 && u < 1) y -= sqrtf(1 - u * u) * 11;
        rect(x, y, 1, 92 - y, N(1)); px(x, y - 1, K); px(x, y, N(4)); px(x, y + 1, N(2)); for (int j = y + 3 + x % 2; j < 92; j += 3) if ((x * 7 + j * 5) % 11 < 3) px(x, j, N(0));
    }
    rect(22, 41, 88, 42, K); rect(24, 40, 84, 1, K); rect(24, 83, 84, 1, N(3)); cadran(45, 62, 19, 8000, 500, rg, 6500); cadran(87, 62, 19, 220, 10, car_kmh, 999);
    text3(34, 77, "X1000", A(4)); sprintf(b, "%d", (int)(car_kmh + .5f)); text3(87 - w3(b) / 2, 74, b, L_HOT);
    int cl = T / 20 & 1 ? cligno : 0; for (int s = 0; s < 2; s++) for (int i = 0; i < 4; i++) rect(s ? 71 - i : 60 + i, 47 - i, 1, 2 * i + 1, cl >> s & 1 ? G(6) : N(1)); if (isnight) rect(64, 79, 4, 2, B(6));
    for (int s = 0; s < 2; s++) { int x = 130 + s * 30; rect(x, 48, 27, 11, K); for (int j = 0; j < 4; j++) hline(x + 1, x + 25, 49 + j * 3, N(3)); rect(x + 12, 48, 2, 11, N(2)); }                        // aerateurs
    ScePspDateTime t; heure(&t); sprintf(b, "%02d:%02d", t.hour, t.minute); rect(192, 49, 25, 9, K); text3(195, 51, b, A(6));
    rect(128, 62, 91, 19, K); rect(129, 63, 89, 17, N(2)); rect(131, 65, 85, 9, L_BG); text8_fit(132, 66, 83, ntracks ? now.title : "PROBE 16V", L_HOT, T); for (int i = 0; i < 8; i++) rect(131 + i * 11, 76, 8, 3, i == 0 && !au_paused ? A(5) : N(4));
    rect(128, 84, 91, 8, K); for (int i = 0; i < 3; i++) { int x = 143 + i * 30; circle(x, 90, 6, N(3)); circle(x, 90, 4, N(1)); line(x, 90, x + i * 2 - 2, 86, 1, N(6)); }                                  // ventilation
    for (int i = 0; i <= 64; i++) { float a = 3.14159f + i * 3.14159f / 64; circle(66 + cosf(a) * 60, 104 + sinf(a) * 60, 3, K); }
    for (int i = 0; i <= 64; i++) { float a = 3.14159f + i * 3.14159f / 64; circle(66 + cosf(a) * 60, 104 + sinf(a) * 60, 2, N(3)); }
    for (int i = 0; i <= 64; i++) { float a = 3.14159f + i * 3.14159f / 64; px(66 + cosf(a) * 61, 104 + sinf(a) * 61, N(5)); }
    for (int s = 0; s < 2; s++) { float a = (s ? -.16f : 3.30f) + br; line(66, 100, 66 + cosf(a) * 58, 104 + sinf(a) * 58, 7, K); line(66, 100, 66 + cosf(a) * 57, 104 + sinf(a) * 57, 5, N(2)); line(66, 98, 66 + cosf(a) * 56, 102 + sinf(a) * 56, 1, N(4)); }            // branches
    circle(66, 104, 19, K); circle(66, 104, 18, N(3)); circle(66, 105, 16, N(2)); clip_reset();
}
static void scr_ecran(float dt) {                               // ecran de veille : la Probe roule de nuit sous une grande horloge
    static const Sprite *fr[3] = {&spr_coten_0, &spr_coten_1, &spr_coten_2}; static const char *mo[12] = {"JANVIER", "FEVRIER", "MARS", "AVRIL", "MAI", "JUIN", "JUILLET", "AOUT", "SEPTEMBRE", "OCTOBRE", "NOVEMBRE", "DECEMBRE"};
    static const unsigned char bay[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}}; static float av; av += dt * 60; if (av > 96000) av -= 96000; char b[64]; ScePspDateTime d; heure(&d);
    rect(0, 0, SW, SH, K); for (int i = 0; i < 44; i++) { unsigned int q = (i + 1) * 2654435761u; q ^= q >> 13; px((q % 240 + (int)(av * .04f)) % 240, (q >> 9) % 74, (q >> 20) % 7 == 0 && T / 24 % 5 == i % 5 ? N(7) : i % 3 ? N(3) : N(5)); }
    for (int x = 0; x < SW; x++) { float p = x - av * .12f, r = x - av * .3f; int h = 30 + sinf(p * .021f) * 9 + sinf(p * .047f) * 4, k = 17 + sinf(r * .034f) * 6 + sinf(r * .083f) * 2; rect(x, 124 - h, 1, h - k, N(0)); rect(x, 124 - k, 1, k, N(1)); }   // collines
    for (int i = 0; i < 3; i++) { int x = (int)(i * 110 + av * 2.2f) % 330 - 20; rect(x, 102, 3, 18, N(5)); rect(x, 105, 3, 3, R(6)); }                  // balises du bas-cote
    rect(0, 124, SW, 12, K); hline(0, SW - 1, 124, N(2));
    int y = 127 - spr_coten_0.h, lx = 32 + PHARE_COTE0X, ly = y + PHARE_COTE0Y; glow(200, y + 36, 14, R(5), 7); spr(fr[(int)(av * .5f) % 3], 32, y);
    for (int x = 0; x < lx; x++) { int s = lx - x; for (int j = ly - 1 - s / 9; j < ly + 2 + s * 5 / 9 && j < 126; j++) if (2 + x * 8 / lx > bay[j & 3][x & 3]) px(x, j, Y(6)); } glow(lx, ly, 7, Y(7), 7);
    sprintf(b, "%02d:%02d", d.hour, d.minute); seg7(58, 7, 23, 38, 4, b, L_HOT, 0); sprintf(b, "%d %s", d.day, mo[(d.month + 11) % 12]); text3(120 - w3(b) / 2, 50, b, L_ON);
    if (ntracks && !au_paused) { snprintf(b, 58, "%s", now.title); text3(120 - w3(b) / 2, 129, b, N(5)); }
}

// ---------- paroles ----------
static int coupe(const char *s, char o[4][31], int max) {      // lignes de `max` lettres au plus, coupees entre deux mots
    int n = 0; while (*s && n < 4) { while (*s == ' ') s++; int l = strlen(s), k = l; if (l > max) { k = max; while (k > 0 && s[k] != ' ') k--; if (!k) k = max; } if (!l) break; memcpy(o[n], s, k); o[n++][k] = 0; s += k; } return n;
}
static void paroles(int bas) {                                 // bas : ordonnee du bandeau
    char l[4][31], b[64]; int pos = au_pos(), i = lrc_at(pos), n = coupe(lrc_txt(i), l, 29);
    if (cfg.paroles == 1 || bas > 80) {                                    // bandeau au bas du decor : une ligne a la fois
        if (!n) return; int d = lrc_ms(i + 1) - lrc_ms(i), k; if (d > 9000) d = 9000; if (d < 1) d = 1; k = (long long)(pos - lrc_ms(i)) * n / d; if (k >= n) k = n - 1; if (k < 0) k = 0;
        rect(0, bas, SW, 12, K); hline(0, SW - 1, bas, A(3)); text8(120 - w8(l[k]) / 2, bas + 2, l[k], N(7)); return;
    }
    rect(0, 11, SW, 81, N(0)); for (int q = 0; q < NB; q++) { int h = band[q] * 60; for (int y = 0; y < h; y += 3) rect(q * 15 + 1, 89 - y, 13, 2, N(1)); }
    snprintf(b, 58, "%s", lrc_txt(i - 1)); text3(120 - w3(b) / 2, 17, b, N(3)); int y = 46 - n * 5; for (int k = 0; k < n; k++) text8s(120 - w8(l[k]) / 2, y + k * 10, l[k], Y(7), K);
    for (int k = 1; k < 3; k++) { snprintf(b, 58, "%s", lrc_txt(i + k)); text3(120 - w3(b) / 2, 66 + k * 8, b, k == 1 ? N(5) : N(3)); }
}

// ---------- visualiseurs plein ecran ----------
static void v_oscillo(void) {                                  // trace calee sur le passage par zero, avec la remanence d'un vieux tube
    static unsigned char h[6][SW]; static int q; static float ga = 1; short s[1024]; int i = 1, max = 400; memcpy(s, au_vis, sizeof s);
    while (i < 256 && !(s[i * 2 - 2] + s[i * 2 - 1] < 0 && s[i * 2] + s[i * 2 + 1] >= 0)) i++;
    if (i == 256) i = 0;
    for (int k = 0; k < 512; k++) { int v = abs(s[k * 2] + s[k * 2 + 1]) / 2; if (v > max) max = v; }
    float g = 1.0f / (max > 5000 ? max : 5000); ga = ga > g ? g : ga + (g - ga) * .03f;                                    // un morceau faible remplit aussi l'ecran
    if (T & 1) { q = (q + 1) % 6; for (int x = 0; x < SW; x++) { int v = 68 - (s[(i + x) * 2] + s[(i + x) * 2 + 1]) / 2 * ga * 54; h[q][x] = v < 4 ? 4 : v > 131 ? 131 : v; } }
    rect(0, 0, SW, SH, L_BG); for (int x = 0; x < SW; x += 20) for (int y = 0; y < SH; y += 4) px(x, y, A(1));
    for (int y = 8; y < SH; y += 20) for (int x = 0; x < SW; x += 4) px(x, y, A(1));
    for (int x = 0; x < SW; x += 4) rect(x, 67, 1, 3, A(1));
    for (int y = 0; y < SH; y += 4) rect(119, y, 3, 1, A(1));
    static const unsigned char co[6] = {1, 1, 2, 3, 4, 7};
    for (int k = 0; k < 6; k++) { unsigned char *l = h[(q + 1 + k) % 6]; for (int x = 0; x < SW; x++) { int y0 = l[x ? x - 1 : 0], y1 = l[x]; if (y0 > y1) { int t = y0; y0 = y1; y1 = t; } rect(x, y0, 1, y1 - y0 + (k == 5 ? 2 : 1), A(co[k])); } }
}
static void v_plasma(void) {                                   // couleur des cadrans ; les basses accelerent et eclaircissent
    static signed char sn[256]; static unsigned char ds[68][120]; static float t; static const unsigned char bay[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    if (!sn[64]) { for (int i = 0; i < 256; i++) sn[i] = sinf(i * 6.2831853f / 256) * 120; for (int y = 0; y < 68; y++) for (int x = 0; x < 120; x++) ds[y][x] = sqrtf((x - 60) * (x - 60) + (y - 34) * (y - 34) * 2.2f) * 2.6f; }
    t += .35f + energy * 1.6f; if (t > 25600) t -= 25600;
    int a = t, b = t * .62f, c = t * 1.31f, e = 440 + energy * 260;
    for (int y = 0; y < 68; y++) {
        unsigned char *l = fb + y * 2 * STRIDE; int sy = sn[(y * 7 + b) & 255], oy = sn[(y * 5 - a) & 255] / 3;
        for (int x = 0; x < 120; x++, l += 2) { int v = (sn[(x * 4 + oy + a) & 255] + sy + sn[(x * 3 + y * 4 + c) & 255] + sn[(ds[y][x] * 2 - a) & 255] + e) / 7, k = (v + bay[y & 3][x & 3]) >> 4; k = k < 0 ? 0 : k > 7 ? 7 : k; l[0] = l[1] = l[STRIDE] = l[STRIDE + 1] = A(k); }
    }
}
static void v_barres(void) {
    rect(0, 0, SW, SH, K);
    for (int q = 0; q < NB; q++) { int n = band[q] * 26 + .5f, p = peak[q] * 26; for (int k = 0; k < 26; k++) rect(q * 15 + 1, 130 - k * 5, 13, 4, k < n ? k < 15 ? G(5) : k < 21 ? Y(6) : R(5) : N(0)); if (p > 0) rect(q * 15 + 1, 130 - (p > 25 ? 25 : p) * 5, 13, 4, N(7)); }
}
static int plein;                                              // l'image occupe tout l'ecran
static void scene_visu(int touche, int eqt) {
    static int gen, vu_t, mt; if (gen != au_gen || T - vu_t > 2 || touche) { gen = au_gen; mt = 240; }
    vu_t = T; plein = 1;
    if (cfg.scene == 5) v_oscillo(); else if (cfg.scene == 6) v_plasma(); else v_barres();
    if (mt > 0 || au_paused) {                                 // titre : quelques secondes, puis il s'efface
        char b[64], c[16]; if (mt > 0) mt--;
        rect(0, SH - 21, SW, 21, K); hline(0, SW - 1, SH - 21, A(3)); mmss(c, au_pos()); text8(SW - 4 - w8(c), SH - 18, c, Y(6));
        text8_fit(4, SH - 18, 226 - w8(c), ntracks ? now.title : "Pas de musique", N(7), 240 - mt); snprintf(b, 40, "%s", now.artist); text3(4, SH - 7, b, B(6));
        snprintf(b, sizeof b, "%s%s%s", au_paused ? "PAUSE  " : "", cfg.shuffle ? "ALEA  " : "", eqt > 0 ? eq_names[cfg.eq] : cfg.repeat == 2 ? "REP 1" : cfg.repeat ? "REP" : ""); text3(SW - 4 - w3(b), SH - 7, b, A(6));
    } else if (cfg.paroles && lrc_n) paroles(SH - 12);
}

// ---------- barre du haut ----------
static void topbar(void) {
    static const char *tabs[NSCREEN] = {"K7", "DISQUES", "CARTE", "BORD", "REGLAGES"};
    char b[16]; int x = 2;
    rect(0, 0, SW, 11, N(0)); hline(0, SW - 1, 10, K);
    for (int i = 0; i < NSCREEN; i++) {
        int w = w3(tabs[i]) + 6;
        if (i == scr) { rect(x, 1, w, 9, A(2)); hline(x, x + w - 1, 1, A(4)); }
        text3(x + 3, 3, tabs[i], i == scr ? N(7) : N(4)); x += w + 1;
    }
    ScePspDateTime d; heure(&d);
    sprintf(b, "%02d:%02d", d.hour, d.minute); text3(SW - 21, 3, b, Y(6));
    int bat = scePowerIsBatteryExist() ? scePowerGetBatteryLifePercent() : 0;
    if (bat < 0) bat = 0;
    x = SW - 38; if (scePowerIsBatteryExist()) { sprintf(b, "%d%%", bat > 100 ? 100 : bat); text3(x - 2 - w3(b), 3, b, bat < 20 ? R(6) : N(6)); }
    int cl = bat_bas && T / 15 & 1; frame(x, 2, 12, 7, cl ? R(6) : N(5)); rect(x + 12, 4, 1, 3, cl ? R(6) : N(5)); rect(x + 2, 4, bat * 8 / 100, 3, bat < 20 ? R(5) : G(5));
    if (scePowerIsPowerOnline()) { line(x + 7, 2, x + 4, 5, 1, Y(7)); line(x + 4, 5, x + 7, 5, 1, Y(7)); line(x + 7, 5, x + 4, 8, 1, Y(7)); }
    int c = gps.state == GPS_FIX ? G(5) : gps.state == GPS_SEARCH || gps.state == GPS_INIT ? (T / 20 & 1 ? Y(5) : N(2)) : gps.state == GPS_OFF ? N(2) : R(5);
    text3(SW - 72, 3, "GPS", c);
    if (eco_on) { rect(SW - 91, 2, 16, 7, G(2)); text3(SW - 89, 3, "ECO", G(6)); }
}

static int grand, gros_ici;                                     // gros affichage voulu ; dessine sur cette image
static int prop_ici;                                            // une proposition est a l'ecran (X oui, O non)
static void toast(void) {
    if (toast_t <= 0) return;
    int k = toast_t > 225 ? 240 - toast_t : toast_t < 15 ? toast_t : 15, y = SH - k * 24 / 15; if ((gros_ici && scr == S_K7) || (ui_apercu && scr == S_MAP)) y = k * 24 / 15 - 12; else if (gros_ici && scr == S_MAP) y = 78;      // jamais sur la manoeuvre ni sur l'apercu
    toast_t--; if (aide_ici) y -= 29;                            // au-dessus de l'aide des touches
    if (prop_ici) y += y < 60 ? 25 : -25;                       // et d'une proposition
    panel(20, y, 200, 23, N(1)); rect(22, y + 2, 4, 19, A(5)); spr_tint(&spr_ic_cd, 30, y + 6, N(7), B(5), 0, 1);
    text8_fit(46, y + 4, 168, t1, N(7), 240 - toast_t);
    char b[44]; snprintf(b, sizeof b, "%s", t2); b[42] = 0; text3(46, y + 14, b, B(6));
}

// ---------- autoradio : trois facades ----------
static void coeur(int x, int y, int c) { static const unsigned char m[6] = {0x36, 0x7f, 0x7f, 0x3e, 0x1c, 0x08}; for (int j = 0; j < 6; j++) for (int i = 0; i < 7; i++) if (m[j] >> i & 1) px(x + i, y + j, c); }
static int favori(void) { return au_index >= 0 && tracks[au_index].fav; }
static void artiste(int x, int y, int n, int c) { char b[64]; snprintf(b, n, "%s", now.artist[0] ? now.artist : "ARTISTE INCONNU"); text3(x, y, b, c); }
static int vide(int x, int y, int c1, int c2) { if (ntracks) return 0; text8(x, y, "PAS DE MUSIQUE", c1); text3(x, y + 12, "COPIE DES MP3 SUR LA CARTE", c2); return 1; }
static void facade_ford(int eqt) {                             // afficheur fluorescent d'origine
    char b[48]; rect(0, 92, SW, 44, N(1)); hline(0, SW - 1, 92, K); hline(0, SW - 1, 93, N(3));
    rect(3, 95, 234, 39, K); rect(4, 96, 232, 37, L_BG); if (vide(12, 100, L_HOT, L_ON)) return;
    text8_fit(8, 99, 142, now.title, L_HOT, T); artiste(8, 109, favori() ? 34 : 36, L_ON); if (favori()) coeur(142, 108, L_HOT);
    int pos = au_pos(), w = now.ms ? (long long)pos * 142 / now.ms : 0;
    rect(8, 117, 142, 3, L_OFF); rect(8, 117, w, 3, L_ON); rect(8 + w - 1, 116, 3, 5, L_HOT);
    spr_tint(au_paused ? &spr_ic_pause : &spr_ic_play, 8, 122, au_paused && T / 25 & 1 ? L_DIM : L_HOT, L_ON, 0, 1);
    if (eqt > 0) { sprintf(b, "SON %s", eq_names[cfg.eq]); text8(23, 124, b, L_HOT); }
    else {
        sprintf(b, "%s %dK", now.fmt, now.kbps); text3(23, 122, b, L_ON);
        text3(23, 128, eq_names[cfg.eq], cfg.eq ? L_HOT : L_DIM);
        text3(66, 122, "ALEA", cfg.shuffle ? L_HOT : L_OFF);
        text3(66, 128, cfg.repeat == 2 ? "REP 1" : "REP", cfg.repeat ? L_HOT : L_OFF);
        mmss(b, pos); int tw = 0; for (char *p = b; *p; p++) tw += *p == ':' ? 5 : 9;
        seg7(151 - tw, 122, 7, 10, 2, b, L_HOT, L_OFF);
    }
    for (int i = 0; i < NB; i++) {
        int n = band[i] * 12 + .5f, pk = peak[i] * 12;
        for (int j = 0; j < 12; j++) rect(156 + i * 5, 127 - j * 2 - 3, 4, 1, j < n ? (j > 8 ? L_HOT : L_ON) : j == pk && pk > 0 ? L_HOT : L_OFF);
    }
    int q, n; q = au_qpos(&n); if (n) { sprintf(b, "PISTE %d/%d", q + 1, n); text3(156, 127, b, L_ON); }
}
static void facade_alu(int eqt) {                              // alu brosse, gros bouton et vumetre a aiguille
    static float vu; char b[48]; for (int y = 92; y < SH; y++) hline(0, SW - 1, y, y & 1 ? CH(3) : N(5)); hline(0, SW - 1, 92, K); hline(0, SW - 1, 93, CH(7)); hline(0, SW - 1, SH - 1, CH(1));
    int pos = au_pos(); float a = -2.3f + (now.ms ? (float)pos / now.ms : 0) * 4.6f;                        // le bouton tourne avec le morceau
    for (int i = 0; i <= 10; i++) { float q = -2.3f + i * .46f; px(21 + sinf(q) * 18, 115 - cosf(q) * 18, q <= a ? R(5) : CH(1)); }
    circle(21, 115, 15, K); circle(21, 115, 14, CH(1)); circle(21, 115, 12, CH(3)); circle(20, 114, 10, CH(6)); circle(21, 115, 8, CH(3)); line(21 + sinf(a) * 6, 115 - cosf(a) * 6, 21 + sinf(a) * 12, 115 - cosf(a) * 12, 2, R(5));
    rect(43, 96, 138, 26, K); rect(44, 97, 136, 24, L_BG); hline(43, 180, 122, CH(7)); if (vide(48, 101, L_HOT, L_ON)) return;
    if (eqt > 0) { sprintf(b, "SON %s", eq_names[cfg.eq]); text8(48, 100, b, L_HOT); } else text8_fit(48, 100, 128, now.title, L_HOT, T);
    mmss(b, pos); int tw = w3(b); text3(176 - tw, 112, b, L_HOT); artiste(48, 112, (126 - tw) / 4, L_ON);
    const char *l[4] = {au_paused ? "PAUSE" : "LECTURE", "ALEA", cfg.repeat == 2 ? "REP 1" : "REP", "FAVORI"}; int on[4] = {!au_paused, cfg.shuffle, cfg.repeat, favori()};
    for (int i = 0; i < 4; i++) { int x = 43 + i * 35; rect(x, 125, 33, 9, K); rect(x + 1, 125, 31, 8, on[i] ? CH(1) : CH(2)); hline(x + 1, x + 31, 125, CH(7)); text3(x + 17 - w3(l[i]) / 2, 127, l[i], on[i] ? L_HOT : N(1)); }
    vu += (energy * 1.25f - vu) * .3f; if (vu > 1) vu = 1; rect(185, 96, 52, 37, K); rect(186, 97, 50, 35, isnight ? Y(4) : Y(7)); clip_set(186, 97, 236, 132);
    for (int i = 0; i <= 8; i++) { float q = -.8f + i * .2f; line(211 + sinf(q) * 27, 133 - cosf(q) * 27, 211 + sinf(q) * 31, 133 - cosf(q) * 31, 1, i > 5 ? R(4) : K); }
    text3(207, 113, "VU", N(2)); float q = -.8f + vu * 1.6f; line(211, 133, 211 + sinf(q) * 29, 133 - cosf(q) * 29, 1, K); circle(211, 133, 5, N(1)); clip_reset();
}
static void facade_neon(int eqt) {                             // autoradio de tuning : grand spectre en miroir
    char b[48]; rect(0, 92, SW, 44, K); hline(0, SW - 1, 92, A(2)); hline(0, SW - 1, 94, A(4)); if (vide(8, 100, A(6), A(4))) return;
    for (int i = 0; i < 32; i++) {
        int k = i < 16 ? 15 - i : i - 16, n = band[k] * 10 + .5f, pk = peak[k] * 10, x = 8 + i * 7;
        for (int j = 0; j < 10; j++) rect(x, 130 - j * 2, 6, 1, j < n ? j > 7 ? R(6) : j > 4 ? Y(5) : A(5) : j == pk && pk ? A(7) : N(0));
    }
    int pos = au_pos(); mmss(b, pos); int tw = 0; for (char *p = b; *p; p++) tw += *p == ':' ? 5 : 9; seg7(233 - tw, 97, 7, 11, 2, b, A(6), N(0));
    if (eqt > 0) { sprintf(b, "SON %s", eq_names[cfg.eq]); text8(8, 97, b, Y(7)); } else text8_fit(8, 97, 216 - tw, now.title, N(7), T);
    artiste(8, 106, 28, A(5)); int x = 124; if (favori()) coeur(x, 105, R(6)); x += 11; if (cfg.shuffle) { text3(x, 106, "ALEA", Y(5)); } x += 20; if (au_paused) { if (T / 25 & 1) text3(x, 106, "PAUSE", R(6)); } else if (cfg.repeat) text3(x, 106, cfg.repeat == 2 ? "REP 1" : "REP", Y(5));
    hline(8, 231, 133, N(1)); if (now.ms) { int w = (long long)pos * 223 / now.ms; hline(8, 8 + w, 133, A(6)); rect(8 + w - 1, 132, 3, 3, N(7)); }
}
static int guide_gros(int y, int loin);
static void gros_k7(int eqt) {                                  // titre, vitesse et manoeuvre, lisibles d'un coup d'oeil
    char l[4][31], b[64]; gros_ici = 1; rect(0, 11, SW, SH - 11, N(0)); if (vide(20, 30, N(7), N(5))) return;
    int n = coupe(now.title, l, 14), p = n > 2 ? T / 200 % 2 * 2 : 0; for (int k = 0; k < 2 && p + k < n; k++) text_big(6, (n == 1 ? 23 : 15) + k * 18, l[p + k], 2, N(7));
    if (favori()) coeur(231, 14, R(6));
    if (eqt > 0) snprintf(b, sizeof b, "SON %s", eq_names[cfg.eq]); else snprintf(b, sizeof b, "%.60s", now.artist);
    text8_fit(6, 53, 228, b, eqt > 0 ? Y(6) : B(6), T);
    rect(6, 65, 228, 4, N(2)); if (now.ms > 0) { int w = (long long)au_pos() * 228 / now.ms; rect(6, 65, w > 228 ? 228 : w, 4, A(5)); }
    if (guide_gros(74, 0)) return;
    if (gps.state == GPS_FIX) { sprintf(b, "%3d", (int)(car_kmh + .5f)); seg7(6, 78, 24, 50, 5, b, limit && car_kmh > limit + 3 ? R(6) : L_HOT, N(1)); text8(94, 120, "KM/H", N(5)); }
    else { ScePspDateTime d; heure(&d); sprintf(b, "%02d:%02d", d.hour, d.minute); seg7(6, 78, 22, 50, 5, b, L_HOT, N(1)); }
    mmss(b, au_pos()); text_big(SW - 6 - w8(b) * 2, 82, b, 2, Y(6)); spr_tint(au_paused ? &spr_ic_pause : &spr_ic_play, 212, 106, au_paused ? Y(6) : G(6), N(4), 0, 2);
    if (cfg.shuffle) text8(140, 108, "ALEA", A(6));
    if (cfg.repeat) text8(140, 120, cfg.repeat == 2 ? "REP 1" : "REP", A(6));
}
static void scr_k7(int hit, int held, float dt) {
    static int hold, dirn, eqt; char b[48];
    int lr = held & (B_LEFT | B_RIGHT);
    if (lr) {                                                  // appui court : piste ; long : avance rapide
        dirn = lr & B_RIGHT ? 1 : -1; hold++;
        if (hold > 30 && hold % 12 == 0) au_seek(au_pos() + dirn * 8000);
    } else { if (hold > 0 && hold <= 30) au_next(dirn); hold = 0; }
    if (hit & B_X) au_toggle();
    if (hit & B_SQ) { cfg.shuffle ^= 1; au_reshuffle(); }
    if (hit & B_TRI) cfg.repeat = (cfg.repeat + 1) % 3;
    if (hit & B_O && au_index >= 0) { lib_fav(au_index); ui_toast(now.title, tracks[au_index].fav ? "AJOUTE AUX FAVORIS" : "RETIRE DES FAVORIS"); }
    if (hit & B_UP) { au_set_eq(cfg.eq + 1); eqt = 90; }
    if (hit & B_DOWN) { au_set_eq(cfg.eq - 1); eqt = 90; }

    if (hit & B_SEL) cfg.scene = (cfg.scene + 1) % NSCENE;
    advance(dt);
    static int arret, vu_t; if (T - vu_t > 2) arret = 0; vu_t = T;
    arret = hit || (!au_paused && !(gps.state == GPS_FIX && car_kmh < 2)) ? 0 : arret + 1;    // a l'arret ou en pause depuis 30 s : le plateau tourne
    if (grand) { gros_k7(eqt); if (eqt > 0) eqt--; return; }
    if (cfg.scene > 4) { scene_visu(hit || held, eqt); if (eqt > 0) eqt--; return; }
    if (cfg.paroles == 2 && lrc_n) paroles(80); else if (cfg.scene == 4) scene_interieur(dt); else if (cfg.scene == 3 || (cfg.scene < 2 && arret > 1800)) scene_plateau(); else if (cfg.scene == 0) scene_dos(); else if (cfg.scene == 1) scene_profil(); else scene_tape();
    if (cfg.paroles == 1 && lrc_n) paroles(80);
    if (cfg.facade == 1) facade_alu(eqt); else if (cfg.facade == 2) facade_neon(eqt); else facade_ford(eqt);
    if (eqt > 0) eqt--;
}

// ---------- listes ----------
static void list_bar(int y, int h, int sel) { if (sel) { rect(0, y, SW - 6, h, A(3)); hline(0, SW - 7, y, A(5)); hline(0, SW - 7, y + h - 1, A(1)); } }
static void scrollbar(int y, int h, int n, int rows, int top) {
    rect(SW - 4, y, 3, h, N(0));
    if (n > rows) { int s = h * rows / n; if (s < 6) s = 6; rect(SW - 4, y + (h - s) * top / (n - rows), 3, s, B(5)); }
}
static void grid_bg(void) {                                    // plastique noir graine
    rect(0, 11, SW, SH - 11, N(0));
    for (int y = 11; y < SH; y += 2) for (int x = (y * 5) % 7; x < SW; x += 7) px(x, y, (x * 3 + y) & 4 ? N(1) : K);
}
static void move(int *cur, int *top, int n, int rows, int rep) {
    if (n < 1) { *cur = *top = 0; return; }
    if (rep & B_UP) *cur = *cur > 0 ? *cur - 1 : n - 1;
    if (rep & B_DOWN) *cur = *cur < n - 1 ? *cur + 1 : 0;
    if (rep & B_LEFT) *cur -= rows;
    if (rep & B_RIGHT) *cur += rows;
    if (*cur >= n) *cur = n - 1;
    if (*cur < 0) *cur = 0;
    if (*cur < *top) *top = *cur;
    if (*cur >= *top + rows) *top = *cur - rows + 1;
}
static void header(const char *a, const char *b) {
    rect(0, 11, SW, 13, N(1)); hline(0, SW - 1, 11, N(2)); hline(0, SW - 1, 23, A(3)); text8s(4, 13, a, N(7), K); text3(SW - 4 - w3(b), 15, b, B(6));
}

// ---------- clavier partage par la recherche d'adresse et celle de musique ----------
typedef struct { char q[24]; int kx, ky, focus, cur, top, n; } Kb;   // n = -1 : le texte vient de changer
static const char *kbkeys[6] = {"ABCDEFG", "HIJKLMN", "OPQRSTU", "VWXYZ'-", "0123456", "789 _<>"};
static int kb_input(Kb *k, int hit, int rep) {                  // 0 : quitter
    int l = strlen(k->q), ch = 0;
    if (hit & B_TRI) k->focus = !k->focus && k->n > 0;
    if (hit & B_O) { if (!k->focus) return 0; k->focus = 0; }
    else if (!k->focus) {
        if (rep & B_LEFT) k->kx = (k->kx + 6) % 7;
        if (rep & B_RIGHT) k->kx = (k->kx + 1) % 7;
        if (rep & B_UP) k->ky = (k->ky + 5) % 6;
        if (rep & B_DOWN) k->ky = (k->ky + 1) % 6;
        if (hit & B_X) ch = kbkeys[k->ky][k->kx];
        if (rep & B_SQ || ch == '<') { if (l) { k->q[--l] = 0; k->n = -1; } }
        else if (ch == '>') { if (k->n > 0) k->focus = 1; }
        else if (ch && l < 22) { k->q[l++] = ch == '_' ? ' ' : ch; k->q[l] = 0; k->n = -1; }
    }
    return 1;
}
static void kb_draw(const Kb *k, const char *title, const char *go, const char *vide) {
    int l = strlen(k->q); grid_bg(); header(title, k->focus ? go : "CARRE EFFACER  TRIANGLE LISTE");
    rect(3, 27, 84, 12, K); frame(3, 27, 84, 12, k->focus ? N(3) : A(5)); text8(6, 29, l > 9 ? k->q + l - 9 : k->q, Y(6));
    if (!k->focus && T / 16 & 1) rect(6 + (l > 9 ? 9 : l) * 8, 35, 7, 2, Y(6));
    for (int y = 0; y < 6; y++) for (int x = 0; x < 7; x++) {
        int sx = 3 + x * 12, sy = 43 + y * 15, on = !k->focus && x == k->kx && y == k->ky; char c[2] = {kbkeys[y][x], 0};
        rect(sx, sy, 11, 13, on ? A(5) : N(2)); hline(sx, sx + 10, sy, on ? A(7) : N(3)); hline(sx, sx + 10, sy + 12, K);
        text8(sx + 2, sy + 3, c, on ? N(7) : N(6));
    }
    if (!k->n) text3(94, 30, l ? "AUCUN RESULTAT" : vide, N(4));
    scrollbar(26, 108, k->n, 9, k->top);
}

static int disc_find;                                           // recherche de musique ouverte
static void scr_find(int hit, int rep) {
    static Kb k = {"", 0, 0, 0, 0, 0, -1}; static int res[300], done; int foc = k.focus;
    if (!kb_input(&k, hit, rep)) { disc_find = 0; return; }
    if (done != lib_done) { done = lib_done; k.n = -1; }       // les titres viennent de finir de se charger
    if (k.n < 0) { k.cur = k.top = 0; k.n = lib_find(k.q, res, 300); if (!k.n) k.focus = 0; }
    if (k.focus && foc) {
        move(&k.cur, &k.top, k.n, 9, rep);
        if (hit & B_X && k.n) { lib_queue("", -1); au_queue_list(res, k.n); au_play(res[k.cur], 0); k.focus = disc_find = 0; scr = S_K7; return; }   // les resultats deviennent la liste en cours
        if (hit & B_SQ && k.n) lib_fav(res[k.cur]);
    }
    kb_draw(&k, "CHERCHER", "X LIRE  CARRE FAVORI  O RETOUR", "TITRE, ARTISTE OU ALBUM");
    for (int i = 0; i < 9 && k.top + i < k.n; i++) {
        int y = 26 + i * 12, t = res[k.top + i], on = k.focus && k.top + i == k.cur; char b[130]; lib_label(t, b, sizeof b); if (on) rect(90, y, 145, 11, A(3));
        b[tracks[t].fav ? 33 : 35] = 0; text3(93, y + 3, b, on ? N(7) : t == au_index ? Y(6) : N(5)); if (tracks[t].fav) coeur(228, y + 2, R(6));
    }
    if (!lib_done) text3(94, 128, "LECTURE DES TITRES EN COURS...", T / 20 & 1 ? Y(5) : N(3));
}

// lignes du premier niveau : tout lire, favoris, listes M3U, puis un dossier par disque
enum { NFIXE = 5 };                                              // tout, favoris, plus ecoutes, mix, mes meilleurs
static void etoile(int x, int y, int c) { static const unsigned char m[5] = {0x04, 0x1f, 0x0e, 0x0e, 0x11}; for (int j = 0; j < 5; j++) for (int i = 0; i < 5; i++) if (m[j] >> (4 - i) & 1) px(x + i, y + j, c); }
static void etoiles(int x, int y, int n, int vide) { for (int i = 0; i < 5; i++) if (i < n || vide) etoile(x + i * 6, y, i < n ? Y(6) : N(2)); }
static void cle(int src, char *b) {                             // nom de la file d'attente, voir lib_queue
    if (src >= NFIXE && src < NFIXE + nlists) snprintf(b, 256, "L%s", lists[src - NFIXE]); else strcpy(b, src == 1 ? "F" : src == 2 ? "P" : src == 3 ? "M" : src == 4 ? "B" : "D");
}
static int initiale(const char *s) {                           // premiere lettre sans accent ; '#' pour un chiffre
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        int c = *p; if (c == 0xc3 && p[1]) c = *++p + 0x40;     // UTF-8 latin
        if (c >= 0xe0) c -= 0x20;
        if (c >= 0xc0 && c <= 0xdd) c = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUY"[c - 0xc0];
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c >= 'A' && c <= 'Z') return c;
        if (c >= '0' && c <= '9') return '#';
    }
    return '#';
}
static void scr_disc(int hit, int rep) {
    static int lvl, cur[2], top[2], src, *lst, nl, rt = -1, rms, opt, ocur; char b[260], c[32]; const int rows = 9;
    if (disc_find) { scr_find(hit, rep); return; }
    if (opt && !(lvl && nl)) opt = 0;
    int ohit = 0, orep = 0; if (opt) { ohit = hit; orep = rep; hit = rep = 0; }
    grid_bg();
    if (!ntracks) { header("DISQUES", ""); text8(20, 60, "Aucun morceau trouv\xe9", N(6)); text3(20, 74, "COPIE DES MP3, FLAC OU WAV SUR LA CARTE MEMOIRE", N(4)); return; }
    if (!lst && !(lst = malloc((ntracks + 50) * sizeof *lst))) return;
    int fix = NFIXE + nlists, auj = jr_now(), n = lvl ? nl : fix + ndirs, go = -1; static int lettre, lettre_t;
    if (!lvl && rep & (B_LEFT | B_RIGHT) && ndirs) {             // gauche / droite : lettre precedente ou suivante parmi les disques
        int k = cur[0], d = rep & B_RIGHT ? 1 : -1;
        if (k < fix) k = d > 0 ? fix : fix + ndirs - 1, lib_name(dirs[k - fix].path, b, 120);
        else {
            lib_name(dirs[k - fix].path, b, 120); int l = initiale(b);
            if (d > 0) { while (k + 1 < fix + ndirs) { lib_name(dirs[++k - fix].path, b, 120); if (initiale(b) != l) break; } }
            else {
                while (k > fix) { lib_name(dirs[k - 1 - fix].path, b, 120); if (initiale(b) != l) break; k--; }      // debut du groupe
                if (k == cur[0] && k > fix) { lib_name(dirs[--k - fix].path, b, 120); l = initiale(b); while (k > fix) { lib_name(dirs[k - 1 - fix].path, b, 120); if (initiale(b) != l) break; k--; } }
            }
        }
        cur[0] = k; lib_name(dirs[k - fix].path, b, 120); lettre = initiale(b); lettre_t = 50;
        rep &= ~(B_LEFT | B_RIGHT); if (top[0] > k) top[0] = k; if (k >= top[0] + rows) top[0] = k - rows + 1;
    }
    move(&cur[lvl], &top[lvl], n, rows, rep);
    if (hit & B_TRI) { disc_find = 1; return; }
    if (hit & B_X && lvl) go = cur[1];
    else if (hit & B_O && lvl) { lvl = 0; n = fix + ndirs; }
    else if (hit & B_SQ && lvl && nl) { opt = 1; ocur = 0; }
    else if (hit & (B_X | B_SQ) && !lvl) {
        src = cur[0]; nl = 0;
        if (!src) { lib_queue("", -1); au_play(cfg.shuffle ? rand() % ntracks : 0, 0); scr = S_K7; return; }
        if (src == 1) nl = lib_favs(lst); else if (src == 2) nl = lib_top(lst); else if (src == 3) { if (hit & B_SQ || !(nl = lib_mix(lst))) { lib_mix_new(); nl = lib_mix(lst); ui_toast("Nouveau mix", "FAVORIS, JAMAIS ECOUTES, OUBLIES"); } } else if (src == 4) nl = lib_best(lst); else if (src < fix) nl = lib_list(src - NFIXE, lst); else { Dir *d = &dirs[src - fix]; for (nl = 0; nl < d->count; nl++) lst[nl] = d->first + nl; }
        rep_note(); cle(src, b);
        rt = nl && !(src == 3 && hit & B_SQ) ? rep_get(b, lst[0], &rms) : -1; int rk = 0; for (int i = 0; i < nl; i++) if (lst[i] == rt) rk = i;                 // la ou on l'avait laisse
        if (hit & B_SQ && nl) go = rk;                         // carre : lire sans ouvrir
        else { lvl = 1; n = nl; cur[1] = rk; top[1] = 0; for (int i = 0; i < nl; i++) if (lst[i] == au_index) cur[1] = i; move(&cur[1], &top[1], n, rows, 0); }
    }
    if (go >= 0 && go < nl) {
        cle(src, b);
        int ms = lst[go] == rt ? rms : 0; rt = -1; lib_queue(b, lst[go]); au_play(lst[go], ms); if (ms) { mmss(c, ms); lib_name(tracks[lst[go]].path, b, 90); char r[48]; sprintf(r, "REPREND A %s", c); ui_toast(b, r); } scr = S_K7; return;
    }
    if (lvl) { if (src == 1) strcpy(b, "Favoris"); else if (src == 2) strcpy(b, "Top 50"); else if (src == 3) strcpy(b, "Mix"); else if (src == 4) strcpy(b, "Meilleurs"); else lib_name(src < fix ? lists[src - NFIXE] : dirs[src - fix].path, b, 16); header(b, "X LIRE  CARRE OPTIONS  O RETOUR"); }
    else { sprintf(c, "TRIANGLE CHERCHER  %d TITRES", ntracks); header("DISQUES", c); }
    if (lvl && !nl) { text8(20, 60, src == 1 ? "Pas encore de favori" : src == 2 ? "Rien pour l'instant" : src == 4 ? "Aucune bonne note" : "Liste vide", N(6)); text3(20, 74, src == 1 ? "SUR K7, APPUIE SUR ROND PENDANT UN MORCEAU" : src == 2 ? "UN MORCEAU COMPTE APRES 30 SECONDES D'ECOUTE" : src == 4 ? "NOTE 4 OU 5 ETOILES : CARRE SUR UN TITRE, OU L+R" : "SES MORCEAUX NE SONT PAS SUR LA CARTE MEMOIRE", N(4)); }
    for (int i = 0; i < rows && top[lvl] + i < n; i++) {
        int k = top[lvl] + i, y = 25 + i * 12, sel = k == cur[lvl];
        list_bar(y, 12, sel);
        if (lvl) {
            int t = lst[k], on = t == au_index, fv = tracks[t].fav; if (src < fix) lib_label(t, b, 120); else lib_name(tracks[t].path, b, 120);
            if (on) for (int q = 0; q < 3; q++) { int h = 2 + band[q * 3] * 7; rect(5 + q * 4, y + 10 - h, 3, h, Y(6)); }
            else { sprintf(c, "%d", k + 1); text3(17 - w3(c), y + 4, c, sel ? N(6) : N(3)); }
            c[0] = 0; { int sv[32], ns = au_nsuite(sv); for (int q = 0; q < ns; q++) if (sv[q] == t) sprintf(c, "A SUIVRE %d", q + 1); } if (c[0]) ; else if (t == rt && !on && rms) { char m[16]; mmss(m, rms); sprintf(c, "REPREND %s", m); } else if (src == 2) sprintf(c, "%d X", tracks[t].plays); else if (tracks[t].note) { int ne = tracks[t].note; etoiles((fv ? 220 : 230) - ne * 6 + 1, y + 4, ne, 0); c[0] = ' '; memset(c, ' ', ne * 3 / 2); c[ne * 3 / 2] = 0; } else if (src == 3 && !fv) strcpy(c, !tracks[t].plays ? "JAMAIS ECOUTE" : abs(auj - tracks[t].vu) > OUBLI ? "OUBLIE" : ""); int wr = c[0] ? w3(c) + 6 : 0; if (wr) text3((fv ? 220 : 230) - w3(c), y + 4, c, src == 2 || src == 3 ? B(6) : Y(6));
            text8_fit(22, y + 2, (fv ? 198 : 208) - wr, b, on ? Y(6) : sel ? N(7) : N(5), sel ? T : 0); if (fv) coeur(224, y + 3, R(6));
        } else {
            int on = k >= fix && au_index >= 0 && tracks[au_index].dir == k - fix;
            if (!k) strcpy(b, "Tout lire"); else if (k == 1) strcpy(b, "Favoris"); else if (k == 2) strcpy(b, "Les plus \xe9" "cout\xe9s"); else if (k == 3) strcpy(b, "Mix automatique"); else if (k == 4) strcpy(b, "Mes meilleurs"); else lib_name(k < fix ? lists[k - NFIXE] : dirs[k - fix].path, b, 120);
            if (k == 1) coeur(7, y + 3, R(6)); else if (k == 4) etoile(7, y + 3, Y(6)); else if (k == 2) { rect(6, y + 7, 2, 3, Y(5)); rect(9, y + 3, 2, 7, Y(6)); rect(12, y + 5, 2, 5, Y(5)); } else if (k == 3) { line(5, y + 3, 14, y + 9, 1, G(6)); line(5, y + 9, 14, y + 3, 1, G(6)); rect(13, y + 2, 2, 3, G(6)); rect(13, y + 8, 2, 3, G(6)); } else if (k && k < fix) { for (int q = 0; q < 4; q++) rect(6, y + 2 + q * 2, 9 - (q == 3) * 4, 1, B(6)); }
            else spr_tint(&spr_ic_cd, 5, y, on ? Y(6) : k ? N(6) : B(6), k ? B(4) : A(5), T / 12 & 1 && on, 1);
            text8_fit(22, y + 2, 180, b, on ? Y(6) : sel ? N(7) : N(5), sel ? T : 0);
            if (k == 1 || k == 2 || k == 4 || k >= fix) { sprintf(c, "%d", k == 1 ? lib_favs(0) : k == 2 ? lib_top(0) : k == 4 ? lib_best(0) : dirs[k - fix].count); text3(SW - 10 - w3(c), y + 4, c, sel ? N(6) : N(3)); } else if (k == 3) { if (sel) text3(SW - 10 - w3("CARRE : NOUVEAU"), y + 4, "CARRE : NOUVEAU", N(6)); } else if (k) text3(SW - 10 - w3("LISTE"), y + 4, "LISTE", N(3));
        }
    }
    scrollbar(25, 108, n, rows, top[lvl]);
    if (opt && lvl && nl) {                                     // options du titre : favori, a suivre, note
        int t = lst[cur[1]]; if (orep & B_UP) ocur = (ocur + 2) % 3; if (orep & B_DOWN) ocur = (ocur + 1) % 3;
        if (ocur == 2 && orep & (B_LEFT | B_RIGHT)) lib_note(t, tracks[t].note + (orep & B_RIGHT ? 1 : -1));
        if (ohit & B_X) {
            if (ocur == 0) { lib_fav(t); if (src == 1) { opt = 0; nl = lib_favs(lst); move(&cur[1], &top[1], nl, rows, 0); return; } }
            else if (ocur == 1) { int r = au_suite(t); lib_label(t, b, 60); ui_toast(b, r ? (sprintf(c, "A SUIVRE : %d", r), c) : "DEJA DANS A SUIVRE"); opt = 0; }
            else lib_note(t, tracks[t].note == 5 ? 0 : tracks[t].note + 1);
        }
        if (ohit & (B_O | B_SQ)) { opt = 0; if (src == 4) { nl = lib_best(lst); move(&cur[1], &top[1], nl, rows, 0); } }
        if (opt) {
            dither(0, 11, SW, SH - 11, K); panel(40, 36, 160, 66, N(1)); lib_label(t, b, 60); rect(42, 38, 156, 12, A(3)); text8_fit(46, 40, 148, b, N(7), T);
            static const char *ol[3] = {"Favori", "\xc0 suivre", "Note"};
            for (int i = 0; i < 3; i++) { int yy = 52 + i * 12; if (i == ocur) rect(42, yy, 156, 11, B(3)); text8(46, yy + 2, ol[i], i == ocur ? N(7) : N(5));
                if (i == 0) { if (tracks[t].fav) coeur(184, yy + 3, R(6)); else text3(194 - w3("NON"), yy + 3, "NON", Y(5)); }
                else if (i == 1) text3(194 - w3("X"), yy + 3, "X", Y(5)); else etoiles(165, yy + 3, tracks[t].note, 1); }
            text3(46, 92, ocur == 2 ? "< > NOTER    O FERMER" : "X CHOISIR    O FERMER", N(4));
        }
    }
    if (lettre_t > 0 && !lvl) { lettre_t--; char l[2] = {lettre, 0}; panel(SW - 52, 52, 40, 40, N(1)); text_big(SW - 44, 60, l, 3, Y(6)); }
}

// ---------- carte ----------
static int menu, mcur, mtop, search_on, confirm_t, panx, pany, panning;
static char street[64];

static void limit_sign(int cx, int cy, int v, int alarm) {
    char b[8]; circle(cx, cy, 9, K); circle(cx, cy, 8, alarm && T / 8 & 1 ? Y(6) : R(5)); circle(cx, cy, 5, N(7));
    sprintf(b, "%d", v); text3(cx - w3(b) / 2, cy - 2, b, K);
}
float route_s; int zone_ici; static Node *trace; static int trace_n; static char trace_nom[40];
static void trace_ferme(void) { free(trace); trace = 0; trace_n = 0; panning = 0; }
static int trace_ouvre(const Trip *t) {                        // centre la carte sur le parcours et choisit l'echelle
    trace_ferme(); trace_n = tr_load(t->t0, &trace); if (!trace_n) return 0; int x0 = 1 << 30, y0 = x0, x1 = 0, y1 = 0, y, m, d;
    for (int i = 0; i < trace_n; i++) { Node *p = &trace[i]; if (p->x < x0) x0 = p->x; if (p->x > x1) x1 = p->x; if (p->y < y0) y0 = p->y; if (p->y > y1) y1 = p->y; }
    panx = (x0 + x1) / 2; pany = (y0 + y1) / 2; panning = 1; float k = world_mpu(pany); cfg.zoom = 0; while (cfg.zoom < 9 && ((x1 - x0) * k / zooms[cfg.zoom] > 200 || (y1 - y0) * k / zooms[cfg.zoom] > 84)) cfg.zoom++;
    jr_date(t->t0, &y, &m, &d); sprintf(trace_nom, "%02d/%02d %02d:%02d  %d.%d KM", d, m, t->t0 / 60 % 24, t->t0 % 60, t->m / 1000, t->m / 100 % 10); return 1;
}
static int vue_zoom = -1;
static void vue_trajet(void) {                                // tout le trajet restant a l'ecran, la voiture comprise
    if (rt_state != RT_OK || rt_n < 2) { ui_toast("Pas de trajet", "CHOISIS UNE DESTINATION"); return; }
    int x0 = 1 << 30, y0 = x0, x1 = -x0, y1 = -x0, a = rt_seg > 0 && rt_seg < rt_n ? rt_seg : 0;
    for (int i = a; i <= rt_n; i++) { int x = i < rt_n ? rt_pts[i].x : car_x, y = i < rt_n ? rt_pts[i].y : car_y; if (i == rt_n && !car_ok) break; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    if (vue_zoom < 0) vue_zoom = cfg.zoom; panx = (x0 + x1) / 2; pany = (y0 + y1) / 2; panning = 1; float k = world_mpu(pany); cfg.zoom = 0;
    while (cfg.zoom < 9 && ((x1 - x0) * k / zooms[cfg.zoom] > 200 || (y1 - y0) * k / zooms[cfg.zoom] > 84)) cfg.zoom++;
    ui_toast("Vue du trajet", "X : REVENIR SUR LA VOITURE");
}
static void draw_trace(const View *v) {
    if (!trace) return; clip_set(0, 11, SW, SH - 12); float mpu = world_mpu(v->cy), lim = 300 * v->mpp / mpu, pas = 2 * v->mpp / mpu; int sx, sy;
    for (int p = 0; p < 2; p++) for (int i = 1, a = 0; i < trace_n; i++) {
        Node *f = &trace[a], *t = &trace[i]; float dx = abs(t->x - f->x), dy = abs(t->y - f->y); if (dx < pas && dy < pas && i < trace_n - 1) continue; a = i;
        if (dx * mpu > 1500 || dy * mpu > 1500) continue;      // trou : GPS perdu ou tunnel
        if ((abs(t->x - v->cx) > lim && abs(f->x - v->cx) > lim) || (abs(t->y - v->cy) > lim && abs(f->y - v->cy) > lim)) continue;
        map_line(v, f->x, f->y, t->x, t->y, 1, p ? 3 : 5, p ? M_ROUTE : K);
    }
    if (map_point(v, trace[0].x, trace[0].y, &sx, &sy)) { circle(sx, sy, 3, K); circle(sx, sy, 2, G(6)); }
    if (map_point(v, trace[trace_n - 1].x, trace[trace_n - 1].y, &sx, &sy)) spr_tint(&spr_ic_flag, sx - 1, sy - 10, N(7), R(5), 0, 1); clip_reset();
}
static void draw_zones(const View *v) {                        // contour de la zone, jamais un point precis
    if (!cfg.zones) return; float mpu = world_mpu(v->cy), vue = 260 * v->mpp; if (v->mpp > 30) return; clip_set(0, 11, SW, SH - 12);
    for (int i = 0; i < map_nzones; i++) {
        Zone *z = &map_zones[i]; if (dist_m(v->cx, v->cy, z->x, z->y) > vue + z->r) continue; float r = z->r / mpu;
        for (int k = 0; k < 96; k += 2) { float a = k * .06545f, b = a + .06545f; map_line(v, z->x + cosf(a) * r, z->y + sinf(a) * r, z->x + cosf(b) * r, z->y + sinf(b) * r, 1, 2, R(5)); }
    }
    clip_reset();
}
static void dire(int a, int b, int bip);
static int aire_pause(void);
static void route_tick(float dt) {                             // zones de danger et rappel de pause
    static int n, vue = -1, quand = -99999, cpt, der; static float arret; int t;
    if (++n % 20 == 0) {
        zone_ici = 0; int k = -1; if (cfg.zones && car_ok && gps.state == GPS_FIX) for (int i = 0; i < map_nzones && k < 0; i++) if (dist_m(car_x, car_y, map_zones[i].x, map_zones[i].y) < map_zones[i].r + car_kmh) k = i;
        zone_ici = k >= 0; if (k >= 0 && k != vue && car_kmh > 10 && T - quand > 900) { vue = k; quand = T; dire(V_ZONE, -1, 2); } if (k < 0 && T - quand > 3600) vue = -1;
    }
    static int hd; if (hd != cfg.hdelta) { if (der) der += (cfg.hdelta - hd) / 60; hd = cfg.hdelta; }                                      // l'heure corrigee n'est pas une pause
    if (++cpt % 60 == 0) { t = jr_now(); if (der && (t - der > 15 || t < der)) route_s = arret = 0; der = t; }                     // la console a dormi : la pause est faite
    if (gps.state == GPS_FIX && car_kmh > 5) { route_s += dt; arret = 0; } else if ((arret += dt) > 900) route_s = 0;
    if (cfg.pause && route_s >= 7200 && car_kmh > 5) { route_s = 5400; dire(V_PAUSE, -1, 1); if (!aire_pause()) ui_toast("Fais une pause", "PLUS DE DEUX HEURES DE ROUTE"); }            // puis toutes les demi-heures
}
static void zone_badge(int x, int y) {
    if (!zone_ici) return; panel(x, y, 74, 12, T / 20 & 1 ? R(3) : R(2)); for (int i = 0; i < 4; i++) hline(x + 7 - i, x + 7 + i, y + 3 + i * 2, Y(6)), hline(x + 7 - i, x + 7 + i, y + 4 + i * 2 - (i == 3), Y(6)); rect(x + 7, y + 5, 1, 2, K); px(x + 7, y + 8, K); text3(x + 15, y + 4, "ZONE DE DANGER", N(7));
}
static const Sprite *mv_icon(int t) {
    static const Sprite *s[] = {&spr_ic_straight, &spr_ic_slight, &spr_ic_turn, &spr_ic_sharp, &spr_ic_uturn, &spr_ic_round, &spr_ic_flag};
    return s[t];
}
int ui_apercu;                                                   // apercu du trajet a l'ecran : la demo attend
static int attend_gps, apercu, apercu_vu, demo_gps = -1;         // attend_gps : 1 destination choisie sans position, 2 idem avec apercu ; demo_gps : source a remettre apres un trajet simule
static void guide_end(void) {
    rt_stop(); rt_oublie(); cfg.going = cfg.nstep = 0; attend_gps = apercu = ui_apercu = 0;
    if (demo_gps >= 0) { cfg.gps = demo_gps; demo_gps = -1; gps_stop(); gps_start(); ui_toast("Fin du trajet simul\xe9", "LE GPS REPREND SA SOURCE HABITUELLE"); }
}
static void leg(void) {
    Place *p = cfg.nstep ? &cfg.step[0] : &cfg.dest; apercu_vu = 0;
    if (!car_ok && map_nnodes) { rt_stop(); if (!attend_gps) attend_gps = 1; return; }                // le calcul partira avec la premiere position
    rt_go(p->x, p->y, p->name); if (rt_state == RT_FAIL) { ui_toast("Calcul impossible", "CARTE SANS RESEAU ROUTIER"); rapport("Guidage impossible vers %s : carte sans reseau routier", p->name); }
}
static Place pend; static int bonne_route;
static void start_trip(const Place *p, int voir) {               // voir : apercu du trajet avant de partir
    cfg.dest = *p; cfg.nstep = 0; bonne_route = 1; attend_gps = 0; rt_oublie();
    if (!car_ok && map_nnodes) { cfg.going = 1; attend_gps = voir ? 2 : 1; rt_stop(); ui_toast(p->name, "LE CALCUL PARTIRA AVEC LE SIGNAL GPS"); return; }
    apercu = ui_apercu = voir && map_nnodes; cfg.going = !apercu; leg();
}
static void partir(void) {                                      // fin de l'apercu : le guidage commence
    apercu = ui_apercu = 0; cfg.going = 1; bonne_route = 0; au_say(V_DEPART, -1);
    panning = 0; if (vue_zoom >= 0) cfg.zoom = vue_zoom; vue_zoom = -1; cfg_save();
}
static void apercu_vue(void) {                                  // tout le trajet, au-dessus du panneau
    if (rt_n < 2) return; int x0 = 1 << 30, y0 = x0, x1 = -x0, y1 = -x0;
    for (int i = 0; i < rt_n; i++) { int x = rt_pts[i].x, y = rt_pts[i].y; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    if (vue_zoom < 0) vue_zoom = cfg.zoom; float k = world_mpu((y0 + y1) / 2); cfg.zoom = 0;
    while (cfg.zoom < 9 && ((x1 - x0) * k / zooms[cfg.zoom] > 210 || (y1 - y0) * k / zooms[cfg.zoom] > 60)) cfg.zoom++;
    panx = (x0 + x1) / 2; pany = (y0 + y1) / 2 + (int)(17 * zooms[cfg.zoom] / k); panning = 1; apercu_vu = 1;
}
static const char *const rm[4] = {"RAPIDE", "COURT", "SANS AUTOROUTE", "SANS PEAGE"};
static void apercu_panneau(int hit) {                           // distance, duree, arrivee, autoroute et peage ; X part, O annule, < > autre trajet
    char b[64], c[24]; int y = SH - 47;
    if (rt_state == RT_OK && !apercu_vu) apercu_vue();
    if (hit & (B_LEFT | B_RIGHT)) { if (car_ok) { cfg.route = (cfg.route + (hit & B_RIGHT ? 1 : 3)) % 4; leg(); } else ui_toast("Position inconnue", "ATTENDS LE SIGNAL GPS"); }
    if (hit & B_X && rt_state == RT_OK) { partir(); return; }
    if (hit & B_O) { guide_end(); panning = 0; if (vue_zoom >= 0) cfg.zoom = vue_zoom; vue_zoom = -1; return; }
    panel(2, y, SW - 4, 45, N(1)); rect(4, y + 2, 3, 41, A(5));
    snprintf(b, sizeof b, "Vers %s", cfg.dest.name); text8_fit(11, y + 4, SW - 18, b, Y(6), T);
    if (rt_state == RT_OK) {
        static RPoint *vu; static int vn; static float aut, pea; if (vu != rt_pts || vn != rt_n) { vu = rt_pts; vn = rt_n; aut = pea = 0;
            for (int i = 1; i < rt_n; i++) { float l = rt_pts[i].d - rt_pts[i - 1].d; if (rt_pts[i].cls == 11) aut += l; if (rt_pts[i].peage) pea += l; } }
        int mn = (int)(rt_secs / 60 + .5f); if (mn < 1) mn = 1; ScePspDateTime t; heure(&t); int a = t.hour * 60 + t.minute + mn;
        fdist(c, rt_total); if (mn >= 60) sprintf(b, "%s   %d H %02d", c, mn / 60, mn % 60); else sprintf(b, "%s   %d MIN", c, mn); text8(11, y + 15, b, N(7));
        sprintf(c, "%02d:%02d", a / 60 % 24, a % 60); text8(SW - 9 - w8(c), y + 15, c, N(7)); text3(SW - 13 - w8(c) - w3("ARRIVEE"), y + 17, "ARRIVEE", N(5));
        int vieille = cfg.route == 3 && !(map_feat & MF_PEAGE);      // carte faite avant les peages : on le dit
        if (vieille) strcpy(b, "CARTE SANS PEAGES : A REFAIRE");
        else { if (aut >= 1000) { fdist(c, aut); sprintf(b, "AUTOROUTE %s", c); } else strcpy(b, "PAS D'AUTOROUTE");
            if (map_feat & MF_PEAGE) { if (pea >= 500) { fdist(c, pea); sprintf(b + strlen(b), "  PEAGE %s", c); } else strcat(b, "  SANS PEAGE"); } }
        text3(11, y + 28, b, vieille ? Y(6) : B(6));
        text3(11, y + 37, "X : PARTIR    O : ANNULER", N(7));
    } else if (rt_state == RT_BUSY) { text8(11, y + 15, "Calcul", N(6)); for (int k = 0; k < 8; k++) rect(64 + k * 8, y + 16, 6, 6, (T / 6) % 8 == k ? A(6) : N(2)); text3(11, y + 37, "O : ANNULER", N(5)); }
    else { text8(11, y + 15, "Aucun itin\xe9raire", R(6)); text3(11, y + 37, "< > AUTRE TYPE DE TRAJET    O : RETOUR", N(6)); }
    sprintf(b, "< %s >", rm[cfg.route]); text3(SW - 9 - w3(b), y + 28, b, Y(6));
}
static void go_to(int x, int y, const char *n) {
    Place p = {x, y, ""}; snprintf(p.name, sizeof p.name, "%s", n); int k = 0;
    while (k < cfg.nrec && (cfg.rec[k].x != x || cfg.rec[k].y != y)) k++;       // en tete des dernieres destinations, sans doublon
    if (k == cfg.nrec) { if (cfg.nrec < 6) cfg.nrec++; else k = 5; }
    for (; k > 0; k--) cfg.rec[k] = cfg.rec[k - 1];
    cfg.rec[0] = p; menu = search_on = panning = 0;
    if (cfg.going && (rt_state == RT_OK || rt_state == RT_BUSY)) { pend = p; menu = 5; mcur = mtop = 0; }       // remplacer, ou ajouter une etape ?
    else start_trip(&p, 1);
}

static void scr_search(int hit, int rep) {
    static Kb k = {"", 0, 0, 0, 0, 0, -1}; static int res[200]; int foc = k.focus;
    if (!kb_input(&k, hit, rep)) { search_on = 0; return; }
    if (k.n < 0) {                                             // tous les mots doivent apparaitre
        k.n = k.cur = k.top = 0; char w[24], *tok[6]; int nt = 0; strcpy(w, k.q);
        for (char *p = strtok(w, " "); p && nt < 6; p = strtok(0, " ")) tok[nt++] = p;
        for (int pass = 0; pass < 2; pass++) for (int i = 0; nt && i < map_nsearch && k.n < 200; i++) {
            const char *s = map_names + map_search[i].name + 1; int ok = 1;
            for (int q = 0; q < nt && ok; q++) if (!strstr(s, tok[q])) ok = 0;
            if (ok && (strncmp(s, tok[0], strlen(tok[0])) == 0) == !pass) res[k.n++] = i;
        }
    }
    if (k.focus && foc) {
        move(&k.cur, &k.top, k.n, 9, rep);
        if (hit & B_X && k.n) { Search *s = &map_search[res[k.cur]]; k.focus = 0; go_to(s->x, s->y, map_names + s->name + 1); return; }
    }
    kb_draw(&k, "DESTINATION", "X ALLER   O RETOUR", "TAPE UNE VILLE OU UNE RUE");
    for (int i = 0; i < 9 && k.top + i < k.n; i++) {
        int y = 26 + i * 12, on = k.focus && k.top + i == k.cur; const char *s = map_names + map_search[res[k.top + i]].name;
        char c[2] = {*s, 0}, b[36];
        if (on) rect(90, y, 145, 11, A(3));
        rect(92, y + 2, 7, 7, *s == 'V' ? Y(4) : *s == 'C' ? R(4) : *s == 'P' ? B(4) : *s == 'G' ? G(3) : B(3)); text3(94, y + 3, c, N(7));
        snprintf(b, 34, "%s", s + 1); text3(102, y + 3, b, on ? N(7) : N(5));
    }
}

static const char LIEUX[] = "CPGAH+T";                            // lettre de la recherche pour chaque sorte de lieu utile
static const char *const lieu_nom[7] = {"Stations-service", "Parkings", "Garages", "Aires de repos", "H\xf4pitaux", "Pharmacies", "Toilettes"};
static int fuel[8], nfuel, poi, fuelr[8]; static float fueld[8];   // poi : une lettre de LIEUX ; fuelr : sur le trajet, fueld est alors la distance par la route
static int en_route(void) { return rt_state == RT_OK && cfg.going && !apercu; }
static float sur_trajet(int x, int y, float marge) {             // metres par la route jusqu'a ce lieu s'il est a moins de marge du trajet devant, sinon -1
    float mpu = world_mpu(y), best = marge / mpu, bd = -1; best *= best;
    for (int i = rt_seg; i + 1 < rt_n; i++) {
        float bx = rt_pts[i + 1].x - rt_pts[i].x, by = rt_pts[i + 1].y - rt_pts[i].y, px = x - rt_pts[i].x, py = y - rt_pts[i].y;
        if ((px > 60000 && px - bx > 60000) || (px < -60000 && px - bx < -60000)) continue;     // ce bout de trajet passe loin (6 km environ)
        float t = (px * bx + py * by) / (bx * bx + by * by + .01f), t0 = 0, l = rt_pts[i + 1].d - rt_pts[i].d;
        if (i == rt_seg && l > 0) t0 = (rt_done - rt_pts[i].d) / l;   // le debut de ce bout est deja derriere la voiture
        if (t < t0) continue; if (t > 1) t = 1;                       // avant le debut : un lieu deja depasse
        float dx = px - bx * t, dy = py - by * t, d = dx * dx + dy * dy;
        if (d < best) { best = d; bd = rt_pts[i].d + (rt_pts[i + 1].d - rt_pts[i].d) * t - rt_done + sqrtf(d) * mpu; }
    }
    return bd < -20 ? -1 : bd < 0 ? 0 : bd;
}
static void find_fuel(void) {                                    // les 8 plus proches ; en route, ceux du trajet d'abord
    nfuel = 0; int route = en_route();
    for (int i = 0; i < map_nsearch; i++) {
        if (map_names[map_search[i].name] != poi) continue;
        float d = dist_m(car_x, car_y, map_search[i].x, map_search[i].y), r = route && d < 150000 ? sur_trajet(map_search[i].x, map_search[i].y, 350) : -1, cle = r >= 0 ? r : d + 1e7f; int k;
        if (nfuel < 8) k = nfuel++; else if (fueld[7] + (fuelr[7] ? 0 : 1e7f) > cle) k = 7; else continue;
        while (k > 0 && fueld[k - 1] + (fuelr[k - 1] ? 0 : 1e7f) > cle) { fueld[k] = fueld[k - 1]; fuel[k] = fuel[k - 1]; fuelr[k] = fuelr[k - 1]; k--; }
        fueld[k] = r >= 0 ? r : d; fuelr[k] = r >= 0; fuel[k] = i;
    }
}
static int lieu_proche(char l, int x, int y, float max, float min) {   // entree de recherche la plus proche de (x, y), entre min et max metres ; -1 sinon
    int r = -1; float best = max;
    for (int i = 0; i < map_nsearch; i++) if (map_names[map_search[i].name] == l) { float d = dist_m(x, y, map_search[i].x, map_search[i].y); if (d < best && d > min) { best = d; r = i; } }
    return r;
}

// ---------- propositions : X oui, O non ----------
// sur l'ecran carte seulement : ailleurs X et O gardent leur role, un message dit ou repondre
static int prop_t, prop_quoi, prop_fin; static Place prop_p; static char prop_a[48], prop_b[48];
static void proposer(int quoi, const Place *p, const char *a, const char *b) {
    prop_quoi = quoi; prop_p = *p; snprintf(prop_a, sizeof prop_a, "%s", a); snprintf(prop_b, sizeof prop_b, "%s", b); prop_t = 900; prop_fin = T + 3600; au_beep(1);
    if (scr != S_MAP) ui_toast(a, quoi == 1 ? "PARKING : REPONDS SUR LA CARTE" : "PAUSE : REPONDS SUR LA CARTE");
}
static void prop_oui(void) {
    prop_t = 0;
    if (prop_quoi == 2 && en_route()) {                          // aire : premiere etape, le trajet continue apres
        if (cfg.nstep == 4) { ui_toast("4 \xe9tapes maximum", "RETIRE-EN UNE DANS LE MENU"); return; }
        for (int i = cfg.nstep; i > 0; i--) cfg.step[i] = cfg.step[i - 1];
        cfg.step[0] = prop_p; cfg.nstep++; ui_toast("\xc9tape ajout\xe9" "e", prop_p.name); leg(); return;
    }
    start_trip(&prop_p, 0); ui_toast("C'est parti", prop_p.name);
}
static int prop_libre(void) { return scr == S_MAP && !apercu && !menu && !search_on && !trace; }
static int prop_y(void) { return gros_ici ? 78 : aide_ici ? SH - 53 : SH - 24; }   // sous la grosse manoeuvre, ou en bas
static void prop_dessin(void) {
    prop_ici = 0; if (prop_t > 0 && T > prop_fin) prop_t = 0;  // une minute sans passer par la carte : trop tard
    if (prop_t <= 0 || !prop_libre()) return;
    prop_t--; prop_ici = 1; int y = prop_y(); char b[48];
    panel(20, y, 200, 23, N(1)); rect(22, y + 2, 4, 19, G(5)); spr_tint(prop_quoi == 1 ? &spr_ic_park : &spr_ic_aire, 30, y + 6, prop_quoi == 1 ? M_WAVE : G(6), N(1), 0, 1);
    text8_fit(46, y + 4, 168, prop_a, N(7), 900 - prop_t);
    snprintf(b, sizeof b, "%s", prop_b); text3(46, y + 14, b, B(6)); text3(216 - w3("X OUI  O NON"), y + 14, "X OUI  O NON", T / 20 & 1 ? Y(7) : Y(5));
}
static void prop_tick(void) {                                    // parking pres de l'arrivee : une fois par destination
    static int vx = 1 << 30, vy, n; char b[48], c[16];
    if (++n % 30 || !en_route() || cfg.nstep || rt_total - rt_done > 1000 || prop_t > 0) return;
    if (vx == cfg.dest.x && vy == cfg.dest.y) return; vx = cfg.dest.x; vy = cfg.dest.y;
    if (!strncasecmp(cfg.dest.name, "parking", 7)) return;     // on y va deja
    if (lieu_proche('P', cfg.dest.x, cfg.dest.y, 25, -1) >= 0) return;          // c'est deja un parking
    int k = lieu_proche('P', cfg.dest.x, cfg.dest.y, 600, 25); if (k < 0) return;
    Place p = {map_search[k].x, map_search[k].y, ""}; snprintf(p.name, sizeof p.name, "%s", map_names + map_search[k].name + 1);
    fdist(c, dist_m(cfg.dest.x, cfg.dest.y, p.x, p.y)); snprintf(b, sizeof b, "A %s DE L'ARRIVEE", c);
    proposer(1, &p, p.name, b);
}

static int aire_pause(void) {                                   // deux heures de route : la prochaine aire, a prendre d'un X
    int k = -1; float best = 1e30f, hx = sinf(car_hdg / 57.29578f), hy = -cosf(car_hdg / 57.29578f); char b[48], c[16];
    if (!car_ok || !map_nsearch) return 0;
    for (int i = 0; i < map_nsearch; i++) if (map_names[map_search[i].name] == 'A') {
        float d = dist_m(car_x, car_y, map_search[i].x, map_search[i].y), r;
        if (en_route()) { if (d > 60000 || (r = sur_trajet(map_search[i].x, map_search[i].y, 400)) < 300) continue; d = r; }       // sur le trajet, pas celle qu'on depasse
        else { float dx = map_search[i].x - car_x, dy = map_search[i].y - car_y; if (d > 20000 || d < 300 || dx * hx + dy * hy <= 0) continue; }   // devant la voiture
        if (d < best) { best = d; k = i; }
    }
    if (k < 0) return 0;
    Place p = {map_search[k].x, map_search[k].y, ""}; snprintf(p.name, sizeof p.name, "%s", map_names + map_search[k].name + 1);
    fdist(c, best); snprintf(b, sizeof b, "PAUSE CONSEILLEE  A %s", c); proposer(2, &p, p.name, b); return 1;
}
static void scrollbar_at(int x, int y, int h, int n, int rows, int top) { rect(x, y, 3, h, N(0)); int s = h * rows / n; rect(x, y + (h - s) * top / (n - rows), 3, s, B(5)); }
static void popup_list(const char *title, int n, int rep) {
    move(&mcur, &mtop, n, 7, rep); panel(30, 22, 180, 100, N(1)); rect(32, 24, 176, 12, A(3)); text8s(36, 26, title, N(7), K);
}
static void popup_row_c(int i, const char *a, const char *b, int c) {
    i -= mtop; if (i < 0 || i > 6) return;
    int y = 37 + i * 12, on = i + mtop == mcur;
    if (on) rect(32, y, menu == 1 ? 171 : 176, 11, B(3));
    text8_fit(36, y + 2, b[0] ? 165 - w3(b) : 164, a, on ? N(7) : N(5), on ? T : 0); text3((menu == 1 ? 201 : 205) - w3(b), y + 3, b, c);
}
static void popup_row(int i, const char *a, const char *b) { popup_row_c(i, a, b, Y(6)); }
static void save_fav(void) {
    int l, i = cfg.nfav, x = panning ? panx : car_x, y = panning ? pany : car_y; char b[48];
    if (!car_ok && !panning) { ui_toast("Position inconnue", "ATTENDS LE SIGNAL GPS"); return; }
    if (i == 8) { ui_toast("8 favoris maximum", "EFFACE-EN UN AVEC LE BOUTON CARRE"); return; }
    map_street(x, y, b, 28, &l); cfg.fav[i].x = x; cfg.fav[i].y = y;
    if (b[0]) snprintf(cfg.fav[i].name, 28, "%s", b); else sprintf(cfg.fav[i].name, "Lieu %d", i + 1);
    cfg.nfav++; ui_toast(cfg.fav[i].name, "AJOUTE AUX FAVORIS"); cfg_save(); menu = 0;
}
// ---------- lieux importes : fichiers GPX du PC poses dans PSP/GAME/PROBE/lieux ----------
#define MAXLIEU 200
static Place *lieux; static int nlieux; static float lieud[MAXLIEU];
static const char *attr(const char *p, const char *fin, const char *nom) { char k[8]; int l = snprintf(k, sizeof k, "%s=", nom); for (const char *q = p + 1; q + l < fin; q++) if (!strncmp(q, k, l) && (q[-1] == ' ' || q[-1] == '\t' || q[-1] == '\n' || q[-1] == '\r')) return q + l + 1; return 0; }
static void entites(char *t) {                                  // &amp; &lt; &#233; ... : en UTF-8, pour to_latin1
    static const char *e[5] = {"&amp;", "&apos;", "&quot;", "&lt;", "&gt;"}; static const char c[] = "&'\"<>";
    for (char *a = strchr(t, '&'); a; a = strchr(a + 1, '&')) {
        int f = 0; for (int i = 0; i < 5 && !f; i++) { int l = strlen(e[i]); if (!strncmp(a, e[i], l)) { *a = c[i]; memmove(a + 1, a + l, strlen(a + l) + 1); f = 1; } }
        if (!f && a[1] == '#') { char *z; long v = a[2] == 'x' || a[2] == 'X' ? strtol(a + 3, &z, 16) : strtol(a + 2, &z, 10);
            if (*z == ';' && v > 31 && v < 0x800) { int n = v < 0x80 ? 1 : 2; if (n == 1) a[0] = v; else { a[0] = 0xc0 | v >> 6; a[1] = 0x80 | (v & 63); } memmove(a + n, z + 1, strlen(z + 1) + 1); } }
    }
}
static void lieux_lis(void) {
    if (!lieux && !(lieux = malloc(MAXLIEU * sizeof *lieux))) return; nlieux = 0;
    char p[400]; SceIoDirent e; snprintf(p, sizeof p, "%s/lieux", app_dir); SceUID d = sceIoDopen(p); if (d < 0) return;
    memset(&e, 0, sizeof e);
    while (sceIoDread(d, &e) > 0 && nlieux < MAXLIEU) {
        int l = strlen(e.d_name); if (l < 5 || strcasecmp(e.d_name + l - 4, ".gpx")) continue;
        char f[600]; int len; snprintf(f, sizeof f, "%s/lieux/%s", app_dir, e.d_name); char *b = slurp(f, &len); if (!b) continue;
        for (char *w = strstr(b, "<wpt"); w && nlieux < MAXLIEU; w = strstr(w + 4, "<wpt")) {
            char *fin = strstr(w, "</wpt>"), *ft = strchr(w, '>'); if (!fin || !ft) break;
            const char *la = attr(w, ft, "lat"), *lo = attr(w, ft, "lon"); if (!la || !lo) continue;
            Place *q = &lieux[nlieux]; ll_to_world(atof(la), atof(lo), &q->x, &q->y); q->name[0] = 0;
            char *n = strstr(w, "<name>"); if (n && n < fin) { n += 6; char *z = strstr(n, "</name>"), t[96]; if (z && z < fin) { int m = z - n < 95 ? z - n : 95; memcpy(t, n, m); t[m] = 0;
                char *c = strstr(t, "<![CDATA["); if (c) { memmove(t, c + 9, strlen(c + 9) + 1); if ((c = strstr(t, "]]>"))) *c = 0; }
                entites(t);
                to_latin1(t, q->name, sizeof q->name); } }
            if (!q->name[0]) sprintf(q->name, "Lieu %d", nlieux + 1);
            nlieux++;
        }
        free(b);
    }
    sceIoDclose(d);
    for (int i = 0; i < nlieux; i++) lieud[i] = car_ok ? dist_m(car_x, car_y, lieux[i].x, lieux[i].y) : 0;
    if (car_ok) for (int i = 1; i < nlieux; i++) { Place t = lieux[i]; float dd = lieud[i]; int j = i; while (j > 0 && lieud[j - 1] > dd) { lieux[j] = lieux[j - 1]; lieud[j] = lieud[j - 1]; j--; } lieux[j] = t; lieud[j] = dd; }   // les plus proches d'abord
}
static float det_avant; static int det_att;                     // detour : duree restante d'avant ; nouveau calcul attendu
static void detour(void) {
    menu = 0;
    if (!en_route()) { ui_toast("Pas de trajet en cours", "CHOISIS D'ABORD UNE DESTINATION"); return; }
    det_avant = rt_secs * (1 - rt_done / (rt_total + 1));
    if (!rt_detour(3000)) { ui_toast("Pas d'autre chemin", "PLUS DE CARREFOUR AVANT L'ARRIVEE"); return; }
    det_att = 1; ui_toast("D\xe9tour", "LES 3 PROCHAINS KM SONT EVITES");
}
static void detour_tick(void) {
    if (!det_att || rt_state == RT_BUSY) return; det_att = 0; char b[40];
    if (rt_state != RT_OK) return;
    if (rt_pris) { ui_toast("Pas d'autre chemin", "CETTE ROUTE RESTE LA MEILLEURE"); return; }
    int mn = (int)((rt_secs - det_avant) / 60 + (rt_secs > det_avant ? .5f : -.5f)); dire(V_RECALCUL, -1, 1);
    if (mn > 0) sprintf(b, "%d MIN DE PLUS", mn); else if (mn < 0) sprintf(b, "%d MIN DE MOINS", -mn); else strcpy(b, "MEME DUREE");
    ui_toast("Nouveau chemin", b);
}
static void vue_sat(void) {                                     // photos IGN sous la carte, si la carte les a
    if (cfg.sat) { cfg.sat = 0; sat_vide(); }
    else if (sat_ok) cfg.sat = 1;
    else ui_toast("Pas de photos", map_ok ? "REFAIS LA CARTE AVEC --SATELLITE" : "AUCUNE CARTE");
}
static void scr_menu(int hit, int rep) {
    char b[48];
    if (menu == 1) {
        static const char *it[13] = {"Chercher une adresse", "Derniers trajets", "Mes favoris", "Lieux utiles", "D\xe9tour", "\xc9tapes du trajet", "Enregistrer ce lieu", "Trajet", "Arr\xeater le guidage", "Vue 2D / Mode 7", "Vue satellite", "Lieux import\xe9s", "Voir tout le trajet"};
        popup_list("MENU GPS", 13, rep); scrollbar_at(204, 37, 83, 13, 7, mtop);
        for (int i = 0; i < 13; i++) popup_row(i, it[i], i == 7 ? rm[cfg.route] : i == 4 ? en_route() ? "EVITER 3 KM" : "" : i == 10 ? cfg.sat && sat_ok ? "OUI" : "NON" : "");
        if (hit & B_X) switch (mcur) {
            case 0: menu = 0; if (map_ok) search_on = 1; else ui_toast("Aucune carte", "VOIR LE GUIDE : TOOLS/MAKE_MAP.PY"); break;
            case 1: menu = 4; mcur = mtop = 0; break;
            case 2: menu = 3; mcur = mtop = 0; break;
            case 3: menu = 8; mcur = mtop = 0; break;
            case 4: detour(); break;
            case 5: menu = 6; mcur = mtop = 0; break;
            case 6: save_fav(); break;
            case 7: cfg.route = (cfg.route + 1) % 4; if ((cfg.going || apercu) && rt_state != RT_NONE) leg(); break;      // recalcule tout de suite
            case 8: guide_end(); menu = 0; break;
            case 9: cfg.mode7 ^= 1; menu = 0; break;
            case 10: vue_sat(); menu = 0; break;
            case 11: lieux_lis(); menu = 7; mcur = mtop = 0; break;
            case 12: menu = 0; vue_trajet(); break;
        } else if (hit & (B_O | B_TRI)) menu = 0;
    } else if (menu == 8) {
        popup_list("LIEUX UTILES", 7, rep);
        for (int i = 0; i < 7; i++) popup_row(i, lieu_nom[i], "");
        if (hit & B_X) { if (car_ok) { poi = LIEUX[mcur]; find_fuel(); menu = 2; mcur = mtop = 0; } else ui_toast("Position inconnue", "ATTENDS LE SIGNAL GPS"); }
        else if (hit & B_O) { menu = 1; mcur = 3; mtop = 0; }
    } else if (menu == 5) {
        popup_list("DEJA EN ROUTE", 2, rep); popup_row(0, "Ajouter une \xe9tape", ""); popup_row(1, "Remplacer le trajet", "");
        text3(36, 70, "PASSER PAR, OU ALLER A :", N(4)); text8_fit(36, 78, 168, pend.name, Y(6), T);
        if (hit & B_X && mcur) { menu = 0; start_trip(&pend, 1); }
        else if (hit & B_X) { menu = 0; if (cfg.nstep < 4) { cfg.step[cfg.nstep++] = pend; ui_toast("\xc9tape ajout\xe9" "e", pend.name); leg(); } else ui_toast("4 \xe9tapes maximum", "RETIRE-EN UNE DANS LE MENU"); }
        else if (hit & B_O) menu = 0;
    } else if (menu == 6) {
        int n = cfg.going ? cfg.nstep + 1 : 0; popup_list("ETAPES DU TRAJET", n, rep); if (!n) text8(36, 60, "Aucun trajet", N(5));
        for (int i = 0; i < n; i++) popup_row(i, i < cfg.nstep ? cfg.step[i].name : cfg.dest.name, i < cfg.nstep ? "ETAPE" : "ARRIVEE");
        text3(36, 108, "POUR EN AJOUTER : CHOISIS UN LIEU EN ROUTE", N(4)); text3(36, 114, "CARRE : RETIRER L'ETAPE", N(4));
        if (hit & B_SQ && mcur < cfg.nstep) { for (int i = mcur; i < cfg.nstep - 1; i++) cfg.step[i] = cfg.step[i + 1]; cfg.nstep--; if (!mcur) leg(); }
        else if (hit & B_O) { menu = 1; mcur = mtop = 0; }
    } else if (menu == 2) {
        int k = strchr(LIEUX, poi) ? strchr(LIEUX, poi) - LIEUX : 0; char t[24]; snprintf(t, sizeof t, "%s", lieu_nom[k]); for (char *q = t; *q; q++) *q = toupper((unsigned char)*q);
        if (k == 4) strcpy(t, "HOPITAUX");
        popup_list(t, nfuel, rep);
        if (!nfuel) { text8(36, 60, "Rien sur cette carte", N(5)); if (k >= 3 && !(map_feat & MF_LIEUX)) { text3(36, 74, "CARTE FAITE AVANT CES LIEUX :", N(4)); text3(36, 82, "REFAIS-LA AVEC TOOLS/MAKE_MAP.PY", Y(6)); } }
        for (int i = 0; i < nfuel; i++) { fdist(b, fueld[i]); popup_row_c(i, map_names + map_search[fuel[i]].name + 1, b, fuelr[i] ? G(6) : Y(6)); }
        if (nfuel && nfuel < 7 && fuelr[0]) text3(36, 114, "EN VERT : SUR LE TRAJET, PAR LA ROUTE", N(4));
        if (hit & B_X && nfuel) { Search *s = &map_search[fuel[mcur]]; go_to(s->x, s->y, map_names + s->name + 1); }
        else if (hit & B_O) { menu = 8; mcur = k; mtop = k > 6 ? k - 6 : 0; }
    } else if (menu == 7) {
        popup_list("LIEUX IMPORTES", nlieux, rep);
        if (!nlieux) { text8(36, 52, "Aucun lieu", N(5)); text3(36, 66, "SUR PC : EXPORTE TES LIEUX EN GPX", N(4)); text3(36, 74, "PUIS COPIE LE FICHIER DANS", N(4)); text3(36, 82, "PSP/GAME/PROBE/LIEUX/", Y(6)); }
        for (int i = 0; i < nlieux; i++) { b[0] = 0; if (car_ok) fdist(b, lieud[i]); popup_row(i, lieux[i].name, b); }
        if (hit & B_X && nlieux) go_to(lieux[mcur].x, lieux[mcur].y, lieux[mcur].name);
        else if (hit & B_O) { menu = 1; mcur = mtop = 0; }
    } else if (menu == 4) {
        popup_list("DERNIERS TRAJETS", cfg.nrec, rep);
        if (!cfg.nrec) text8(36, 60, "Encore aucun trajet", N(5));
        for (int i = 0; i < cfg.nrec; i++) { b[0] = 0; if (car_ok) fdist(b, dist_m(car_x, car_y, cfg.rec[i].x, cfg.rec[i].y)); popup_row(i, cfg.rec[i].name, b); }
        if (hit & B_X && cfg.nrec) go_to(cfg.rec[mcur].x, cfg.rec[mcur].y, cfg.rec[mcur].name);
        else if (hit & B_O) { menu = 1; mcur = mtop = 0; }
    } else {
        popup_list("MES FAVORIS", cfg.nfav, rep);
        if (!cfg.nfav) text8(36, 60, "Pas encore de favori", N(5));
        for (int i = 0; i < cfg.nfav; i++) { b[0] = 0; if (car_ok) fdist(b, dist_m(car_x, car_y, cfg.fav[i].x, cfg.fav[i].y)); popup_row(i, cfg.fav[i].name, b); }
        text3(36, 114, "X ALLER   CARRE EFFACER", N(4));
        if (hit & B_X && cfg.nfav) go_to(cfg.fav[mcur].x, cfg.fav[mcur].y, cfg.fav[mcur].name);
        else if (hit & B_SQ && cfg.nfav) { for (int i = mcur; i < cfg.nfav - 1; i++) cfg.fav[i] = cfg.fav[i + 1]; cfg.nfav--; cfg_save(); }
        else if (hit & B_O) { menu = 1; mcur = mtop = 0; }
    }
}

static const char *gps_text(char *b) {
    switch (gps.state) {
        case GPS_OFF: return "GPS COUPE (REGLAGES)";
        case GPS_INIT: return "DEMARRAGE DU PSP-290...";
        case GPS_NODEV: return "PSP-290 NON DETECTE";
        case GPS_SEARCH: sprintf(b, "RECHERCHE SATELLITES %d", gps.nsat); return b;
        case GPS_ERROR: sprintf(b, "%s %08X", gps.errwhere, gps.err); return b;
    }
    return "GPS OK";
}

static void draw_evite(const View *v) {                          // detour : les routes evitees en tirets jaunes et noirs, comme des travaux
    if (!rt_nev || v->mpp <= 0) return; clip_set(0, 11, SW, SH - 12);
    float u = world_mpu(v->cy), r = 600 * v->mpp / u, pas = 6 * v->mpp / u;          // rayon de l'ecran (mode 7 compris) et longueur d'un tiret, en unites de carte
    for (int i = 0; i < rt_nev; i++) {
        unsigned int a = rt_ev[i][0], b = rt_ev[i][1]; if (a >= (unsigned)map_nnodes || b >= (unsigned)map_nnodes) continue;
        const Node *p = &map_nodes[a], *q = &map_nodes[b]; float dx = q->x - p->x, dy = q->y - p->y, l = sqrtf(dx * dx + dy * dy), cx = v->cx - p->x, cy = v->cy - p->y;
        if (l < 1) continue; float t = (cx * dx + cy * dy) / l, h2 = cx * cx + cy * cy - t * t; if (h2 >= r * r) continue;   // ce troncon ne passe pas a l'ecran
        float w = sqrtf(r * r - h2), t0 = t - w > 0 ? t - w : 0, t1 = t + w < l ? t + w : l;       // seulement la partie visible : les tirets gardent leur taille sur les longs troncons
        for (int k = (int)(t0 / pas); k * pas < t1; k++) { float s0 = k * pas / l, s1 = (k + 1) * pas < l ? (k + 1) * pas / l : 1; map_line(v, p->x + (int)(dx * s0), p->y + (int)(dy * s0), p->x + (int)(dx * s1), p->y + (int)(dy * s1), 6, 3, k & 1 ? K : Y(6)); }
    }
    clip_reset();
}
static void draw_route(const View *v) {
    clip_set(0, 11, SW, SH - 12);
    for (int pass = 0; pass < 2; pass++) for (int i = rt_seg; i < rt_n - 1; i++) {
        int x0 = rt_pts[i].x, y0 = rt_pts[i].y;
        if (i == rt_seg) { float l = rt_pts[i + 1].d - rt_pts[i].d, f = l > 0 ? (rt_done - rt_pts[i].d) / l : 0; x0 += (rt_pts[i + 1].x - x0) * f; y0 += (rt_pts[i + 1].y - y0) * f; }
        map_line(v, x0, y0, rt_pts[i + 1].x, rt_pts[i + 1].y, pass ? 8 : 14, pass ? 3 : 6, pass ? M_ROUTE : M_ROUTE2);   // violet vif, large : rien d'autre sur la carte ni sur les photos n'a cette couleur
    }
    clip_reset();
}
static void draw_probe(int sx, int sy, float dt) {              // vue de 3/4 dessus ; le nez part dans le virage avant que la carte ne tourne
    static const Sprite *f[2][3] = {{&spr_carte_0, &spr_carte_1, &spr_carte_2}, {&spr_carten_0, &spr_carten_1, &spr_carten_2}}; static float lacet;
    float d = car_kmh > 3 ? fmodf(gps.course - car_hdg + 900, 360) - 180 : 0; lacet += (d - lacet) * (dt * 8 > 1 ? 1 : dt * 8);
    float a = fabsf(lacet); int k = a < 6 ? 0 : a < 20 ? 1 : 2, x = sx - 26, y = sy - 25;
    if (isnight) { static const signed char dx[3] = {0, -6, -14}, dy[3] = {8, 7, 4}; int gx = sx + (lacet < 0 ? -dx[k] : dx[k]); glow(gx - 9, sy + dy[k], 10, R(5), 6); glow(gx + 9, sy + dy[k], 10, R(5), 6); }   // halo des feux, il suit l'arriere
    spr_feux(f[isnight][k], x, y, lacet < 0, freine, cligno);
}
static void draw_car(int sx, int sy, float deg, int tilt) {
    static const signed char p[4][2] = {{0, -10}, {7, 7}, {0, 3}, {-7, 7}};
    float a = deg / 57.29578f, c = cosf(a), s = sinf(a); short q[8], r[8];
    for (int i = 0; i < 4; i++) { float x = p[i][0], y = p[i][1] * (tilt ? .75f : 1); q[i * 2] = sx + x * c - y * s; q[i * 2 + 1] = sy + x * s + y * c; }
    for (int o = 0; o < 4; o++) {
        for (int i = 0; i < 4; i++) { r[i * 2] = q[i * 2] + (o == 0) - (o == 1); r[i * 2 + 1] = q[i * 2 + 1] + (o == 2) - (o == 3); }
        poly(r, 4, K);
    }
    short h[6] = {q[0], q[1], q[4], q[5], q[6], q[7]};
    poly(q, 4, Y(7)); poly(h, 3, A(5));
}

static const char *mv_text(const Maneuver *m) {
    return m->type == MV_ARRIVE ? "ARRIVEE" : m->type == MV_UTURN ? "DEMI-TOUR" : m->name[0] ? m->name : m->type == MV_ROUND ? "ROND-POINT" : m->left ? "A GAUCHE" : "A DROITE";
}
static const char *mv_sens(const Maneuver *m, char *b) {        // ce qu'il faut faire, en toutes lettres
    if (m->type == MV_ROUND) { sprintf(b, "ROND-POINT SORTIE %d", m->exit); return b; }
    if (m->type == MV_ARRIVE && m->exit) return m->left ? "ARRIVEE A GAUCHE" : "ARRIVEE A DROITE";
    if (m->type == MV_SLIGHT && !strncmp(m->name, "Sortie ", 7)) return m->left ? "SORTIE A GAUCHE" : "PRENDS LA SORTIE";
    return m->type == MV_ARRIVE ? "ARRIVEE" : m->type == MV_UTURN ? "DEMI-TOUR" : m->type == MV_STRAIGHT ? "TOUT DROIT" : m->type == MV_SLIGHT ? m->left ? "LEGEREMENT A GAUCHE" : "LEGEREMENT A DROITE" : m->type == MV_SHARP ? m->left ? "FRANCHEMENT A GAUCHE" : "FRANCHEMENT A DROITE" : m->left ? "A GAUCHE" : "A DROITE";
}
static int panneau(const Maneuver *m, int x, int y, int w, int gros) {   // bretelle : numero de sortie et directions, comme sur les panneaux ; 0 si ce n'est pas une bretelle
    const char *n = m->name, *d; char num[8] = "";
    if (m->type == MV_ARRIVE) return 0;
    if (!strncmp(n, "Sortie ", 7)) { n += 7; int k = 0; while (*n && *n != ' ' && k < 7) num[k++] = *n++; num[k] = 0; d = strstr(n, " - "); d = d ? d + 3 : ""; }
    else if (!strncmp(n, "Dir. ", 5)) d = n + 5;
    else return 0;
    int h = gros ? 20 : 12, fond = m->cls == 11 ? M_WATER : G(2), tx = x + 3;          // bleu fixe (pas celui du theme) : autoroute ; vert : grande route
    rect(x, y, w, h, fond); frame(x, y, w, h, N(7));
    if (num[0]) { int l = w8(num) + 4; rect(x + 2, y + 2, l, h - 4, N(7)); text8(x + 4, y + (h - 8) / 2, num, K); tx = x + l + 5; }
    if (d[0]) { if (gros && w8(d) * 2 <= x + w - 3 - tx) text_big(tx, y + 2, d, 2, N(7)); else text8_fit(tx, y + (h - 8) / 2, x + w - 3 - tx, d, N(7), T); }
    else if (!num[0]) text8(tx, y + (h - 8) / 2, "Bretelle", N(7));
    return 1;
}
static float ecart(int i) { return i + 1 < rt_nmv ? rt_pts[rt_mv[i + 1].pt].d - rt_pts[rt_mv[i].pt].d : 1e9f; }       // metres entre deux manoeuvres
static void dire(int a, int b, int bip) { if (!au_say(a, b)) au_beep(bip); }
static int phrase(const Maneuver *m) {
    switch (m->type) {
        case MV_ARRIVE: return V_BIENTOT;
        case MV_UTURN: return V_DEMI;
        case MV_ROUND: return V_RP1 + (m->exit > 6 ? 5 : m->exit - 1);
        case MV_SLIGHT: return V_LGAUCHE + !m->left;
        case MV_SHARP: return V_FGAUCHE + !m->left;
    }
    return V_GAUCHE + !m->left;
}
static void guide_tick(float dt) {                             // voix ou bips, clignotants, etapes, arrivee et reprise : sur tous les ecrans
    static int said, sid = -1, at, tried, was, redo, tient; static float pv, dec; float dist;
    float a = dt > 0 ? (car_kmh - pv) / dt : 0; pv = car_kmh; dec += (a - dec) * (dt * 4 > 1 ? 1 : dt * 4); freine = gps.state == GPS_FIX && (dec < -6 || car_kmh < 2);   // -6 km/h par seconde
    if (tient > 0 && !--tient) cligno = 0;
    if (car_ok && map_nnodes && cfg.going && rt_state == RT_NONE && (!tried || attend_gps)) {     // trajet repris au demarrage, ou position enfin connue
        int voir = attend_gps == 2; if (!attend_gps) ui_toast("Trajet repris", cfg.dest.name); else toast_t = 0; attend_gps = 0;    // le message d'attente est perime
        if (voir && !cfg.nstep) { apercu = ui_apercu = 1; cfg.going = 0; } leg();
    }
    if (car_ok && map_nnodes) tried = 1;
    if (apercu) {                                                // apercu : rien a dire ; on part tout seul si la voiture roule deja
        static float roule; if (rt_state == RT_ARRIVED || rt_state == RT_NONE) { apercu = ui_apercu = 0; cfg.going = rt_state == RT_ARRIVED; }
        else { if (rt_state == RT_OK && cfg.gps == 1 && car_kmh > 20) { if ((roule += dt) > 4) { roule = 0; partir(); ui_toast("C'est parti", rt_dest); } } else roule = 0;
            was = rt_state; if (apercu) { sid = -1; return; } }
    }
    if (rt_state == RT_ARRIVED) {
        if (cfg.nstep > 0) { ui_toast("\xc9tape atteinte", cfg.step[0].name); for (int i = 1; i < cfg.nstep; i++) cfg.step[i - 1] = cfg.step[i]; cfg.nstep--; dire(V_ETAPE, -1, 1); leg(); }
        else if (was != RT_ARRIVED) { at = T; cfg.going = 0; dire(V_ARRIVE, -1, 1); if (scr != S_MAP) ui_toast("Tu es arriv\xe9 !", rt_dest); }
        else if (T - at > 500) guide_end();
    }
    if (redo != rt_redo) { redo = rt_redo; dire(V_RECALCUL, -1, 1); }
    if (rt_state == RT_OK && was != RT_OK && bonne_route) { bonne_route = 0; au_say(V_DEPART, -1); }
    was = rt_state; if (rt_state != RT_OK) { sid = -1; return; }
    int i = rt_next(&dist); if (i < 0) return;
    const Maneuver *m = &rt_mv[i]; if (sid != m->pt) { sid = m->pt; said = 0; }
    int k = m->type == MV_ARRIVE ? 1 : m->left ? 3 : 4, ph = phrase(m); float far = car_kmh > 75 ? 500 : 200, near = car_kmh / 3.6f * 4; if (near < 45) near = 45;
    if (m->type != MV_ARRIVE && dist < near * 1.6f) { cligno = m->left ? 1 : 2; tient = 70; }           // reste allume un instant apres le virage
    if (!(said & 2) && dist < near) { said |= 3; int p = -1; if (ecart(i) < 130) { const Maneuver *q = m + 1; if (q->type == MV_TURN || q->type == MV_SLIGHT || q->type == MV_SHARP) p = V_PUISG + !q->left; } if (m->type != MV_ARRIVE) dire(ph, p, k); }       // "a droite, puis a gauche"
    else if (!(said & 1) && dist < far + 15 && !(au_speaking && dist > far * .85f)) {
        said |= 1; if (m->type == MV_UTURN) return;
        if (dist > far * .75f) dire(far > 300 ? V_500 : V_200, ph, k); else if (dist > 60) au_beep(k);
    }
}
static void guide_mini(int x0, int y, int w) {                                // prochaine manoeuvre, hors de l'ecran carte
    float dist; char b[40]; if (rt_state != RT_OK || apercu) return;
    int i = rt_next(&dist); if (i < 0 || dist > (car_kmh > 75 ? 900 : 400)) return;
    const Maneuver *m = &rt_mv[i]; panel(x0, y, w, 18, N(1)); rect(x0 + 2, y + 2, 15, 14, dist < 120 && T / 10 & 1 ? A(5) : A(3));
    spr_tint(mv_icon(m->type), x0 + 4, y + 3, N(7), N(4), m->left, 1);
    fdist(b, dist); text8(x0 + 21, y + 5, b, Y(6)); int x = x0 + 25 + w8(b), n = (x0 + w - 2 - x) / 4 + 1; snprintf(b, n < 1 ? 1 : n > 39 ? 39 : n, "%s", mv_text(m));
    if (m->type != MV_ARRIVE && (!strncmp(m->name, "Sortie ", 7) || !strncmp(m->name, "Dir. ", 5))) rect(x - 2, y + 5, w3(b) + 3, 9, m->cls == 11 ? M_WATER : G(2));    // couleur du panneau
    text3(x, y + 7, b, N(7));
}

static void limit_gros(int cx, int cy, int r, int big, int al) {
    char b[8]; circle(cx, cy, r + 1, K); circle(cx, cy, r, al && T / 8 & 1 ? Y(6) : R(5)); circle(cx, cy, r - (big ? 4 : 3), N(7)); sprintf(b, "%d", limit);
    if (limit >= 100) text8(cx - w8(b) / 2 + 1, cy - 3, b, K); else if (big) text_big(cx - w8(b) + 1, cy - 7, b, 2, K); else text8(cx - w8(b) / 2 + 1, cy - 3, b, K);
}
static int guide_gros(int y, int loin) {                        // manoeuvre en tres grand, sur 60 pixels de haut ; 0 si rien a annoncer
    float dist; char b[96], d[16], s[40]; if (rt_state != RT_OK || apercu) return 0;
    int i = rt_next(&dist); if (i < 0 || (!loin && dist > (car_kmh > 75 ? 900 : 400))) return 0;
    const Maneuver *m = &rt_mv[i]; panel(2, y, SW - 4, 60, N(1)); rect(5, y + 3, 54, 54, dist < 120 && T / 10 & 1 ? A(5) : A(3)); spr_tint(mv_icon(m->type), 10, y + 8, N(7), N(4), m->left, 4);
    if (m->type == MV_ROUND) { sprintf(b, "%d", m->exit); text8(28, y + 26, b, Y(7)); }
    fdist(b, dist); text_big(66, y + 5, b, 3, Y(6)); const char *rue = m->type == MV_ARRIVE ? cfg.nstep ? cfg.step[0].name : cfg.dest.name : m->name; if (!rue[0]) rue = "Rue sans nom";
    if (panneau(m, 65, y + 30, 171, 1)) ; else if (w8(rue) <= 84) text_big(66, y + 32, rue, 2, N(7)); else text8_fit(66, y + 35, 168, rue, N(7), T);
    if (i + 1 < rt_nmv && ecart(i) < 1500) { fdist(d, ecart(i)); snprintf(b, 42, "PUIS %s  %s", mv_sens(m + 1, s), d); text3(66, y + 51, b, ecart(i) < 130 ? Y(6) : N(6)); } else text3(66, y + 51, mv_sens(m, s), N(6));
    return 1;
}
static void guidance(int hit) {
    char b[64]; float dist; int i = rt_state == RT_OK ? rt_next(&dist) : -1;
    if (i >= 0) {
        Maneuver *m = &rt_mv[i];
        panel(3, 14, 184, 31, N(1)); rect(5, 16, 28, 27, dist < 120 && T / 10 & 1 ? A(5) : A(3));
        spr_tint(mv_icon(m->type), 8, 18, N(7), N(4), m->left, 2);
        if (m->type == MV_ROUND) { sprintf(b, "%d", m->exit); text3(21, 24, b, Y(7)); }
        fdist(b, dist); text8s(38, 17, b, Y(6), K); int x = 44 + w8(b); text3(x, 19, mv_sens(m, b), B(6));
        const char *rue = m->type == MV_ARRIVE ? cfg.nstep ? cfg.step[0].name : cfg.dest.name : m->name; if (!panneau(m, 37, 27, 148, 0)) text8_fit(38, 28, 146, rue[0] ? rue : "Rue sans nom", rue[0] ? N(7) : N(4), T);
        rect(38, 40, 146, 2, N(0)); if (dist < 500) rect(38, 40, 146 - dist * 146 / 500, 2, G(5));
        if (i + 1 < rt_nmv && ecart(i) < 1500) {               // la manoeuvre d'apres
            const Maneuver *q = m + 1; char d[16], l[90], s[32]; fdist(d, ecart(i)); snprintf(l, 46, "PUIS %s  %s%s%s", mv_sens(q, s), d, q->type != MV_ARRIVE && q->name[0] ? "  " : "", q->type != MV_ARRIVE ? q->name : "");
            panel(3, 45, 184, 11, N(0)); text3(8, 48, l, ecart(i) < 130 ? Y(6) : N(6));
        }
    } else if (attend_gps && cfg.going && rt_state == RT_NONE) {
        panel(3, 14, 184, 27, N(1)); text8s(8, 18, "Attente du GPS", Y(6), K); text3(8, 30, "LE GUIDAGE PARTIRA TOUT SEUL   O : ANNULER", N(6));
    } else if (rt_state == RT_BUSY) {
        panel(3, 14, 132, 18, N(1)); text8s(8, 19, "Calcul", Y(6), K);
        for (int k = 0; k < 8; k++) rect(64 + k * 8, 20, 6, 6, (T / 6) % 8 == k ? A(6) : N(2));
    } else if (rt_state == RT_ARRIVED) {
        panel(3, 14, 150, 18, N(1)); text8s(8, 19, "Tu es arriv\xe9 !", G(6), K);
        if (hit & B_X) guide_end();
    } else if (rt_state == RT_FAIL) {
        panel(3, 14, 150, 18, N(1)); text8s(8, 19, "Aucun itin\xe9raire", R(6), K);
        if (hit) guide_end();
    }
}

static void scr_map(int hit, int rep, int lx, int ly, float dt) {
    static float mz; static int st_t = -99; char b[64]; int sx, sy;
    if (search_on) { scr_search(hit, rep); return; }
    int ask = confirm_t > 0, h2 = menu || ask ? 0 : hit, r2 = menu || ask ? 0 : rep, pk = 0;
    if (apercu && !menu && !ask) { pk = hit; h2 &= ~(B_LEFT | B_RIGHT | B_X | B_O); r2 &= ~(B_LEFT | B_RIGHT); hit &= ~(B_LEFT | B_RIGHT | B_X | B_O); }
    if (r2 & B_UP && cfg.zoom > 0) cfg.zoom--;
    if (r2 & B_DOWN && cfg.zoom < 9) cfg.zoom++;
    if (h2 & B_LEFT) au_next(-1);
    if (h2 & B_RIGHT) au_next(1);
    if (h2 & B_SQ) cfg.mode7 ^= 1;
    if (h2 & B_X) { panning = 0; if (vue_zoom >= 0) cfg.zoom = vue_zoom; }
    if (!panning) vue_zoom = -1;
    float z = zooms[cfg.zoom]; if (mz == 0) mz = z;
    mz += (z - mz) * (dt * 9 > 1 ? 1 : dt * 9);
    if (!menu && (lx || ly)) {
        if (!panning) { panning = 1; panx = car_ok ? car_x : map_cx; pany = car_ok ? car_y : map_cy; }
        float k = mz / (float)world_mpu(pany) * dt * 1.3f; panx += lx * k; pany += ly * k;
    }
    int g = grand && !trace, bas = g ? SH - 27 : SH - 12; if (g) gros_ici = 1;
    int follow = !panning && car_ok, tilt = cfg.mode7 && follow && cfg.zoom < 6;
    View v = {follow ? car_x : panning ? panx : map_cx, follow ? car_y : panning ? pany : map_cy, follow && cfg.zoom < 6 ? car_hdg : 0,
              mz * (tilt ? .6f : 1), tilt, 0, 11, SW, bas, 120, follow ? (tilt ? g ? 94 : 104 : 88) : 67};
    map_draw(&v, T);
    if (cfg.sat && sat_ok) { const char *s = "PHOTOS IGN"; int x = SW - 4 - w3(s); for (int a = -1; a < 2; a++) for (int c = -1; c < 2; c++) text3(x + a, bas - 8 + c, s, K); text3(x, bas - 8, s, N(6)); }   // licence : citer l'IGN
    draw_zones(&v); if (rt_state == RT_OK) { draw_evite(&v); draw_route(&v); }
    draw_trace(&v);
    if ((rt_state == RT_OK || rt_state == RT_BUSY) && map_point(&v, rt_dx, rt_dy, &sx, &sy)) spr_tint(&spr_ic_flag, sx - 1, sy - 10, N(7), R(5), 0, 1);
    if (car_ok && map_point(&v, car_x, car_y, &sx, &sy)) { if (tilt) draw_probe(sx, sy, dt); else draw_car(sx, sy, car_hdg - v.hdg, 0); }
    if (panning && !apercu) { hline(116, 124, 67, N(7)); rect(120, 63, 1, 9, N(7)); }
    if (apercu) { apercu_panneau(pk); if (apercu) goto menus; }

    if (T - st_t > 20) { st_t = T; street[0] = 0; limit = 0; if (car_ok) map_street(car_x, car_y, street, sizeof street, &limit); }
    int al = limit && car_kmh > limit + 3;
    if (g) {
        rect(0, bas, SW, 27, N(0)); hline(0, SW - 1, bas, K); hline(0, SW - 1, bas + 1, N(2)); int x = 58;
        if (gps.state == GPS_FIX) { sprintf(b, "%3d", (int)(car_kmh + .5f)); seg7(3, bas + 4, 14, 21, 3, b, al ? R(6) : L_HOT, N(1)); if (limit) { limit_gros(70, bas + 14, 11, 0, al); x = 86; } text8_fit(x, bas + 5, SW - 4 - x, street[0] ? street : "Hors route", N(7), T); }
        else text3(4, bas + 11, gps_text(b), Y(6));
        if (rt_state == RT_OK) { fdist(b, rt_total - rt_done); ScePspDateTime t; heure(&t); int m = t.hour * 60 + t.minute + (int)(rt_secs * (1 - rt_done / (rt_total + 1)) / 60) + 1; sprintf(b + strlen(b), "  %02d:%02d", m / 60 % 24, m % 60); text8(SW - 4 - w8(b), bas + 16, b, B(6)); }
        if (!guide_gros(13, 1)) guidance(h2);
        zone_badge(3, rt_state == RT_OK ? 75 : rt_state == RT_NONE ? 14 : 34); goto menus;
    }
    rect(0, SH - 12, SW, 12, N(0)); hline(0, SW - 1, SH - 12, K); hline(0, SW - 1, SH - 11, N(2));
    if (gps.state != GPS_FIX) text3(4, SH - 7, gps_text(b), Y(6));
    else {                                                     // nom long : petite police plutot qu'un texte qui defile au volant
        const char *s = street[0] ? street : "Hors route"; int w = rt_state == RT_OK ? cfg.nstep ? 120 : 136 : 180;
        if (w8(s) <= w) text8(4, SH - 9, s, N(7)); else { char c[46]; snprintf(c, w / 4 + 1, "%s", s); text3(4, SH - 7, c, N(7)); }
    }
    if (rt_state == RT_OK) {
        char d[16]; fdist(d, rt_total - rt_done); ScePspDateTime t; heure(&t);
        int m = t.hour * 60 + t.minute + (int)(rt_secs * (1 - rt_done / (rt_total + 1)) / 60) + 1;
        if (cfg.nstep) sprintf(b, "ETAPE %s  %02d:%02d", d, m / 60 % 24, m % 60); else sprintf(b, "%s  ARR %02d:%02d", d, m / 60 % 24, m % 60); text3(SW - 3 - w3(b), SH - 7, b, B(6));
    } else {
        int m = 24 * z; sprintf(b, m < 1000 ? "%d M" : "%d KM", m < 1000 ? m : m / 1000);
        hline(SW - 28, SW - 4, SH - 4, N(5)); text3(SW - 4 - w3(b), SH - 10, b, N(4));
    }
    if (trace) { panel(3, 14, 184, 18, N(1)); text8(8, 19, trace_nom, Y(6)); panel(SW - 49, 14, 46, 18, N(1)); text3(SW - 42, 21, "O FERMER", N(6)); } else guidance(h2);
    zone_badge(3, trace ? 34 : rt_state == RT_OK ? 58 : rt_state == RT_NONE ? 14 : 34);
    if (trace) goto menus;
    if (au_index >= 0 && !menu) {                               // mini-lecteur : gauche / droite changent de morceau
        char t[40]; int y = SH - 25, w = 134; snprintf(t, 26, "%s", now.title[0] ? now.title : "SANS TITRE");
        panel(3, y, w, 12, N(0)); if (au_paused) { rect(7, y + 3, 2, 6, Y(6)); rect(11, y + 3, 2, 6, Y(6)); } else for (int i = 0; i < 4; i++) rect(7 + i, y + 3 + i, 1, 7 - 2 * i, Y(6));
        text3(17, y + 3, t, N(7)); text3(3 + w - 4 - w3("< >"), y + 3, "< >", N(4));
        int ms = now.ms > 0 ? now.ms : 0, p = au_pos(); rect(17, y + 9, w - 34, 1, N(1)); if (ms) rect(17, y + 9, (w - 34) * (p < ms ? p : ms) / ms, 1, A(5));
    }
    panel(SW - 49, 14, 46, 24, N(0)); sprintf(b, "%3d", (int)(car_kmh + .5f)); seg7(SW - 46, 18, 10, 16, 2, b, al ? R(6) : L_HOT, N(1)); text3(SW - 9, 20, "K", N(4)); text3(SW - 9, 27, "H", N(4));
    if (limit) limit_sign(SW - 13, 49, limit, al);

menus:
    if (!map_ok) { panel(20, 50, 200, 40, N(1)); text8(30, 56, "Aucune carte", Y(6)); text3(30, 68, "CREE-LA SUR PC : TOOLS/MAKE_MAP.PY", N(6)); text3(30, 76, "PUIS COPIE-LA DANS PROBE/MAPS/", N(6)); }
    if (menu) { dither(0, 11, SW, SH - 11, K); scr_menu(hit, rep); }
    else if (ask) {
        confirm_t--; panel(34, 60, 172, 26, N(1)); text8(42, 65, "Couper le guidage ?", N(7)); text3(42, 77, "X OUI     O NON", Y(6));
        if (hit & B_X) { guide_end(); confirm_t = 0; } else if (hit & B_O) confirm_t = 0;
    } else if (trace && hit & (B_O | B_X)) trace_ferme();
    else if (hit & B_TRI) { menu = 1; mcur = mtop = 0; }
    else if (hit & B_O && ((rt_state == RT_OK && !apercu) || (attend_gps && cfg.going && rt_state == RT_NONE))) confirm_t = 240;
}

// ---------- tableau de bord ----------
static void dial(int cx, int cy, int r, int max, int step, int lab, int div, float v, int red, int lit) {   // cadran a aiguille, facon combine Ford
    char b[16]; circle(cx, cy, r + 2, K); circle(cx, cy, r + 1, N(3)); circle(cx, cy, r - 1, N(1)); circle(cx, cy, r - 3, K);
    for (int k = 0; k <= max; k += step) {
        float a = (-225 + k * 270.0f / max) / 57.29578f, c = cosf(a), s = sinf(a); int big = k % (2 * step) == 0, i0 = big ? r - 11 : r - 8;
        line(cx + c * i0, cy + s * i0, cx + c * (r - 5), cy + s * (r - 5), big ? 2 : 1, !lit ? N(2) : k >= red ? R(5) : A(6));
        if (k % lab == 0) { sprintf(b, "%d", k / div); text3(cx + c * (r - 17) - w3(b) / 2, cy + s * (r - 17) - 2, b, lit ? A(6) : N(2)); }
    }
    float a = (-225 + (v > max ? max : v) * 270 / max) / 57.29578f, c = cosf(a), s = sinf(a);
    short q[6] = {cx + c * (r - 9), cy + s * (r - 9), cx - s * 3 - c * 8, cy + c * 3 - s * 8, cx + s * 3 - c * 8, cy - c * 3 - s * 8};
    poly(q, 3, lit ? R(5) : R(2)); line(cx, cy, q[0], q[1], 2, lit ? Y(4) : R(2)); circle(cx, cy, 6, N(2)); circle(cx, cy, 4, N(1));
}
static void scr_journal(int hit, int rep) {
    static int cur, top; char b[64]; int y, m, d, y1, m1, d1, tot = 0; const int rows = 4; move(&cur, &top, ntrips, rows, rep & (B_UP | B_DOWN));
    if (hit & B_X && ntrips) { if (trace_ouvre(&trips[cur])) { scr = S_MAP; menu = search_on = 0; return; } ui_toast("Pas de trace", cfg.trace ? "CE TRAJET N'A PAS ETE ENREGISTRE" : "A ACTIVER DANS REGLAGES"); }
    jr_date(jr_now(), &y1, &m1, &d1); for (int i = 0; i < ntrips; i++) { jr_date(trips[i].t0, &y, &m, &d); if (y == y1 && m == m1) tot += trips[i].m; }
    grid_bg(); sprintf(b, "CE MOIS %d KM  X : TRACE SUR LA CARTE", tot / 1000); header("JOURNAL", b);
    if (!ntrips) { text8(20, 60, "Aucun trajet", N(6)); text3(20, 74, "ILS S'INSCRIVENT TOUT SEULS QUAND TU ROULES AVEC LE GPS", N(4)); }
    for (int i = 0; i < rows && top + i < ntrips; i++) {
        const Trip *t = &trips[top + i]; int q = 26 + i * 27, on = top + i == cur, mn = t->s / 60; jr_date(t->t0, &y, &m, &d);
        panel(2, q, 231, 25, on ? N(2) : N(1)); rect(4, q + 2, 3, 21, on ? Y(5) : A(3));
        sprintf(b, "%02d/%02d %02d:%02d", d, m, t->t0 / 60 % 24, t->t0 % 60); text3(11, q + 5, b, on ? Y(6) : B(5));
        sprintf(b, "%d.%d KM", t->m / 1000, t->m / 100 % 10); text8(64, q + 3, b, N(7));
        if (mn >= 60) sprintf(b, "%d H %02d", mn / 60, mn % 60); else sprintf(b, "%d MIN", mn); text3(134, q + 5, b, N(6));
        sprintf(b, "MOY %d  MAX %d", t->s ? (int)(t->m * 3.6f / t->s + .5f) : 0, t->max); text3(229 - w3(b), q + 5, b, N(5));
        snprintf(b, 54, "%s > %s", t->a[0] ? t->a : "?", t->b[0] ? t->b : "?"); text3(11, q + 15, b, N(4 + on));
    }
    scrollbar(26, 106, ntrips, rows, top);
}
static void gros_bord(int cs, float chrono) {
    static const char *dn[8] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"}; char b[64]; int al = limit && car_kmh > limit + 3; gros_ici = 1; rect(0, 11, SW, SH - 11, N(0));
    sprintf(b, "%3d", (int)(car_kmh + .5f)); seg7(8, 16, 44, 54, 8, b, gps.state != GPS_FIX ? L_DIM : al ? R(6) : L_HOT, N(1)); if (limit) limit_gros(202, 36, 19, 1, al);
    if (!zone_ici) text8(186, 62, "KM/H", N(5));
    if (guide_gros(75, 0)) return;
    hline(6, SW - 7, 77, N(2));
    if (gps.state != GPS_FIX) { text8(8, 86, "Pas de position GPS", Y(6)); text3(8, 100, gps_text(b), N(6)); return; }
    sprintf(b, "%d.%d KM", (int)trip_km, (int)(trip_km * 10) % 10); text8(8, 84, "Trajet", N(5)); text_big(8, 95, b, 2, N(7)); text8(184, 84, "Cap", N(5)); text_big(184, 95, dn[(int)(car_hdg / 45 + .5f) & 7], 2, N(7));
    if (cs == 1) strcpy(b, "0-100 : pr\xeat"); else if (cs) sprintf(b, "0-100 : %d.%d s", (int)chrono, (int)(chrono * 10) % 10); else snprintf(b, 29, "%s", street);
    text8(8, 120, b, cs ? Y(6) : B(6));
}
static void scr_dash(int hit, int rep, float dt) {
    static int cs, page, sure; static float chrono; char b[40], val[6][32];
    static const char *labs[2][6] = {{"TRAJET", "V. MAX", "ALTITUDE", "COMPTEUR", "0-100", "RECORD"}, {"MOYENNE", "ROULAGE", "DEPUIS PLEIN", "AUTONOMIE", "RESTE", "CONSO"}}, *dn[8] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"};
    if (hit & B_LEFT) au_next(-1);
    if (hit & B_RIGHT) au_next(1);
    if (hit & B_SQ) { trip_km = max_kmh = trip_s = 0; cs = 0; }
    if (hit & B_TRI) page = (page + 1) % 3;
    if (sure > 0) sure--;
    if (page == 2) { scr_journal(hit, rep); return; }
    if (hit & B_X && page) { if (sure) { cfg.fuelm = sure = 0; ui_toast("Plein not\xe9", "AUTONOMIE REMISE A ZERO"); cfg_save(); } else sure = 200; }
    if (hit & B_X && !page) cs = cs == 1 ? 0 : 1;                       // chrono arme : part tout seul au demarrage
    if (cs == 1) { chrono = 0; if (gps.speed >= 4) cs = 2; }
    else if (cs == 2) { chrono += dt; if (gps.speed >= 100) { cs = 3; if (!cfg.best || chrono < cfg.best) { cfg.best = chrono; cfg_save(); } au_beep(1); } else if (chrono > 60) cs = 0; }

    if (grand && !page) { gros_bord(cs, chrono); return; }
    grid_bg();
    int cx = 64, cy = 74; dial(cx, cy, 54, 220, 10, 40, 1, car_kmh, 130, 1);
    sprintf(b, "%3d", (int)(car_kmh + .5f)); rect(cx - 21, cy + 15, 43, 21, L_BG); seg7(cx - 18, cy + 17, 11, 17, 2, b, L_HOT, L_OFF); text3(cx - 7, cy + 39, "KM/H", N(4));

    panel(128, 14, 108, 18, N(0)); clip_set(130, 16, 234, 30);   // boussole defilante
    for (int d = -50; d <= 50; d += 5) {
        int h = ((int)(car_hdg / 5) * 5 + d + 720) % 360, x = 182 + (d - (car_hdg - (int)(car_hdg / 5) * 5)) * 1.3f;
        if (h % 45 == 0) { const char *n = dn[h / 45]; text3(x - w3(n) / 2, 18, n, h ? N(6) : R(6)); }
        rect(x, 26, 1, h % 15 ? 2 : 4, N(4));
    }
    clip_reset(); for (int k = 0; k < 3; k++) hline(182 - k, 182 + k, 28 + k, Y(6));

    float best = cfg.best, range = cfg.tank * 1000.0f / cfg.conso - cfg.fuelm / 1000.0f, left = cfg.tank - cfg.fuelm / 1e6f * cfg.conso; if (range < 0) range = 0; if (left < 0) left = 0;
    sprintf(val[0], "%d.%d KM", (int)trip_km, (int)(trip_km * 10) % 10); sprintf(val[1], "%d KM/H", (int)max_kmh);
    sprintf(val[2], "%d M", (int)gps.alt); sprintf(val[3], "%d KM", (int)cfg.odo);
    if (cs == 1) strcpy(val[4], "PRET !"); else if (cs) sprintf(val[4], "%d.%d S", (int)chrono, (int)(chrono * 10) % 10); else strcpy(val[4], "X : ARMER");
    if (best) sprintf(val[5], "%d.%d S", (int)best, (int)(best * 10) % 10); else strcpy(val[5], "--.-");
    if (page) {
        int s = trip_s; sprintf(val[0], "%d KM/H", s > 5 ? (int)(trip_km * 3600 / s + .5f) : 0); sprintf(val[1], s >= 3600 ? "%d H %02d" : "%d MIN", s >= 3600 ? s / 3600 : s / 60, s / 60 % 60);
        sprintf(val[2], "%d KM", cfg.fuelm / 1000); sprintf(val[3], "%d KM", (int)range); sprintf(val[4], "%d L", (int)(left + .5f)); sprintf(val[5], "%d.%d L/100", cfg.conso / 10, cfg.conso % 10);
    }
    const char **lab = labs[page];
    for (int i = 0; i < 6; i++) {
        int x = 128 + i % 2 * 55, y = 35 + i / 2 * 20;
        rect(x, y, 53, 18, N(1)); hline(x, x + 52, y, N(3)); rect(x, y, 2, 18, A(5));
        text3(x + 5, y + 4, lab[i], N(4)); text3(x + 5, y + 11, val[i], !page && i == 4 && cs == 1 && T / 15 & 1 ? Y(7) : N(7));
    }
    panel(128, 96, 108, 37, N(0));
    if (page) {                                                // jauge d'essence, estimee d'apres les kilometres GPS
        int w = left * 80 / cfg.tank, lo = range < 60; if (w > 80) w = 80;
        spr_tint(&spr_ic_fuel, 133, 100, lo && T / 20 & 1 ? R(6) : Y(6), N(2), 0, 1);
        rect(149, 102, 82, 8, K); for (int q = 0; q < w; q += 5) rect(150 + q, 103, 4, 6, lo ? R(5) : G(5));
        text3(149, 112, "E", R(6)); text3(188, 112, "1/2", N(4)); text3(228, 112, "F", N(5));
        text3(133, 123, sure ? "X ENCORE : CONFIRMER" : "X : J'AI FAIT LE PLEIN", sure ? Y(7) : N(5)); return;
    }
    if (gps.state == GPS_FIX || gps.state == GPS_SEARCH) {
        sprintf(b, "SATELLITES %d/%d", gps.nused, gps.nsat); text3(132, 100, b, gps.state == GPS_FIX ? G(6) : Y(6));
        for (int i = 0; i < gps.nsat && i < 12; i++) {
            int h = gps.sat[i].snr * 14 / 50, x = 133 + i * 8; if (h > 14) h = 14;
            rect(x, 123 - h, 6, h, gps.sat[i].used ? G(4) : N(3)); hline(x, x + 5, 123 - h, G(6));
            sprintf(b, "%d", gps.sat[i].id); if (gps.sat[i].id < 10 || gps.nsat < 8) text3(x + (gps.sat[i].id < 10), 126, b, N(4));
        }
    } else {
        char l[27]; snprintf(l, 26, "%s", gps_text(b)); text3(132, 101, l, R(6));
        text3(132, 112, cfg.gps == 1 ? "BRANCHE LE PSP-290 SUR" : "ACTIVE LE GPS DANS", N(5)); text3(132, 119, cfg.gps == 1 ? "LA PRISE USB DU HAUT" : "L'ONGLET REGLAGES", N(5));
    }
}

// ---------- curseurs verticaux, facon egaliseur d'autoradio ----------
static int faders(const char *title, const char *aide, int n, const char **lab, int *v, const int *lo, const int *hi, const int *st, int x0, int w, int hit, int rep) {   // renvoie 1 si une valeur a change
    static int c; int old, y0 = 34, h = 74; char b[12]; if (c >= n) c = 0;
    if (rep & B_LEFT) c = (c + n - 1) % n; if (rep & B_RIGHT) c = (c + 1) % n;
    old = v[c]; if (rep & B_UP) v[c] += st[c]; if (rep & B_DOWN) v[c] -= st[c]; if (hit & B_SQ && lo[c] < 0) v[c] = 0;
    if (v[c] > hi[c]) v[c] = hi[c]; if (v[c] < lo[c]) v[c] = lo[c];
    header(title, aide);
    for (int i = 0; i < n; i++) {
        int x = x0 + w * (2 * i + 1) / (2 * n), on = i == c, y = y0 + h - 1 - (v[i] - lo[i]) * (h - 1) / (hi[i] - lo[i]), z = lo[i] < 0 ? y0 + h / 2 : y0 + h - 1;
        for (int k = 0; k <= 10; k++) hline(x - 9, x - 6, y0 + k * (h - 1) / 10, k % 5 ? N(2) : N(4));
        rect(x - 2, y0 - 2, 5, h + 4, K); rect(x - 1, y < z ? y : z, 3, abs(z - y) + 1, on ? A(5) : A(3));
        panel(x - 8, y - 4, 17, 9, on ? A(3) : N(2)); hline(x - 6, x + 6, y, on ? Y(6) : N(6));
        sprintf(b, lo[i] < 0 && v[i] > 0 ? "+%d" : "%d", v[i]); text3(x - w3(b) / 2, y0 - 8, b, on ? Y(6) : N(5)); text3(x - w3(lab[i]) / 2, y0 + h + 5, lab[i], on ? N(7) : N(4));
    }
    return v[c] != old;
}
static int scr_eq(int hit, int rep) {                          // 0 : termine
    static const char *lab[5] = {"100", "250", "1K", "3K5", "8K"}; static const int lo[5] = {-12, -12, -12, -12, -12}, hi[5] = {12, 12, 12, 12, 12}, st[5] = {1, 1, 1, 1, 1}; int v[5]; char b[40];
    if (hit & (B_O | B_X)) return 0;
    if (hit & B_TRI) au_set_eq(cfg.eq + 1);
    for (int i = 0; i < 5; i++) v[i] = au_band(cfg.eq, i);
    grid_bg(); if (faders("EGALISEUR", "CARRE : 0   O RETOUR", 5, lab, v, lo, hi, st, 4, 150, hit, rep)) { memcpy(cfg.band, v, sizeof v); au_set_eq(6); }
    panel(160, 28, 74, 100, N(0)); text3(166, 34, "REGLAGE", N(4)); text8(166, 42, eq_names[cfg.eq], Y(6)); text3(166, 54, "TRIANGLE : +", N(5));
    for (int i = 0; i < 8; i++) { int n = (band[i * 2] + band[i * 2 + 1]) * 12; for (int j = 0; j < 24; j++) rect(166 + i * 8, 122 - j * 2, 7, 1, j < n ? j > 18 ? R(5) : j > 13 ? Y(5) : G(5) : N(1)); }
    return 1;
}

static int scr_paint(int hit, int rep) {                       // 0 : termine
    static const char *lab[3] = {"TEINTE", "SATUR.", "LUMIN."}; static const int lo[3] = {0, 0, 10}, hi[3] = {359, 100, 100}, st[3] = {3, 2, 2};
    if (hit & (B_O | B_X)) return 0;
    grid_bg(); if (faders("PEINTURE", "O RETOUR", 3, lab, cfg.hsv, lo, hi, st, 0, 78, hit, rep)) gfx_set_look(cfg.theme, cfg.car, isnight);
    panel(80, 28, 156, 102, K); clip_set(82, 30, 234, 128); rect(82, 30, 152, 66, isnight ? N(0) : W(6)); rect(82, 96, 152, 34, isnight ? K : W(5)); glow(158, 70, 84, isnight ? N(1) : W(7), 12);
    clip_set(82, 30, 234, 96); glow(158, 70, 84, isnight ? N(1) : W(7), 12); clip_set(82, 30, 234, 128); spr(&spr_av_0, 70, 45); text3(86, 120, "COMPARE AVEC TA CARROSSERIE", isnight ? N(4) : N(2)); clip_reset();
    return 1;
}

// ---------- reglages ----------
static void scr_help(void) {
    static const char *h[][2] = {{"L / R", "CHANGER D'ECRAN"}, {"START", "LECTURE / PAUSE PARTOUT"}, {"SELECT", "ECRAN DE NUIT (SUR K7 : DECOR)"}, {"K7", "GAUCHE DROITE : PISTE (LONG : AVANCE)"}, {"", "ROND : FAVORI     CARRE : ALEATOIRE"},
        {"CARTE", "HAUT BAS : ZOOM   STICK : EXPLORER"}, {"", "X : RECENTRER     CARRE : 2D / MODE 7"}, {"", "TRIANGLE : MENU   ROND : FIN GUIDAGE"}, {"BORD", "X : CHRONO 0-100  CARRE : ZERO"}, {"", "TRIANGLE : MOYENNE, PUIS JOURNAL (X : TRACE)"}};
    grid_bg(); header("AIDE", "O RETOUR");
    for (int i = 0; i < 10; i++) { text3(6, 30 + i * 10, h[i][0], Y(6)); text3(38, 30 + i * 10, h[i][1], N(6)); }
}
static void scr_diag(int hit) {
    char b[48]; const int x = 130; if (hit & B_X) { ui_loading("DIAGNOSTIC GPS"); diag_open(); } else if (hit & B_O) { diag_close(); return; }
    int p = diag_phase(), vu = gps.state == GPS_SEARCH || gps.state == GPS_FIX, s = diag_s();
    grid_bg(); header("DIAGNOSTIC GPS", "X RELANCER   O RETOUR"); panel(4, 27, 118, 69, N(0)); panel(126, 27, 110, 69, N(0));
    for (int i = 0; i < NETAPE; i++) {
        int f = i < diag.fait, ok = f && etape_ok(i), y = 31 + i * 9; text3(9, y, gps_etape[i], f ? N(7) : N(4)); if (ok) strcpy(b, "OK"); else if (f) sprintf(b, "%08X", diag.code[i]); else strcpy(b, "-");
        text3(117 - w3(b), y, b, ok ? G(6) : f ? R(6) : N(4));
    }
    static const char *la[4] = {"PSP-290", "SATELLITES", "SIGNAL MAX", "POSITION"};
    for (int i = 0; i < 4; i++) {
        int ok = i == 0 ? vu : i == 1 ? gps.nsat > 0 : i == 2 ? diag.snrmax > 0 : p == DG_OK; text3(x, 31 + i * 9, la[i], N(5));
        if (!i) strcpy(b, vu ? "RECONNU" : gps.state == GPS_NODEV ? "ABSENT" : "..."); else if (i == 1) sprintf(b, "%d / %d", gps.nused, gps.nsat); else if (i == 2) sprintf(b, "%d", diag.snrmax); else if (ok) sprintf(b, "EN %d S", diag.t_fix); else sprintf(b, "%d:%02d", s / 60, s % 60);
        text3(231 - w3(b), 31 + i * 9, b, ok ? G(6) : Y(6));
    }
    for (int i = 0; i < gps.nsat && i < 12; i++) { int h = gps.sat[i].snr * 22 / 50; h = h > 22 ? 22 : h < 1 ? 1 : h; rect(x + i * 8, 92 - h, 6, h, gps.sat[i].used ? G(5) : N(3)); }
    panel(4, 99, 232, 33, p == DG_OK ? G(1) : p == DG_ERREUR || p == DG_ABSENT ? R(1) : N(1)); text3(9, 103, diag_avis(0), N(7)); text3(9, 111, diag_avis(1), Y(6)); text3(9, 123, "RAPPORT : DIAGNOSTIC.TXT, DANS LE DOSSIER DE L'APPLI", N(5));
}
static void demo_go(int k); static int rub_tab;
static int scr_prenom(int hit, int rep) {                       // 0 : termine
    static Kb k = {"", 0, 0, 0, 0, 0, 1}; static int ouvert;
    if (!ouvert) { ouvert = 1; snprintf(k.q, sizeof k.q, "%s", cfg.prenom); k.focus = 0; k.kx = k.ky = 0; }
    k.n = 1; if (!kb_input(&k, hit, rep)) { ouvert = 0; return 0; }          // rond : sans changer
    if (k.focus) { snprintf(cfg.prenom, sizeof cfg.prenom, "%s", k.q); cfg_save(); ouvert = 0; ui_toast(cfg.prenom[0] ? "Message d'accueil" : "Sans message", cfg.prenom[0] ? cfg.prenom : "PLUS DE PRENOM AU DEMARRAGE"); return 0; }
    kb_draw(&k, "TON PRENOM", "", ""); header("TON PRENOM", "CARRE EFFACER  TRIANGLE VALIDER"); text3(94, 30, "AFFICHE AU DEMARRAGE :", N(5)); text3(94, 40, "BONJOUR, BONSOIR SELON L'HEURE", N(4));
    text3(94, 56, "> : VALIDER", Y(6)); text3(94, 64, "CARRE : EFFACER", N(5)); text3(94, 72, "O : ANNULER", N(5)); return 1;
}
static void accueil(void) {
    ScePspDateTime d; heure(&d); char a[48], p[24]; int h = d.hour;
    snprintf(p, sizeof p, "%s", cfg.prenom); for (int i = 1; p[i]; i++) if (p[i] >= 'A' && p[i] <= 'Z' && p[i - 1] != ' ' && p[i - 1] != '-') p[i] += 32;   // PIERRICK : Pierrick
    snprintf(a, sizeof a, "%s%s%s", h >= 5 && h < 18 ? "Bonjour" : h >= 18 && h < 23 ? "Bonsoir" : "Bonne nuit", p[0] ? " " : "", p);
    ui_toast(a, h >= 23 || h < 5 ? "PRUDENCE SUR LA ROUTE" : "BONNE ROUTE EN PROBE");
}
int ui_eco(void) {
    int bat = scePowerIsBatteryExist() ? scePowerGetBatteryLifePercent() : 100;
    eco_on = cfg.eco == 2 || (cfg.eco == 1 && !scePowerIsPowerOnline() && bat >= 0 && bat < (eco_on ? 33 : 30)); return eco_on;
}
enum { O_CAR, O_PAINT, O_THEME, O_NIGHT, O_SCENE, O_METEO, O_FACADE, O_SCAN, O_EQ, O_FADER, O_FONDU, O_LOUD, O_SHUF, O_REP, O_LRC, O_GROS, O_ECRAN, O_AUTO, O_OFF, O_GPS, O_DIAG, O_MAP, O_VIEW, O_ALERT, O_ZONE, O_PAUSE, O_TRACE, O_BEEP, O_CONSO, O_TANK, O_ODO, O_HELP, O_DTOUR, O_DTRAJ, O_DVOIX, O_DALERT, O_DCONTACT, O_DVEILLE, O_DINTRO, O_PRENOM, O_ECO,
       O_DEPART, O_VVOL, O_AIDE, O_RAPPORT, O_USINE, O_SAT, NOPT };
static int aide_voulue(void) { return cfg.aide == 2 || (cfg.aide == 1 && cfg.jours <= 5); }
static void scr_rapport(int hit) {                              // les derniers soucis notes dans rapport.txt
    static char l[7][100]; static int n, lu; char b[64];
    if (!lu) { n = rapport_lis(l, 7); lu = 1; rapport_n = 0; }
    if (hit & B_SQ) { rapport_efface(); n = 0; }
    if (hit & (B_O | B_X)) { lu = 0; vrap = 0; return; }
    grid_bg(); header("RAPPORT", n ? "CARRE EFFACER   O RETOUR" : "O RETOUR");
    if (!n) { text8(20, 52, "Aucun probl\xe8me not\xe9", G(6)); text3(20, 66, "LA PSP NOTE ICI CE QUI S'EST MAL PASSE :", N(5)); text3(20, 74, "MORCEAU ILLISIBLE, CARTE ABIMEE, GPS...", N(5)); }
    for (int i = 0; i < n; i++) {                              // date au-dessus, message dessous ; la ligne lue reste intacte d'une image a l'autre
        char d[24] = "", *m = strstr(l[i], "  "); int y = 26 + i * 14;
        if (m) { int k = m - l[i] < 23 ? m - l[i] : 23; memcpy(d, l[i], k); d[k] = 0; m += 2; } else m = l[i];
        text3(6, y, d, N(4)); snprintf(b, 58, "%s", m); text3(6, y + 6, b, N(7));
    }
    rect(0, 125, SW, 11, K); text3(4, 128, "FICHIER RAPPORT.TXT DANS PSP/GAME/PROBE", N(4));
}
static void scr_set(int hit, int rep, float dt_) {
    static int cur, top, help, sure, sure_id, sub;
    static const char *lab[NOPT] = {"Couleur Probe", "Peinture perso", "Cadrans", "\xc9" "clairage", "D\xe9" "cor K7", "Ambiance", "Fa\xe7" "ade", "Lignes CRT", "Son", "\xc9galiseur", "Fondu", "Volume route", "Lecture al\xe9" "atoire", "R\xe9p\xe9tition", "Paroles", "Gros affichage", "\xc9" "cran de veille", "D\xe9marrage auto", "Arr\xeat contact coup\xe9",
        "Source GPS", "Diagnostic GPS", "Carte", "Vue carte", "Alerte vitesse", "Zones de danger", "Rappel de pause", "Trace du trajet", "Guidage sonore", "Consommation", "R\xe9servoir", "Compteur \xe0 z\xe9ro", "Aide", "Visite guid\xe9" "e", "Trajet simul\xe9", "\xc9" "couter la voix", "Alertes", "Contact coup\xe9", "\xc9" "cran de veille", "Revoir le lancement", "Message d'accueil", "Mode \xe9" "co",
        "\xc9" "cran de d\xe9part", "Volume de la voix", "Aide des touches", "Rapport de probl\xe8mes", "R\xe9glages d'usine", "Vue satellite"};
    static const char *th[4] = {"VERT", "AMBRE", "ROUGE", "BLEU"}, *ca[7] = {"ROUGE", "BLANC", "NOIR", "BLEU", "VERT", "ARGENT", "PERSO"}, *me[5] = {"STUDIO", "REFLETS", "PLUIE", "NEIGE", "BROUILLARD"}, *pa[3] = {"NON", "BANDEAU", "PLEIN ECRAN"}, *ec[4] = {"NON", "2 MIN", "5 MIN", "10 MIN"}, *fa[3] = {"FORD", "ALU", "NEON"}, *gu[3] = {"MUET", "BIPS", "VOIX"},
        *const *ni = nuits, *sc[NSCENE] = {"ARRIERE", "PROFIL", "CASSETTE", "PLATEAU", "INTERIEUR", "OSCILLOSCOPE", "PLASMA", "BARRES"}, *gr[3] = {"NON", "EN ROULANT", "TOUJOURS"}, *oo[2] = {"NON", "OUI"}, *rp[3] = {"NON", "TOUT", "1 TITRE"}, *gp[3] = {"COUPE", "PSP-290", "DEMO"}, *ec2[3] = {"NON", "BATTERIE < 30%", "TOUJOURS"},
        *dep[4] = {"K7", "CARTE", "BORD", "LE DERNIER"}, *vv[5] = {"TRES BAS", "BAS", "NORMAL", "FORT", "TRES FORT"}, *ai[3] = {"NON", "5 PREMIERS JOURS", "TOUJOURS"};
    set_dans = diag_on || vrap || help || sub;
    if (diag_on) { scr_diag(hit); return; }
    if (vrap) { scr_rapport(hit); return; }
    if (help) { scr_help(); if (hit & (B_O | B_X)) help = 0; return; }
    if (sub) { if (!(sub == 1 ? scr_eq(hit, rep) : sub == 3 ? scr_prenom(hit, rep) : scr_paint(hit, rep))) sub = 0; return; }
    // rubriques : triangle suivante, carre precedente ; chaque rubrique garde sa ligne
    // l'essentiel d'abord ; ce qui sert rarement est dans PLUS
    static const signed char rub[5][16] = {{O_CAR, O_PAINT, O_NIGHT, O_THEME, O_SCENE, O_METEO, O_FACADE, O_PRENOM, O_DEPART, -1}, {O_EQ, O_FADER, O_LOUD, O_SHUF, O_REP, O_LRC, -1},
        {O_GPS, O_MAP, O_VIEW, O_SAT, O_BEEP, O_VVOL, O_GROS, O_ALERT, O_ZONE, O_PAUSE, -1},
        {O_AIDE, O_HELP, O_ECRAN, O_AUTO, O_OFF, O_ECO, O_FONDU, O_TRACE, O_DIAG, O_CONSO, O_TANK, O_ODO, O_SCAN, O_RAPPORT, O_USINE, -1},
        {O_DTOUR, O_DTRAJ, O_DVOIX, O_DALERT, O_DCONTACT, O_DVEILLE, O_DINTRO, -1}};
    static const char *rnom[5] = {"VOITURE", "SON", "GPS", "PLUS", "DEMO"}; static int rc[5], rt[5]; int tab = rub_tab;
    if (hit & (B_TRI | B_SQ)) { rc[tab] = cur; rt[tab] = top; rub_tab = tab = (tab + (hit & B_TRI ? 1 : 4)) % 5; cur = rc[tab]; top = rt[tab]; sure = 0; }
    if (rep & (B_UP | B_DOWN)) sure = 0;
    int nr = 0; while (rub[tab][nr] >= 0) nr++;
    int d = rep & B_RIGHT || hit & B_X ? 1 : rep & B_LEFT ? -1 : 0;
    move(&cur, &top, nr, 8, rep & (B_UP | B_DOWN));
    int id = rub[tab][cur];
    if (d) switch (id) {
        case O_THEME: cfg.theme = (cfg.theme + d + 4) % 4; break;
        case O_CAR: cfg.car = (cfg.car + d + 7) % 7; break;
        case O_PAINT: if (hit & B_X) { sub = 2; cfg.car = 6; } break;
        case O_METEO: cfg.meteo = (cfg.meteo + d + 5) % 5; break;
        case O_FACADE: cfg.facade = (cfg.facade + d + 3) % 3; break;
        case O_FADER: if (hit & B_X) sub = 1; break;
        case O_FONDU: cfg.fondu += d; if (cfg.fondu < 0) cfg.fondu = 0; if (cfg.fondu > 6) cfg.fondu = hit & B_X ? 0 : 6; break;
        case O_NIGHT: cfg.night = (cfg.night + d + 5) % 5; break;
        case O_SCENE: cfg.scene = (cfg.scene + d + NSCENE) % NSCENE; break;
        case O_SCAN: cfg.scan ^= 1; break;
        case O_EQ: au_set_eq(cfg.eq + d); break;
        case O_LOUD: cfg.loud ^= 1; break;
        case O_OFF: cfg.autooff ^= 1; break;
        case O_CONSO: cfg.conso += d; if (cfg.conso < 40) cfg.conso = 40; if (cfg.conso > 200) cfg.conso = 200; break;
        case O_TANK: cfg.tank += d; if (cfg.tank < 30) cfg.tank = 30; if (cfg.tank > 90) cfg.tank = 90; break;
        case O_SHUF: cfg.shuffle ^= 1; au_reshuffle(); break;
        case O_REP: cfg.repeat = (cfg.repeat + d + 3) % 3; break;
        case O_AUTO: cfg.autoplay ^= 1; break;
        case O_LRC: cfg.paroles = (cfg.paroles + d + 3) % 3; break;
        case O_GROS: cfg.gros = (cfg.gros + d + 3) % 3; break;
        case O_DIAG: if (hit & B_X) { guide_end(); ui_loading("DIAGNOSTIC GPS"); diag_open(); } break;
        case O_ECRAN: cfg.ecran = (cfg.ecran + d + 4) % 4; break;
        case O_ZONE: cfg.zones ^= 1; break;
        case O_PAUSE: cfg.pause ^= 1; break;
        case O_TRACE: cfg.trace ^= 1; break;
        case O_GPS: demo_gps = -1; guide_end(); cfg.gps = (cfg.gps + d + 3) % 3; ui_loading("GPS"); gps_stop(); gps_start(); break;
        case O_MAP: guide_end(); panning = 0; ui_loading("LECTURE DE LA CARTE"); map_list_next(d); gps_start(); break;
        case O_VIEW: cfg.mode7 ^= 1; break;
        case O_SAT: vue_sat(); break;
        case O_ALERT: cfg.alert ^= 1; break;
        case O_BEEP: { int g = ((cfg.beep ? 1 + cfg.voix : 0) + d + 3) % 3; cfg.beep = g > 0; cfg.voix = g == 2; if (g == 2) dire(V_200, V_DROITE, 1); else au_beep(1); break; }
        case O_ODO: if (hit & B_X) { if (sure > 0 && sure_id == id) { cfg.odo = 0; cfg.odom = 0; sure = 0; } else { sure = 200; sure_id = id; } } break;
        case O_USINE: if (hit & B_X) { if (sure > 0 && sure_id == id) {
                int g = cfg.gps, sh = cfg.shuffle; sure = 0; demo_gps = -1; cfg_usine(); au_set_eq(cfg.eq); if (sh != cfg.shuffle) au_reshuffle(); isnight = ui_is_night(); gfx_set_look(cfg.theme, cfg.car, isnight);
                if (g != cfg.gps) { guide_end(); ui_loading("GPS"); gps_stop(); gps_start(); } cfg_save(); ui_toast("R\xe9glages d'usine", "LIEUX, COMPTEURS ET MUSIQUE GARDES");
            } else { sure = 200; sure_id = id; } } break;
        case O_DEPART: cfg.depart = (cfg.depart + d + 4) % 4; break;
        case O_VVOL: cfg.voixvol += d; if (cfg.voixvol < 0) cfg.voixvol = 0; if (cfg.voixvol > 4) cfg.voixvol = hit & B_X ? 0 : 4;
            if (!au_say(V_200, V_DROITE)) ui_toast(cfg.beep && cfg.voix ? "Voix absente" : "Voix coup\xe9" "e", cfg.beep && cfg.voix ? "COPIE VOIX.BIN DANS PSP/GAME/PROBE" : "GUIDAGE SONORE : CHOISIS VOIX"); break;
        case O_AIDE: cfg.aide = (cfg.aide + d + 3) % 3; aide_scr = scr; aide_t = aide_voulue() ? 360 : 0; break;
        case O_RAPPORT: if (hit & B_X) vrap = 1; break;
        case O_HELP: if (hit & B_X) help = 1; break;
        case O_PRENOM: if (hit & B_X) sub = 3; break;
        case O_ECO: cfg.eco = (cfg.eco + d + 3) % 3; break;
        case O_DTOUR: case O_DTRAJ: case O_DVOIX: case O_DALERT: case O_DCONTACT: case O_DVEILLE: case O_DINTRO: if (hit & B_X) { cfg_save(); demo_go(id - O_DTOUR + 1); } break;
    }
    phare += isnight ? dt_ * 1.1f : -dt_ * 1.1f; phare = phare < 0 ? 0 : phare > 1 ? 1 : phare;
    if (d && id <= O_NIGHT) isnight = ui_is_night(), gfx_set_look(cfg.theme, cfg.car, ui_is_night());
    char odo[16], con[24], tan[16], fon[16], b[48]; sprintf(fon, cfg.fondu ? "%d S" : "NON", cfg.fondu); if (sure > 0) sure--;
    sprintf(odo, "%d KM", (int)cfg.odo); char rap[16]; if (rapport_n) sprintf(rap, "%d NOUVEAU%s", rapport_n, rapport_n > 1 ? "X" : ""); else strcpy(rap, ">");
    sprintf(con, "%d.%d L/100", cfg.conso / 10, cfg.conso % 10); sprintf(tan, "%d L", cfg.tank);
    const char *v[NOPT] = {ca[cfg.car], ">", th[cfg.theme & 3], ni[cfg.night], sc[cfg.scene], me[cfg.meteo], fa[cfg.facade], oo[cfg.scan], eq_names[cfg.eq], ">", fon, oo[cfg.loud], oo[cfg.shuffle], rp[cfg.repeat], pa[cfg.paroles], gr[cfg.gros], ec[cfg.ecran], oo[cfg.autoplay], oo[cfg.autooff], gp[cfg.gps], ">",
        cfg.map[0] ? cfg.map : "AUCUNE", cfg.mode7 ? "MODE 7" : "2D", oo[cfg.alert], oo[cfg.zones], oo[cfg.pause], oo[cfg.trace], gu[cfg.beep ? 1 + cfg.voix : 0], con, tan, odo, ">", "X", "X", "X", "X", "X", "X", "X", cfg.prenom[0] ? cfg.prenom : "AUCUN", ec2[cfg.eco % 3],
        dep[cfg.depart & 3], vv[cfg.voixvol % 5], ai[cfg.aide % 3], rap, ">", sat_ok ? oo[cfg.sat] : "PAS DE PHOTOS"};
    grid_bg(); header("", "");
    for (int i = 0, x = 3; i < 5; i++) { int w = w8(rnom[i]) + 6; if (i == tab) { rect(x, 12, w, 11, A(3)); hline(x, x + w - 1, 12, A(5)); } text8(x + 3, 13, rnom[i], i == tab ? N(7) : N(4)); x += w + 3; }
    { int x = SW - 11; short t[6] = {x, 20, x + 7, 20, x + 3, 14}; poly(t, 3, B(6)); }
    for (int i = 0; i < 8 && top + i < nr; i++) {
        int k = top + i, o = rub[tab][k], y = 25 + i * 12; list_bar(y, 12, k == cur);
        text8(6, y + 2, lab[o], k == cur ? N(7) : N(5)); snprintf(b, 26, "%s", sure > 0 && o == sure_id ? "X : CONFIRMER" : v[o]); text3(SW - 12 - w3(b), y + 4, b, k == cur ? Y(7) : B(6));
    }
    scrollbar(25, 96, nr, 8, top);
    if (id <= O_NIGHT && id != O_THEME && top == 0) {                                      // garage : apercu en direct
        panel(2, 62, 232, 61, K); clip_set(4, 57, 232, 123); rect(4, 64, 228, 38, isnight ? N(0) : W(6)); rect(4, 102, 228, 21, isnight ? K : W(5));
        clip_set(4, 64, 232, 102); glow(118, 84, 100, isnight ? N(1) : W(7), 12); clip_set(4, 57, 232, 123);
        if (T / 240 & 1) spr(&spr_ar_0, 30, 55); else { spr(phare <= 0 ? &spr_av_0 : phare < .5f ? &spr_av_1 : phare < 1 || !isnight ? &spr_av_2 : &spr_av_3, 30, 55); if (isnight && phare >= 1) { glow(30 + PHARE_AV0X, 55 + PHARE_AV0Y, 10, Y(6), 7); glow(30 + PHARE_AV1X, 55 + PHARE_AV1Y, 10, Y(6), 7); } }
        clip_reset();
    }
    rect(0, 123, SW, 13, K); if (tab == 4) { text3(4, 127, "X : LANCER   UNE TOUCHE ARRETE LA DEMO", Y(6)); return; } text3(4, 127, gps_text(b), gps.state == GPS_FIX ? G(6) : Y(5));
    sprintf(b, "%d IMAGES/S", (int)(fps + .5f)); text3(SW - 4 - w3(b), 127, b, N(4));
}

static void scr_veille(void) {                                  // conduite de nuit : presque rien d'allume
    char b[16]; ScePspDateTime d; heure(&d);
    rect(0, 0, SW, SH, K); sprintf(b, "%02d:%02d", d.hour, d.minute); seg7(75, 46, 18, 34, 3, b, L_DIM, 0);
    if (car_kmh >= 3) { sprintf(b, "%d KM/H", (int)(car_kmh + .5f)); text8((SW - w8(b)) / 2, 92, b, limit && car_kmh > limit + 3 ? R(5) : L_DIM); }
    guide_mini(38, 14, 164);
}
// contact coupe : la prise allume-cigare ne donne plus rien, on previent puis on dort
static float off_s, off_max = 30; static int was_on = -1, resume_play, avale, off_demo;
int ui_power(int hit, float dt) {
    int on = !!scePowerIsPowerOnline();
    if (was_on == 1 && !on && cfg.autooff) { off_s = 30; resume_play = !au_paused; au_paused = 1; veille = 0; }
    was_on = on; if (off_s <= 0) return 0;
    if ((on && !off_demo) || hit) { off_s = 0; off_demo = 0; off_max = 30; avale = hit != 0; if (resume_play) au_paused = 0; resume_play = 0; return 0; }
    off_s -= dt; if (off_s > 0) return 0;
    off_s = 0; if (off_demo) { off_demo = 0; off_max = 30; if (resume_play) au_paused = 0; resume_play = 0; ui_toast("D\xe9mo termin\xe9" "e", "EN VRAI, LA PSP SE SERAIT ENDORMIE"); return 0; } return 1;
}
void ui_resumed(void) { was_on = -1; off_s = 0; if (resume_play) au_paused = 0; resume_play = 0; }
static void power_box(void) {
    if (off_s <= 0) return; char b[40]; dither(0, 0, SW, SH, K); panel(26, 44, 188, 46, N(1)); text8s(34, 50, "Contact coup\xe9", Y(6), K);
    sprintf(b, "MISE EN VEILLE DANS %d S", (int)off_s + 1); text3(34, 64, b, N(7)); text3(34, 74, "UNE TOUCHE POUR CONTINUER", N(5));
    rect(34, 82, 172, 3, N(0)); rect(34, 82, off_s * 172 / off_max, 3, Y(5));
}

// ---------- menu rapide : L et R ensemble, par-dessus n'importe quel ecran ----------
static int rapide, rcur;
static void menu_rapide(int hit, int rep) {
    enum { Q_SON, Q_VOIX, Q_GROS, Q_NUIT, Q_DECOR, Q_ALEA, Q_NOTE, Q_VEILLE, NQ };
    static const char *lab[NQ] = {"Son", "Guidage sonore", "Gros affichage", "\xc9" "clairage", "D\xe9" "cor K7", "Lecture al\xe9" "atoire", "Note du morceau", "\xc9" "cran de nuit"},
        *gu[3] = {"MUET", "BIPS", "VOIX"}, *gr[3] = {"NON", "EN ROULANT", "TOUJOURS"}, *sc[NSCENE] = {"ARRIERE", "PROFIL", "CASSETTE", "PLATEAU", "INTERIEUR", "OSCILLO", "PLASMA", "BARRES"};
    if (rep & B_UP) rcur = (rcur + NQ - 1) % NQ;
    if (rep & B_DOWN) rcur = (rcur + 1) % NQ;
    int d = rep & B_RIGHT || hit & B_X ? 1 : rep & B_LEFT ? -1 : 0;
    if (d) switch (rcur) {
        case Q_SON: au_set_eq((cfg.eq + d + 7) % 7); break;
        case Q_VOIX: { int g = ((cfg.beep ? 1 + cfg.voix : 0) + d + 3) % 3; cfg.beep = g > 0; cfg.voix = g == 2; if (g == 2) dire(V_200, V_DROITE, 1); else if (g) au_beep(1); break; }
        case Q_GROS: cfg.gros = (cfg.gros + d + 3) % 3; break;
        case Q_NUIT: cfg.night = (cfg.night + d + 5) % 5; isnight = ui_is_night(); gfx_set_look(cfg.theme, cfg.car, isnight); break;
        case Q_DECOR: cfg.scene = (cfg.scene + d + NSCENE) % NSCENE; break;
        case Q_ALEA: cfg.shuffle ^= 1; au_reshuffle(); break;
        case Q_NOTE: if (au_index >= 0) lib_note(au_index, hit & B_X && tracks[au_index].note == 5 ? 0 : tracks[au_index].note + d); break;
        case Q_VEILLE: if (hit & B_X) { rapide = 0; veille = 1; cfg_save(); return; } break;
    }
    if (hit & (B_O | B_TRI)) { rapide = 0; cfg_save(); return; }
    const char *v[NQ] = {eq_names[cfg.eq], gu[cfg.beep ? 1 + cfg.voix : 0], gr[cfg.gros], nuits[cfg.night], sc[cfg.scene], cfg.shuffle ? "OUI" : "NON", au_index < 0 ? "-" : "", "X"};
    dither(0, 11, SW, SH - 11, K); panel(36, 18, 168, 112, N(1)); rect(38, 20, 164, 12, A(3)); text8s(42, 22, "MENU RAPIDE", N(7), K);
    for (int i = 0; i < NQ; i++) {
        int y = 33 + i * 11, on = i == rcur; if (on) rect(38, y, 164, 11, B(3));
        text8(42, y + 2, lab[i], on ? N(7) : N(5)); text3(198 - w3(v[i]), y + 3, v[i], on ? Y(7) : Y(5)); if (i == Q_NOTE && au_index >= 0) etoiles(170, y + 3, tracks[au_index].note, 1);
    }
    text3(42, 122, "< > CHANGER    O FERMER", N(4));
}
// ---------- transition : l'ancien ecran glisse, le nouveau arrive ----------
static unsigned char *glisse_old; static int glisse_t, glisse_dir;
enum { GLISSE = 9 };
static void glisse_debut(int dir) {
    if (!glisse_old && !(glisse_old = malloc(STRIDE * SH))) return;
    memcpy(glisse_old, gfx_prev(), STRIDE * SH); glisse_t = GLISSE; glisse_dir = dir;
}
static void glisse(void) {                                     // sous la barre du haut seulement
    if (glisse_t <= 0) return; glisse_t--;
    float k = (float)glisse_t / GLISSE; k = k * k * (3 - 2 * k); int o = (int)(SW * k + .5f); if (o <= 0) return;
    unsigned char row[STRIDE];
    for (int y = 11; y < SH; y++) {
        unsigned char *n = fb + y * STRIDE, *a = glisse_old + y * STRIDE;
        if (glisse_dir > 0) { memcpy(row, a + SW - o, o); memcpy(row + o, n, SW - o); }      // vers la droite de la barre : le nouveau vient de droite
        else { memcpy(row, n + o, SW - o); memcpy(row + SW - o, a, o); }
        memcpy(n, row, SW); if (o > 1 && o < SW - 1) n[glisse_dir > 0 ? o : SW - o] = K;    // trait sombre a la jointure
    }
}

// ---------- demo : tout essayer depuis les reglages, a l'arret ----------
enum { D_TOUR = 1, D_TRAJ, D_VOIX, D_ALERT, D_CONTACT, D_VEILLE, D_INTRO };
static int demo, demo_t, demo_ecran, demo_T; static Config demo_cfg; static int demo_pause;
static void demo_fin(int quoi) {                                // remet les reglages d'avant
    if (demo == D_TOUR || demo == D_VOIX) { cfg.scene = demo_cfg.scene; cfg.meteo = demo_cfg.meteo; cfg.night = demo_cfg.night; cfg.facade = demo_cfg.facade; cfg.gros = demo_cfg.gros; cfg.mode7 = demo_cfg.mode7; cfg.beep = demo_cfg.beep; cfg.voix = demo_cfg.voix;
        isnight = ui_is_night(); gfx_set_look(cfg.theme, cfg.car, isnight); rapide = 0; veille = 0; if (scr != demo_ecran) { scr = demo_ecran; glisse_debut(-1); } }
    if (demo == D_INTRO) { T = demo_T; gfx_fade(1); au_sfx(0); volet = 14; au_paused = demo_pause; }
    demo = 0; if (quoi) ui_toast("Fin de la d\xe9mo", "RETOUR AUX REGLAGES");
}
static void demo_filtre(Config *c) {                            // ce que la demo change pour un moment ne part pas sur la carte memoire
    if (demo == D_TOUR || demo == D_VOIX) { c->scene = demo_cfg.scene; c->meteo = demo_cfg.meteo; c->night = demo_cfg.night; c->facade = demo_cfg.facade; c->gros = demo_cfg.gros; c->mode7 = demo_cfg.mode7; c->beep = demo_cfg.beep; c->voix = demo_cfg.voix; c->dernier = demo_cfg.dernier; }
    if (demo_gps >= 0) { c->gps = demo_gps; c->going = 0; c->nstep = 0; }
}
static void demo_go(int k) {
    demo = k; demo_t = 0; demo_cfg = cfg; demo_ecran = scr;
    if (k == D_TRAJ) {
        demo = 0; if (!map_ok) { ui_toast("Aucune carte", "VOIR LE GUIDE : TOOLS/MAKE_MAP.PY"); return; }
        if (!map_nnodes) { ui_toast("Carte sans routes", "PAS DE GUIDAGE SUR CETTE CARTE"); return; }
        guide_end(); if (cfg.gps != 2) { demo_gps = cfg.gps; cfg.gps = 2; ui_loading("GPS"); gps_stop(); gps_start(); }
        Node *n = &map_nodes[(rand() % 7 + 2) * map_nnodes / 10]; Place p = {n->x, n->y, "D\xe9mo"}; map_street(n->x, n->y, p.name, 28, &(int){0}); if (!p.name[0]) strcpy(p.name, "D\xe9mo");
        start_trip(&p, 1); scr = S_MAP; glisse_debut(1); ui_toast("Trajet simul\xe9", "X : PARTIR   LE GPS REVIENT A LA FIN"); return;
    }
    if (k == D_VOIX) { cfg.beep = cfg.voix = 1; if (!au_say(V_500, V_DROITE)) { demo = 0; cfg.beep = demo_cfg.beep; cfg.voix = demo_cfg.voix; ui_toast("Voix absente", "COPIE VOIX.BIN DANS PSP/GAME/PROBE"); } }
    if (k == D_CONTACT) { demo = 0; off_max = off_s = 10; off_demo = 1; resume_play = !au_paused; au_paused = 1; }
    if (k == D_VEILLE) { demo = 0; veille = 2; }
    if (k == D_INTRO) { demo_T = T; demo_pause = au_paused; au_paused = 1; }
}
static int demo_tick(int hit) {                                 // 1 : la demo dessine toute l'image
    if (!demo) return 0;
    if (hit && demo_t > 10) { demo_fin(1); return demo == D_INTRO; }
    int t = demo_t++;
    if (demo == D_INTRO) { if (t >= ui_boot_len()) { demo_fin(0); return 0; } ui_boot(t); return 1; }
    if (demo == D_VOIX) {                                       // une phrase apres l'autre
        static const signed char ph[][2] = {{V_500, V_DROITE}, {V_200, V_GAUCHE}, {V_FDROITE, V_PUISG}, {V_RP1 + 1, -1}, {V_DEMI, -1}, {V_RECALCUL, -1}, {V_ETAPE, -1}, {V_ARRIVE, -1}, {-2, -2}};
        static int i; if (!t) i = 1;
        if (t > 20 && !au_speaking) { if (ph[i][0] == -2) { demo_fin(1); return 0; } au_say(ph[i][0], ph[i][1]); i++; demo_t = 1; }
        return 0;
    }
    if (demo == D_ALERT) {
        char b[24];
        if (t == 0) { au_beep(2); sprintf(b, "Limite \xe0 %d", 50); ui_toast(b, "ALERTE VITESSE (BIP)"); }
        if (t == 200) { zone_ici = 1; dire(V_ZONE, -1, 1); ui_toast("Zone de danger", "ALERTE A L'ENTREE D'UNE ZONE"); }
        if (t == 420) { zone_ici = 0; dire(V_PAUSE, -1, 1); ui_toast("Pause conseill\xe9" "e", "APRES DEUX HEURES DE CONDUITE"); }
        if (t == 640) { dire(V_PLEIN, -1, 1); ui_toast("Pense au plein", "CARTE > TRIANGLE > LIEUX UTILES"); }
        if (t == 660 + 240) demo_fin(1);
        return 0;
    }
    // visite guidee : 3 secondes par etape
    enum { PAS = 180 }; int e = t / PAS, nouveau = t % PAS == 0;
    if (nouveau) {
        int ec = e <= 12 ? S_K7 : e == 13 ? S_DISC : e <= 15 ? S_MAP : e == 16 ? S_DASH : S_K7;
        rapide = 0; veille = 0; cfg.gros = demo_cfg.gros; cfg.night = demo_cfg.night;
        if (e < 8) cfg.scene = e; else if (e < 13) { cfg.scene = 0; cfg.meteo = e <= 10 ? e - 7 : 0; cfg.facade = e >= 11 ? e - 10 : 0; if (e == 10) cfg.night = 1; }
        else { cfg.meteo = demo_cfg.meteo; cfg.facade = demo_cfg.facade; cfg.scene = demo_cfg.scene; }
        if (e == 14) cfg.mode7 = 0; if (e == 15) cfg.mode7 = 1;
        if (e == 17) cfg.gros = 2; if (e == 18) rapide = 1; if (e == 19) veille = 2;
        if (e == 20) { demo_fin(1); return 0; }
        isnight = ui_is_night(); gfx_set_look(cfg.theme, cfg.car, isnight);
        if (ec != scr) { scr = ec; glisse_debut(1); }
    }
    if (t % PAS == 20) { static const char *nom[20] = {"D\xe9" "cor arri\xe8re", "D\xe9" "cor profil", "Cassette", "Plateau tournant", "Int\xe9rieur", "Oscilloscope", "Plasma", "Barres",
        "Reflets", "Pluie", "Neige, de nuit", "Fa\xe7" "ade alu", "Fa\xe7" "ade n\xe9" "on", "Disques", "Carte 2D", "Carte mode 7", "Tableau de bord", "Gros affichage", "Menu rapide : L + R", "\xc9" "cran de veille"};
        char b[24]; sprintf(b, "VISITE %d / 20", e + 1); ui_toast(nom[e], b); }
    return 0;
}
int ui_etat(int *r) { if (r) *r = rapide * 1000 + rub_tab * 10 + (demo > 0); return scr; }       // pour le banc d'essai
int ui_drapeaux(void) { return (apercu != 0) | (aide_t > 0) << 1 | (attend_gps != 0) << 2 | (vrap != 0) << 3 | (bat_bas != 0) << 4 | (prop_t > 0) << 5 | (prop_t > 0 ? prop_quoi : 0) << 6 | menu << 8; }
int ui_liste(int *sur) { if (sur) *sur = nfuel && fuelr[0]; return menu == 2 ? nfuel : -1; }   // liste de lieux utiles a l'ecran (banc d'essai)
int ui_sauver(void) { int r = sauver; sauver = 0; return r; }   // batterie presque vide : tout ecrire maintenant
static int secours;                                             // demarrage de secours : un message a la place de l'accueil
void ui_secours(const char *morceau) {
    const char *n = strrchr(morceau, '/'); n = n ? n + 1 : morceau; secours = 1;
    rapport("Demarrage de secours : la PSP s'est arretee au lancement d'avant%s%.60s", n[0] ? ", morceau " : "", n);
}
static void horloges(void) {                                    // heure donnee par le GPS ; place sur la carte memoire
    static int vu, plein, n, dire;                              // dire : messages en attente (1 carte pleine, 2 heure corrigee), jamais par-dessus un autre
    if (cfg.gps == 1 && gps.state == GPS_FIX && (!vu || T - vu > 36000)) {     // au premier signal, puis toutes les 10 minutes
        int a[6] = {gps.an, gps.mois, gps.jour, gps.hh, gps.mm, gps.ss}, b[6] = {gps.an, gps.mois, gps.jour, gps.hh, gps.mm, gps.ss};
        if (!memcmp(a, b, sizeof a) && a[0] >= 2024) { vu = T ? T : 1; if (heure_gps(a[0], a[1], a[2], a[3], a[4], a[5])) { dire |= 2; cfg_save(); } }   // deux lectures identiques : le fil du GPS n'ecrivait pas
    }
    if (++n % 18000 == 240) {                                   // 4 s apres le lancement, puis toutes les 5 minutes (T ne part pas de 0)
        int k = libre_ko();
        if (k >= 0 && k < 2048 && !plein) { plein = 1; dire |= 1; rapport("Carte memoire presque pleine : %d Ko libres", k); }
        else if (k >= 4096) { plein = 0; dire &= ~1; }
    }
    if (!dire || toast_t > 0) return;
    if (dire & 1) { dire &= ~1; au_beep(2); ui_toast("Carte m\xe9moire pleine", "LIBERE DE LA PLACE : SAUVEGARDES EN DANGER"); }
    else { dire &= ~2; ScePspDateTime t; char c[32]; heure(&t); sprintf(c, "IL EST %02d:%02d", t.hour, t.minute); ui_toast("Heure corrig\xe9" "e par le GPS", c); }
}
static void aide_touches(void) {                                // trois lignes en bas, quelques secondes en arrivant sur un ecran
    static const char *h[NSCREEN][2] = {{"X LECTURE   < > PISTE (TENIR : AVANCE)   HAUT BAS : SON", "ROND FAVORI   CARRE ALEATOIRE   SELECT DECOR"},
        {"X OUVRIR OU LIRE   CARRE OPTIONS   TRIANGLE CHERCHER", "ROND RETOUR   < > LETTRE SUIVANTE"},
        {"TRIANGLE : MENU GPS (DESTINATION, FAVORIS...)", "HAUT BAS ZOOM   STICK EXPLORER   X RECENTRER"},
        {"TRIANGLE PAGE SUIVANTE   X CHRONO 0-100   CARRE ZERO", "< > MORCEAU PRECEDENT OU SUIVANT"},
        {"TRIANGLE / CARRE : RUBRIQUE SUIVANTE OU PRECEDENTE", "HAUT BAS : CHOISIR   < > OU X : CHANGER"}};
    int y = SH - 28; panel(2, y, SW - 4, 27, N(0)); rect(4, y + 2, 3, 23, Y(5)); aide_ici = 1;
    text3(11, y + 4, h[scr][0], N(7)); text3(11, y + 11, h[scr][1], N(7)); text3(11, y + 19, "L R : ECRAN SUIVANT   L+R : MENU RAPIDE   START : PAUSE", Y(6));
}
void ui_frame(int hit, int rep, int held, int lx, int ly, float dt) {
    static int alt, seen, low, init; aide_ici = 0;
    if (!init) {                                                // premier passage : ecran de depart, jours d'utilisation (pour l'aide)
        init = 1; cfg_filtre = demo_filtre; int j = jr_now() / 1440; if (j != cfg.jour) { cfg.jour = j; cfg.jours++; }
        scr = cfg.depart == 1 ? S_MAP : cfg.depart == 2 ? S_DASH : cfg.depart == 3 ? cfg.dernier : S_K7;
    }
    if (off_s > 0 || avale) hit = rep = held = avale = 0;         // la touche qui annule la veille ne fait rien d'autre
    static float repos, ecoute; static int gen; repos = held || lx || ly ? 0 : repos + dt; static const int delai[4] = {1 << 30, 120, 300, 600};
    if (au_gen != gen) { gen = au_gen; ecoute = 0; lrc_load(now.path); }
    if (!au_paused && au_index >= 0 && ecoute >= 0 && (ecoute += dt) > (now.ms > 0 && now.ms < 60000 ? now.ms / 2000.0f : 30)) { lib_play(au_index); ecoute = -1; }
    if (!veille && repos > delai[cfg.ecran & 3] && scr != S_MAP && rt_state != RT_OK && car_kmh < 5 && off_s <= 0) veille = 2; else if (veille == 2 && (car_kmh > 10 || off_s > 0)) veille = 0;
    if (veille && hit & ~B_START) { veille = 0; hit = rep = held = 0; }
    else if (hit & B_SEL && scr != S_K7 && !rapide) { veille = 1; hit = rep = held = 0; }
    if (demo_tick(hit)) return; if (demo) hit = rep = held = lx = ly = 0;
    { static int dit; if (!dit && T > 20) { dit = 1; if (secours) { au_beep(1); ui_toast("D\xe9marrage de secours", "MUSIQUE ET TRAJET NON REPRIS"); } else if (cfg.prenom[0]) accueil(); } }
    T++; gfx_t = T; spectrum(); cover_tick(); fps += (1 / (dt > .001f ? dt : .001f) - fps) * .05f;
    static int lum; if (T % 64 == 1) { int n = ui_is_night(); if (n != isnight || moment != lum) { isnight = n; lum = moment; gfx_set_look(cfg.theme, cfg.car, isnight); } }   // feux et couleurs changent ensemble
    static int lr_avant = -1, lr_t;  if (lr_t > 0) lr_t--;
    if (hit & (B_L | B_R) && (held & (B_L | B_R)) == (B_L | B_R)) {      // L et R ensemble : menu rapide, on reste sur l'ecran d'avant
        if (rapide) { rapide = 0; cfg_save(); } else { if (lr_t > 0 && lr_avant >= 0) { scr = lr_avant; glisse_t = 0; } rapide = 1; rcur = 0; }
        lr_t = 0; hit = rep = held = 0;
    } else if (hit & (B_L | B_R) && !rapide) { if (scr == S_SET) cfg_save(); lr_avant = scr; lr_t = 10; scr = (scr + (hit & B_R ? 1 : NSCREEN - 1)) % NSCREEN; glisse_debut(hit & B_R ? 1 : -1); hit = rep = held = 0; }
    if (scr != aide_scr) { aide_scr = scr; aide_t = aide_voulue() ? 360 : 0; } else if (hit && aide_t > 0) aide_t = 0;     // une touche suffit a la cacher
    if (aide_t > 0) aide_t = aide_voulue() ? aide_t - 1 : 0; if (scr != S_SET) cfg.dernier = scr;     // reglee sur NON : elle part tout de suite
    if (T % 120 == 7) {                                         // batterie de la PSP a 10 % sans chargeur : on previent une fois et on sauvegarde tout
        int bat = scePowerIsBatteryExist() ? scePowerGetBatteryLifePercent() : 100, ch = scePowerIsPowerOnline();
        if (!bat_bas && !ch && bat >= 0 && bat <= 10) { bat_bas = sauver = 1; au_beep(1); ui_toast("Batterie faible", "BRANCHE LA PSP - TOUT EST SAUVEGARDE"); }
        else if (bat_bas && (ch || bat > 15)) bat_bas = 0;
    }
    int rh = hit, rr = rep; if (rapide) hit = rep = held = lx = ly = 0;
    if (prop_t > 0 && prop_libre()) {                          // proposition a l'ecran : X oui, O non
        if (hit & B_X) { prop_oui(); hit &= ~B_X; } else if (hit & B_O) { prop_t = 0; hit &= ~B_O; } }
    if (hit & B_START) au_toggle();
    if (alt > 0) alt--;
    if (cfg.alert && limit && car_kmh > limit + 5 && alt <= 0) { char b[24]; au_beep(2); alt = 600; if (scr != S_MAP && !(gros_ici && scr == S_DASH)) { sprintf(b, "Limite \xe0 %d", limit); ui_toast(b, street); } }
    if (au_gen != seen) { if (seen && scr != S_K7 && !veille) ui_toast(now.title, now.artist); seen = au_gen; }   // apres l'ouverture du fichier : c'est le bon titre
    if (cfg.fuelm && !low && T > 300 && cfg.tank * 1000.0f / cfg.conso - cfg.fuelm / 1000.0f < 60) { low = 1; au_say(V_PLEIN, -1); ui_toast("Pense au plein", "CARTE > TRIANGLE > LIEUX UTILES"); }
    if (scr != S_SET) diag_close();
    diag_tick();
    static int roule; roule = car_kmh > (roule ? 4 : 12); grand = cfg.gros == 2 || (cfg.gros && roule); gros_ici = plein = 0;
    guide_tick(dt); jr_tick(dt, street); tr_tick(dt); route_tick(dt); detour_tick(); prop_tick(); horloges();
    // le nom de rue et la limitation restent a jour hors de l'ecran carte
    static int st; if (scr != S_MAP && ++st % 30 == 0 && car_ok) map_street(car_x, car_y, street, sizeof street, &limit);
    if (veille) { advance(dt); if (veille == 2) scr_ecran(dt); else scr_veille(); toast(); power_box(); return; }
    switch (scr) {
        case S_K7: scr_k7(hit, held, dt); break;
        case S_DISC: scr_disc(hit, rep); break;
        case S_MAP: scr_map(hit, rep, lx, ly, dt); break;
        case S_DASH: scr_dash(hit, rep, dt); break;
        default: scr_set(hit, rep, dt);
    }
    glisse();
    if (aide_t > 0 && !rapide && !demo && !apercu && !menu && !search_on && !disc_find && !(scr == S_SET && set_dans) && !trace && !plein && !gros_ici && off_s <= 0) aide_touches();
    if (rapide) menu_rapide(rh & ~B_START, rr);
    if (!plein) topbar();
    if (!gros_ici) { if (scr == S_DASH) guide_mini(128, 14, 108); else if (scr != S_MAP) guide_mini(38, 12, 164); }
    if (scr == S_DISC || scr == S_SET) zone_badge(SW - 78, aide_ici ? SH - 42 : SH - 13);   // en bas a droite : la liste reste lisible
    else if (scr != S_MAP) zone_badge(gros_ici && scr == S_DASH ? 163 : 3, gros_ici ? scr == S_DASH ? 60 : 61 : scr == S_DASH ? 13 : 31);
    if (!rapide) { prop_dessin(); toast(); } power_box();
    if (volet > 0) { int h = volet-- * 8 / 14; for (int y = 0; y < SH; y += 8) rect(0, y + 8 - h, SW, h, K); }   // suite du lancement
}

// ---------- demarrage ----------
void ui_loading(const char *w) {
    gfx_fade(1); rect(0, 0, SW, SH, K); text8((SW - w8(w)) / 2, 60, w, B(6));
    for (int i = 0; i < 12; i++) rect(72 + i * 8, 74, 6, 4, i < 5 ? A(5) : N(1));
    gfx_present(0);
}
// Lancement : cassette, contact et cadrans, phares dans le noir, petit jour et logo, depart
enum { B_SLIDE = 10, B_IN = 62, B_BORD = 122, B_DARK = 206, B_UP1 = 240, B_LIT = 262, B_SUN = 298, B_GO = 416, B_END = 480 };
#define CARX 32
#define CARY 66
static float ease(int t, int a, int b) { float v = t <= a ? 0 : t >= b ? 1 : (float)(t - a) / (b - a); return v * v * (3 - 2 * v); }
static void slats(float k) {                                   // volet de 17 lames, k = part noire
    int h = k * 8 + .5f; for (int y = 0; y < SH; y += 8) rect(0, y, SW, h, K);
}
static void ombre(const Sprite *s, int x, int y, float r) {    // voiture dans le noir : lisere sur le dessus, eclairee a moins de r pixels des phares
    for (int j = 0; j < s->h; j++) for (int i = 0; i < s->w; i++) {
        int c = s->px[j * s->w + i]; if (!c) continue;
        int top = !j || !s->px[(j - 1) * s->w + i], dx = i - PHARE_AV1X, dy = (j - PHARE_AV1Y) * 2; float d = sqrtf(dx * dx + dy * dy);
        px(x + i, y + j, c == K || (r > 0 && (d < r - 10 || (d < r && (i + j) & 1))) ? c : top ? N(4) : N(1));
    }
}
static void acte_radio(int t) {
    int dy = t >= B_IN && t < B_IN + 6 ? (t & 1 ? 2 : -1) : 0, on = t > B_IN + 8, u = 14 + dy; char b[12];
    rect(0, 0, SW, SH, N(0)); for (int y = 0; y < SH; y += 2) for (int x = y / 2 & 1; x < SW; x += 4) px(x, y, K);      // planche de bord grainee
    rect(8, u - 6, 224, 74, K); hline(8, 231, u + 68, N(1)); if (on) glow(120, u + 20, 118, N(1), 9);
    // la cassette monte vers la fente
    int cy = 142 - (int)(ease(t, B_SLIDE, B_IN) * 143); clip_set(0, u + 59, SW, SH); rect(68, cy + 4, 112, 70, K); spr(&spr_cassette, 64, cy); text3(75, cy + 9, "LA PROBE  FACE A", K);
    for (int s = 0; s < 2; s++) { int x = s ? 144 : 95, y = cy + 36; circle(x, y, 5, N(1)); for (int i = 0; i < 6; i++) { float a = t * .05f + i * 1.0472f; line(x + cosf(a) * 6, y + sinf(a) * 6, x + cosf(a) * 3.2f, y + sinf(a) * 3.2f, 2, N(6)); } }
    clip_reset();
    // facade
    panel(14, u, 212, 60, N(1)); hline(16, 223, u + 2, N(3)); panel(52, u + 52, 136, 8, N(0)); rect(58, u + 55, 124, 4, K);
    for (int i = 0; i < 6; i++) { int x = 54 + i * 22 + (i > 2), p = on && i == (t - B_IN) / 9 % 6; panel(x, u + 41, 20, 9, p ? A(2) : N(2)); char c[2] = {'1' + i, 0}; text3(x + 9, u + 43, c, p ? N(7) : N(5)); }
    for (int s = 0; s < 2; s++) { int x = s ? 206 : 34; circle(x, u + 23, 13, K); circle(x, u + 23, 12, N(3)); circle(x, u + 23, 9, N(2)); circle(x - 1, u + 22, 8, N(4)); float a = on ? -2.2f + ease(t, B_IN + 8, B_IN + 40) * 2.6f : -2.2f; line(x + sinf(a) * 3, u + 23 - cosf(a) * 3, x + sinf(a) * 8, u + 23 - cosf(a) * 8, 2, on ? A(6) : N(6)); }
    rect(54, u + 7, 132, 31, K); rect(55, u + 8, 130, 29, on ? L_BG : N(0));
    if (on) {
        int n = (t - B_IN - 8) / 4; if (n > 9) n = 9; snprintf(b, n + 1, "PROBE 16V"); text8(62, u + 13, b, L_HOT); if (t & 8) rect(62 + n * 8, u + 13, 6, 7, L_ON);
        text3(62, u + 28, "TAPE", t / 10 & 1 ? L_ON : L_DIM); text3(84, u + 28, "STEREO", L_DIM);
        for (int i = 0; i < 9; i++) { int h = 3 + (int)(ease(t, B_IN + 8, B_IN + 30) * 18 * fabsf(sinf(t * .23f + i * 1.9f) * cosf(t * .11f + i))); for (int y = 0; y < h; y += 2) hline(142 + i * 4, 144 + i * 4, u + 33 - y, y > 14 ? L_HOT : L_ON); }
    } else text3(102, u + 20, "NO TAPE", N(1));
    for (int i = 0; i < 2; i++) rect(26 + i * 186, u + 47, 3, 2, on ? R(6) : R(1));
}
static void acte_bord(int t) {                                 // contact : voyants, balayage des aiguilles, le moteur prend
    int k = t - B_BORD, lit = k > 6 && k != 9; float sw = ease(k, 12, 34) - ease(k, 36, 54), idle = k > 58 ? 900 + 2600 * ease(k, 58, 64) * (1 - ease(k, 66, 82)) + (k & 2) * 30 : 0; char b[8];
    rect(0, 0, SW, SH, N(0)); for (int y = 0; y < SH; y += 2) for (int x = y * 5 % 7; x < SW; x += 7) px(x, y, K);
    rect(4, 8, 232, 118, K); hline(6, 233, 7, N(2)); if (lit) { glow(62, 64, 62, A(0), 12); glow(178, 64, 62, A(0), 12); }
    dial(62, 64, 52, 8000, 500, 1000, 1000, sw * 8000 + idle, 6500, lit); dial(178, 64, 52, 220, 10, 40, 1, sw * 220, 230, lit);
    if (lit) { text3(49, 86, "X1000 TR", A(5)); text3(171, 84, "KM/H", A(5)); sprintf(b, "%06d", (int)cfg.odo); rect(164, 93, 29, 9, N(1)); text3(167, 95, b, N(6)); }
    static const char *w[6] = {"HUILE", "BATT", "FREIN", "ABS", "AIRBAG", "PHARE"}; int x = 43;
    for (int i = 0; i < 6; i++) { int on = k > 8 && (i < 5 ? k < 60 + i * 3 : k > 70), l = w3(w[i]) + 6; rect(x, 118, l, 8, N(0)); text3(x + 3, 120, w[i], on ? i < 3 ? R(6) : i < 5 ? Y(5) : G(5) : N(1)); x += l + 1; }
}
static void phares(int x, int y, int r, int force) {           // faisceaux vers l'avant gauche + halos
    static const unsigned char bay[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    int lx[2] = {x + PHARE_AV0X, x + PHARE_AV1X}, ly[2] = {y + PHARE_AV0Y, y + PHARE_AV1Y};
    for (int k = 0; k < 2; k++) for (int i = 4; i < 120; i++) { int cy = ly[k] + i / 3, s = 2 + i / 4; for (int j = -s; j <= s; j++) if (force * (120 - i) / 120 > bay[(cy + j) & 3][(lx[k] - i) & 3] && (fb[(cy + j < SH && cy + j >= 0 ? cy + j : 0) * STRIDE + (lx[k] - i > 0 ? lx[k] - i : 0)] <= N(3))) px(lx[k] - i, cy + j, Y(3 + (i < 45))); }
    for (int k = 0; k < 2; k++) { glow(lx[k], ly[k], r, Y(6), force); glow(lx[k], ly[k], r / 3, N(7), 14); }
}
static void acte_nuit(int t) {
    rect(0, 0, SW, SH, K); int k = t - B_DARK;
    const Sprite *s = t < B_UP1 ? &spr_av_0 : t < B_UP1 + 10 ? &spr_av_1 : t < B_LIT ? &spr_av_2 : &spr_av_3;
    int lit = t >= B_LIT && t != B_LIT + 3 && t != B_LIT + 4 && t != B_LIT + 8;                 // l'ampoule hesite
    if (k < 24) { dither(0, 0, SW, SH, K); }
    ombre(lit ? s : t >= B_LIT ? &spr_av_2 : s, CARX, CARY, lit ? 14 + ease(t, B_LIT + 8, B_SUN) * 175 : 0);
    if (lit) phares(CARX, CARY, 15 + (t / 3 & 1), 9);
}
static void acte_soleil(int t) {
    int k = t - B_SUN, shake = 0; float go = ease(t, B_GO, B_END - 14); go *= go;
    studio(100, SH);
    // logo : chaque lettre tombe, rebondit et secoue l'image
    for (int i = 0; i < 5; i++) { int a = B_SUN + 10 + i * 9, d = t - a; if (d >= 12 && d < 15) shake = d & 1 ? 1 : -1; }
    for (int i = 0; i < 5; i++) {
        static const Sprite *lg[5] = {&spr_lg_P, &spr_lg_R, &spr_lg_O, &spr_lg_B, &spr_lg_E};
        int d = t - (B_SUN + 10 + i * 9); if (d < 0) continue;
        int y = d < 12 ? -32 + d * d * 40 / 144 : d < 20 ? 8 - (d - 12) * (20 - d) / 4 : 8; spr(lg[i], 8 + i * 44, y + shake);
    }
    int s = t - (B_SUN + 70);
    if (s > 0) { clip_set(0, 0, 82 + ease(s, 0, 20) * 100, SH); spr(&spr_lg_16v, 82, 44); clip_reset(); }   // se devoile de gauche a droite
    if (s > 8 && s < 38) { int x = 22 + (s - 8) * 7, y = 13 + s / 5, r = 3 + (t & 3); hline(x - r, x + r, y, N(7)); for (int q = -r; q <= r; q++) px(x, y + q, N(7)); rect(x - 1, y - 1, 3, 3, N(7)); }
    // voiture : au ralenti, puis elle passe devant la camera
    int rev = t > B_GO - 18 && t < B_GO + 6 ? t & 1 : 0;
    if (go <= 0) { spr(&spr_av_3, CARX, CARY + rev + shake); phares(CARX, CARY + rev, 11, 5); }
    else {
        float sc = 1 + go * 1.3f; int cx = 120 - go * 330, by = CARY + 68 + go * 34;
        for (int i = 0; i < 9; i++) { unsigned int q = i * 2654435761u; q ^= q >> 13; int y = 78 + (q >> 8) % 54, x = (int)(q % 240) + (t - B_GO) * 9 % 240; hline(x % 240, x % 240 + 10 + go * 50, y, i & 1 ? N(7) : isnight ? N(2) : W(3)); }
        for (int i = 0; i < 7; i++) { int a = t - B_GO - i * 3; if (a > 0 && a < 22) circle(192 + i * 4 - a, 120 - a / 2, 2 + a / 4, a < 9 ? N(5) : a < 16 ? N(3) : N(2)); }   // fumee des pneus
        spr_scaled(&spr_av_3, cx, by, sc); glow(cx + (PHARE_AV0X - 88) * sc, by + (PHARE_AV0Y - 68) * sc, 15 * sc, Y(6), 7); glow(cx + (PHARE_AV1X - 88) * sc, by + (PHARE_AV1Y - 68) * sc, 15 * sc, Y(6), 7);
    }
    if (k < 10) { if (k < 3) rect(0, 0, SW, SH, N(7)); else { dither(k & 1, 0, SW, SH, N(7)); if (k < 6) dither(1 - (k & 1), 0, SW, SH, Y(7)); } }                                  // flash
}
int ui_boot_len(void) { return B_END; }
void ui_boot(int t) {
    T = gfx_t = t; if (!t) isnight = ui_is_night(); volet = 14; gfx_fade(t < 10 ? t / 10.0f : 1);
    if (t == B_SLIDE) au_sfx(1); else if (t == B_IN) au_sfx(2); else if (t == B_BORD + 56) au_sfx(5); else if (t == B_UP1) au_sfx(3); else if (t == B_SUN) au_sfx(4); else if (t == B_GO - 18) au_sfx(5);
    if (t < B_BORD) { acte_radio(t); if (t > B_BORD - 12) slats(ease(t, B_BORD - 12, B_BORD - 1)); }
    else if (t < B_DARK) { acte_bord(t); if (t < B_BORD + 10) slats(1 - ease(t, B_BORD, B_BORD + 10)); }
    else if (t < B_SUN) acte_nuit(t);
    else { acte_soleil(t); if (t > B_END - 14) slats(ease(t, B_END - 14, B_END - 1)); }
}
