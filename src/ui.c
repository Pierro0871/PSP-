// Les cinq ecrans : K7, DISQUES, CARTE, BORD, REGLAGES + animation de demarrage.
#include <pspkernel.h>
#include <psprtc.h>
#include <psppower.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "gfx.h"
#include "app.h"
#include "ui.h"

enum { S_K7, S_DISC, S_MAP, S_DASH, S_SET, NSCREEN };
static int scr, T, toast_t, veille; static float fps = 60;
static float roadpos;
static char t1[96], t2[96];
static const float zooms[10] = {1, 1.6f, 2.5f, 4, 7, 12, 25, 50, 110, 260};

int ui_is_night(void) {
    static const float rise[12] = {8.6f, 8, 7.1f, 7.1f, 6.3f, 5.8f, 6, 6.7f, 7.4f, 8.1f, 7.7f, 8.4f};
    static const float set[12] = {17.3f, 18.1f, 18.9f, 20.6f, 21.3f, 21.9f, 21.7f, 21, 20, 18.9f, 17.1f, 16.9f};
    if (cfg.night != 2) return cfg.night;
    ScePspDateTime d; sceRtcGetCurrentClockLocalTime(&d);
    int m = (d.month + 11) % 12; float h = d.hour + d.minute / 60.0f;
    return h < rise[m] || h > set[m];
}

void ui_toast(const char *a, const char *b) { snprintf(t1, sizeof t1, "%s", a); snprintf(t2, sizeof t2, "%s", b); toast_t = 240; }

static void mmss(char *o, int ms) {
    int s = ms / 1000;
    if (s >= 3600) sprintf(o, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else sprintf(o, "%d:%02d", s / 60, s % 60);
}
static void fdist(char *o, float m) {
    if (m < 1000) sprintf(o, "%d M", m > 300 ? (int)(m / 50 + .5f) * 50 : (int)(m / 10 + .5f) * 10);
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
static void studio(int hor, int bot) {                         // fond uni de studio : clair le jour, sombre la nuit
    rect(0, 0, SW, hor, isnight ? N(0) : W(6)); glow(120, hor * 3 / 5, 112, isnight ? N(1) : W(7), 13);
    rect(0, hor, SW, bot - hor, isnight ? K : W(5)); dither(0, hor, SW, 2, isnight ? N(0) : W(4));
}
static void advance(float dt) {                                // vraie vitesse, sinon la musique fait rouler
    static float sv; float v = car_kmh > 2 ? car_kmh : au_paused ? 0 : 55 + energy * 70;
    sv += (v - sv) * dt * 1.5f; roadpos += sv * dt * .16f; if (roadpos > 4000) roadpos -= 4000;
}

static void scene_dos(void) {
    int b = !au_paused && energy > .62f, x = 68, y = 22 + b, feux = isnight || au_paused;
    studio(70, 92);
    if (feux) { glow(x + 6, y + 33, 14, R(5), au_paused ? 8 : 5); glow(x + 98, y + 33, 14, R(5), au_paused ? 8 : 5); }   // halo derriere la carrosserie
    spr(feux ? &spr_car_rear_n : &spr_car_rear, x, y);
}
static void scene_profil(void) {                               // les roues tournent a la vitesse reelle, ou en musique
    static const Sprite *fr[2][3] = {{&spr_cote_0, &spr_cote_1, &spr_cote_2}, {&spr_coten_0, &spr_coten_1, &spr_coten_2}};
    int b = !au_paused && energy > .62f; studio(70, 92); clip_set(0, 11, SW, 92);
    if (isnight) glow(32 + 168, 22 + 36, 12, R(5), 6);
    spr(fr[isnight][(int)(roadpos * 1.7f) % 3], 32, 22 - b);
    if (isnight) {                                             // faisceau trame vers l'avant
        static const unsigned char bay[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        int lx = 32 + PHARE_COTE0X, ly = 22 + PHARE_COTE0Y; for (int x = 0; x < lx; x++) { int s = lx - x; for (int y = ly - 1 - s / 9; y < ly + 2 + s * 5 / 9; y++) if (2 + x * 8 / lx > bay[y & 3][x & 3]) px(x, y, Y(6)); }
        glow(lx, ly, 7, Y(7), 7);
    }
    clip_reset();
}
static void scene_tape(void) {                                 // cassette, pochette et grand spectre
    rect(0, 11, SW, 81, N(0)); int k7x = cover_ok ? 108 : 64, per = now.ms ? au_pos() / (now.ms / 100 + 1) : 0; char b[32];
    for (int i = 0; i < NB; i++) { int h = band[i] * 74; for (int y = 0; y < h; y += 3) rect(i * 15 + 1, 89 - y, 13, 2, A(2 + y * 4 / 74)); rect(i * 15 + 1, 89 - (int)(peak[i] * 74) / 3 * 3, 13, 1, Y(6)); }
    if (cover_ok) {                                            // boitier de CD
        int x = 28, y = 22; rect(x - 9, y - 4, 64, 58, K); rect(x - 8, y - 3, 62, 56, N(1)); rect(x - 8, y - 3, 6, 56, N(2)); for (int i = 0; i < 12; i++) hline(x - 7, x - 4, y + i * 4, N(0));
        for (int j = 0; j < COVER; j++) memcpy(fb + (y + j) * STRIDE + x, cover_px + j * COVER, COVER);
        for (int i = 0; i < 18; i++) px(x + 46 - i, y + 1 + i, N(7)); for (int i = 0; i < 10; i++) px(x + 46 - i, y + 5 + i, N(6)); frame(x - 1, y - 1, COVER + 2, COVER + 2, K);
    }
    spr(&spr_cassette, k7x, 17);
    snprintf(b, 24, "%s", now.title); text3(k7x + 11, 17 + 7, b, K); snprintf(b, 24, "%s", now.artist); text3(k7x + 11, 17 + 13, b, R(3));
    for (int s = 0; s < 2; s++) {
        int cx = k7x + (s ? 80 : 31), cy = 17 + 36; float a0 = -roadpos * 1.4f; circle(cx, cy, 5, N(1));
        for (int i = 0; i < 6; i++) { float a = a0 + i * 1.0472f; line(cx + cosf(a) * 6, cy + sinf(a) * 6, cx + cosf(a) * 3.2f, cy + sinf(a) * 3.2f, 2, N(6)); }
        int w = s ? per * 11 / 100 + 1 : 12 - per * 11 / 100; rect(s ? k7x + 69 - w : k7x + 43, 17 + 30, w, 12, T(1)); if (w > 2) rect(s ? k7x + 69 - w : k7x + 43 + w - 1, 17 + 30, 1, 12, T(3));
    }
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
    ScePspDateTime d; sceRtcGetCurrentClockLocalTime(&d);
    sprintf(b, "%02d:%02d", d.hour, d.minute); text3(SW - 21, 3, b, Y(6));
    int bat = scePowerIsBatteryExist() ? scePowerGetBatteryLifePercent() : 0;
    if (bat < 0) bat = 0;
    x = SW - 38; frame(x, 2, 12, 7, N(5)); rect(x + 12, 4, 1, 3, N(5)); rect(x + 2, 4, bat * 8 / 100, 3, bat < 20 ? R(5) : G(5));
    if (scePowerIsPowerOnline()) { line(x + 7, 2, x + 4, 5, 1, Y(7)); line(x + 4, 5, x + 7, 5, 1, Y(7)); line(x + 7, 5, x + 4, 8, 1, Y(7)); }
    int c = gps.state == GPS_FIX ? G(5) : gps.state == GPS_SEARCH || gps.state == GPS_INIT ? (T / 20 & 1 ? Y(5) : N(2)) : gps.state == GPS_OFF ? N(2) : R(5);
    text3(SW - 54, 3, "GPS", c);
}

static void toast(void) {
    if (toast_t <= 0) return;
    int k = toast_t > 225 ? 240 - toast_t : toast_t < 15 ? toast_t : 15, y = SH - k * 24 / 15;
    toast_t--;
    panel(20, y, 200, 23, N(1)); rect(22, y + 2, 4, 19, A(5)); spr_tint(&spr_ic_cd, 30, y + 6, N(7), B(5), 0, 1);
    text8_fit(46, y + 4, 168, t1, N(7), 240 - toast_t);
    char b[44]; snprintf(b, sizeof b, "%s", t2); b[42] = 0; text3(46, y + 14, b, B(6));
}

// ---------- autoradio ----------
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
    if (hit & B_UP) { au_set_eq(cfg.eq + 1); eqt = 90; }
    if (hit & B_DOWN) { au_set_eq(cfg.eq - 1); eqt = 90; }

    if (hit & B_SEL) cfg.scene = (cfg.scene + 1) % 3;
    advance(dt);
    if (cfg.scene == 0) scene_dos(); else if (cfg.scene == 1) scene_profil(); else scene_tape();
    // facade de l'autoradio
    rect(0, 92, SW, 44, N(1)); hline(0, SW - 1, 92, K); hline(0, SW - 1, 93, N(3));
    rect(3, 95, 234, 39, K); rect(4, 96, 232, 37, L_BG);
    if (!ntracks) { text8(12, 100, "PAS DE MUSIQUE", L_HOT); text3(12, 112, "COPIE TES MP3, FLAC OU WAV DANS MS0:/MUSIC", L_ON); return; }
    text8_fit(8, 99, 142, now.title, L_HOT, T);
    snprintf(b, sizeof b, "%s", now.artist[0] ? now.artist : "ARTISTE INCONNU"); b[35] = 0; text3(8, 109, b, L_ON);
    int pos = au_pos(), w = now.ms ? (long long)pos * 142 / now.ms : 0;
    rect(8, 117, 142, 3, L_OFF); rect(8, 117, w, 3, L_ON); rect(8 + w - 1, 116, 3, 5, L_HOT);
    spr_tint(au_paused ? &spr_ic_pause : &spr_ic_play, 8, 122, au_paused && T / 25 & 1 ? L_DIM : L_HOT, L_ON, 0, 1);
    if (eqt > 0) { eqt--; sprintf(b, "SON %s", eq_names[cfg.eq]); text8(23, 124, b, L_HOT); }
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
    if (au_index >= 0) { Dir *d = &dirs[tracks[au_index].dir]; sprintf(b, "PISTE %d/%d", au_index - d->first + 1, d->count); text3(156, 127, b, L_ON); }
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

static void scr_disc(int hit, int rep) {
    static int lvl, cur[2], top[2], d; char b[128], c[32]; const int rows = 9;
    grid_bg();
    if (!ntracks) { header("DISQUES", ""); text8(20, 60, "Aucun disque trouv\xe9", N(6)); text3(20, 74, "DOSSIERS LUS : MS0:/MUSIC ET MS0:/PSP/MUSIC", N(4)); return; }
    int n = lvl ? dirs[d].count : ndirs + 1;
    move(&cur[lvl], &top[lvl], n, rows, rep);
    if (hit & B_X) {
        if (lvl) { au_queue_dir(d); au_play(dirs[d].first + cur[1], 0); scr = S_K7; return; }
        if (!cur[0]) { au_queue_dir(-1); au_play(cfg.shuffle ? rand() % ntracks : 0, 0); scr = S_K7; return; }
        d = cur[0] - 1; lvl = 1; cur[1] = top[1] = 0; n = dirs[d].count;
        if (au_index >= 0 && tracks[au_index].dir == d) cur[1] = au_index - dirs[d].first;
        move(&cur[1], &top[1], n, rows, 0);
    } else if (hit & B_O && lvl) { lvl = 0; n = ndirs + 1; }
    else if (hit & B_SQ && !lvl && cur[0]) { int q = cur[0] - 1; au_queue_dir(q); au_play(dirs[q].first, 0); scr = S_K7; return; }
    if (lvl) { lib_name(dirs[d].path, b, 20); header(b, "X LIRE  O RETOUR"); }
    else { sprintf(c, "%d TITRES", ntracks); header("DISQUES", c); }
    for (int i = 0; i < rows && top[lvl] + i < n; i++) {
        int k = top[lvl] + i, y = 25 + i * 12, sel = k == cur[lvl];
        list_bar(y, 12, sel);
        if (lvl) {
            int t = dirs[d].first + k, on = t == au_index; lib_name(tracks[t].path, b, 120);
            if (on) for (int q = 0; q < 3; q++) { int h = 2 + band[q * 3] * 7; rect(5 + q * 4, y + 10 - h, 3, h, Y(6)); }
            else { sprintf(c, "%d", k + 1); text3(17 - w3(c), y + 4, c, sel ? N(6) : N(3)); }
            text8_fit(22, y + 2, 208, b, on ? Y(6) : sel ? N(7) : N(5), sel ? T : 0);
        } else {
            int on = k && au_index >= 0 && tracks[au_index].dir == k - 1;
            if (k) lib_name(dirs[k - 1].path, b, 120); else strcpy(b, "Tout lire");
            spr_tint(&spr_ic_cd, 5, y, on ? Y(6) : k ? N(6) : B(6), k ? B(4) : A(5), T / 12 & 1 && on, 1);
            text8_fit(22, y + 2, 180, b, on ? Y(6) : sel ? N(7) : N(5), sel ? T : 0);
            if (k) { sprintf(c, "%d", dirs[k - 1].count); text3(SW - 10 - w3(c), y + 4, c, sel ? N(6) : N(3)); }
        }
    }
    scrollbar(25, 108, n, rows, top[lvl]);
}

// ---------- carte ----------
static int menu, mcur, mtop, search_on, confirm_t, panx, pany, panning, limit;
static char street[64];

static void limit_sign(int cx, int cy, int v, int alarm) {
    char b[8]; circle(cx, cy, 9, K); circle(cx, cy, 8, alarm && T / 8 & 1 ? Y(6) : R(5)); circle(cx, cy, 5, N(7));
    sprintf(b, "%d", v); text3(cx - w3(b) / 2, cy - 2, b, K);
}
static const Sprite *mv_icon(int t) {
    static const Sprite *s[] = {&spr_ic_straight, &spr_ic_slight, &spr_ic_turn, &spr_ic_sharp, &spr_ic_uturn, &spr_ic_round, &spr_ic_flag};
    return s[t];
}
static void guide_end(void) { rt_stop(); cfg.going = 0; }
static void go_to(int x, int y, const char *n) {
    Place p = {x, y, ""}; snprintf(p.name, sizeof p.name, "%s", n); int k = 0;
    while (k < cfg.nrec && (cfg.rec[k].x != x || cfg.rec[k].y != y)) k++;       // en tete des dernieres destinations, sans doublon
    if (k == cfg.nrec) { if (cfg.nrec < 6) cfg.nrec++; else k = 5; }
    for (; k > 0; k--) cfg.rec[k] = cfg.rec[k - 1];
    cfg.rec[0] = cfg.dest = p; cfg.going = 1;
    rt_go(x, y, p.name); menu = search_on = panning = 0;
    if (rt_state == RT_FAIL) ui_toast("Calcul impossible", !car_ok ? "PAS ENCORE DE POSITION GPS" : "CARTE SANS RESEAU ROUTIER");
}

static void scr_search(int hit, int rep) {
    static const char *keys[6] = {"ABCDEFG", "HIJKLMN", "OPQRSTU", "VWXYZ'-", "0123456", "789 _<>"};
    static char q[24]; static int kx, ky, focus, cur, top, res[200], nres = -1;
    int l = strlen(q), ch = 0;
    if (hit & B_TRI) focus ^= 1;
    if (hit & B_O) { if (focus) focus = 0; else { search_on = 0; return; } }
    else if (!focus) {
        if (rep & B_LEFT) kx = (kx + 6) % 7;
        if (rep & B_RIGHT) kx = (kx + 1) % 7;
        if (rep & B_UP) ky = (ky + 5) % 6;
        if (rep & B_DOWN) ky = (ky + 1) % 6;
        if (hit & B_X) ch = keys[ky][kx];
        if (rep & B_SQ || ch == '<') { if (l) { q[--l] = 0; nres = -1; } }
        else if (ch == '>') { if (nres > 0) focus = 1; }
        else if (ch && l < 22) { q[l++] = ch == '_' ? ' ' : ch; q[l] = 0; nres = -1; }
        hit = 0;
    }
    if (nres < 0) {                                            // tous les mots doivent apparaitre
        nres = cur = top = 0; char w[24], *tok[6]; int nt = 0; strcpy(w, q);
        for (char *p = strtok(w, " "); p && nt < 6; p = strtok(0, " ")) tok[nt++] = p;
        for (int pass = 0; pass < 2; pass++) for (int i = 0; nt && i < map_nsearch && nres < 200; i++) {
            const char *s = map_names + map_search[i].name + 1; int ok = 1;
            for (int k = 0; k < nt && ok; k++) if (!strstr(s, tok[k])) ok = 0;
            if (ok && (strncmp(s, tok[0], strlen(tok[0])) == 0) == !pass) res[nres++] = i;
        }
    }
    if (focus) {
        move(&cur, &top, nres, 9, rep);
        if (hit & B_X && nres) { Search *s = &map_search[res[cur]]; focus = 0; go_to(s->x, s->y, map_names + s->name + 1); return; }
    }
    grid_bg(); header("DESTINATION", focus ? "X ALLER   O RETOUR" : "CARRE EFFACER  TRIANGLE LISTE");
    rect(3, 27, 84, 12, K); frame(3, 27, 84, 12, focus ? N(3) : A(5)); text8(6, 29, l > 9 ? q + l - 9 : q, Y(6));
    if (!focus && T / 16 & 1) rect(6 + (l > 9 ? 9 : l) * 8, 35, 7, 2, Y(6));
    for (int y = 0; y < 6; y++) for (int x = 0; x < 7; x++) {
        int sx = 3 + x * 12, sy = 43 + y * 15, on = !focus && x == kx && y == ky; char c[2] = {keys[y][x], 0};
        rect(sx, sy, 11, 13, on ? A(5) : N(2)); hline(sx, sx + 10, sy, on ? A(7) : N(3)); hline(sx, sx + 10, sy + 12, K);
        text8(sx + 2, sy + 3, c, on ? N(7) : N(6));
    }
    if (!nres) text3(94, 30, l ? "AUCUN RESULTAT" : "TAPE UNE VILLE OU UNE RUE", N(4));
    for (int i = 0; i < 9 && top + i < nres; i++) {
        int y = 26 + i * 12, on = focus && top + i == cur; const char *s = map_names + map_search[res[top + i]].name;
        char c[2] = {*s, 0}, b[36];
        if (on) rect(90, y, 145, 11, A(3));
        rect(92, y + 2, 7, 7, *s == 'V' ? Y(4) : *s == 'C' ? R(4) : B(3)); text3(94, y + 3, c, N(7));
        snprintf(b, 34, "%s", s + 1); text3(102, y + 3, b, on ? N(7) : N(5));
    }
    scrollbar(26, 108, nres, 9, top);
}

static int fuel[8], nfuel; static float fueld[8];
static void find_fuel(void) {
    nfuel = 0;
    for (int i = 0; i < map_nsearch; i++) {
        if (map_names[map_search[i].name] != 'C') continue;
        float d = dist_m(car_x, car_y, map_search[i].x, map_search[i].y); int k;
        if (nfuel < 8) k = nfuel++; else if (fueld[7] > d) k = 7; else continue;
        while (k > 0 && fueld[k - 1] > d) { fueld[k] = fueld[k - 1]; fuel[k] = fuel[k - 1]; k--; }
        fueld[k] = d; fuel[k] = i;
    }
}

static void popup_list(const char *title, int n, int rep) {
    move(&mcur, &mtop, n, 7, rep); panel(30, 22, 180, 100, N(1)); rect(32, 24, 176, 12, A(3)); text8s(36, 26, title, N(7), K);
}
static void popup_row(int i, const char *a, const char *b) {
    i -= mtop; if (i < 0 || i > 6) return;
    int y = 37 + i * 12, on = i + mtop == mcur;
    if (on) rect(32, y, 176, 11, B(3));
    text8_fit(36, y + 2, b[0] ? 128 : 168, a, on ? N(7) : N(5), on ? T : 0); text3(205 - w3(b), y + 3, b, Y(6));
}
static void save_fav(void) {
    int l, i = cfg.nfav, x = panning ? panx : car_x, y = panning ? pany : car_y; char b[48];
    if (!car_ok && !panning) { ui_toast("Position inconnue", "ATTENDS LE SIGNAL GPS"); return; }
    if (i == 8) { ui_toast("8 favoris maximum", "EFFACE-EN UN AVEC LE BOUTON CARRE"); return; }
    map_street(x, y, b, 28, &l); cfg.fav[i].x = x; cfg.fav[i].y = y;
    if (b[0]) snprintf(cfg.fav[i].name, 28, "%s", b); else sprintf(cfg.fav[i].name, "Lieu %d", i + 1);
    cfg.nfav++; ui_toast(cfg.fav[i].name, "AJOUTE AUX FAVORIS"); cfg_save(); menu = 0;
}
static void scr_menu(int hit, int rep) {
    char b[48];
    if (menu == 1) {
        static const char *it[7] = {"Chercher une adresse", "Derniers trajets", "Mes favoris", "Stations-service", "Enregistrer ce lieu", "Arr\xeater le guidage", "Vue 2D / Mode 7"};
        popup_list("MENU GPS", 7, rep);
        for (int i = 0; i < 7; i++) popup_row(i, it[i], "");
        if (hit & B_X) switch (mcur) {
            case 0: menu = 0; if (map_ok) search_on = 1; else ui_toast("Aucune carte", "VOIR LE GUIDE : TOOLS/MAKE_MAP.PY"); break;
            case 3: if (car_ok) { find_fuel(); menu = 2; mcur = mtop = 0; } else ui_toast("Position inconnue", "ATTENDS LE SIGNAL GPS"); break;
            case 2: menu = 3; mcur = mtop = 0; break;
            case 1: menu = 4; mcur = mtop = 0; break;
            case 4: save_fav(); break;
            case 5: guide_end(); menu = 0; break;
            case 6: cfg.mode7 ^= 1; menu = 0; break;
        } else if (hit & (B_O | B_TRI)) menu = 0;
    } else if (menu == 2) {
        popup_list("STATIONS-SERVICE", nfuel, rep);
        if (!nfuel) text8(36, 60, "Aucune sur la carte", N(5));
        for (int i = 0; i < nfuel; i++) { fdist(b, fueld[i]); popup_row(i, map_names + map_search[fuel[i]].name + 1, b); }
        if (hit & B_X && nfuel) { Search *s = &map_search[fuel[mcur]]; go_to(s->x, s->y, map_names + s->name + 1); }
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

static void draw_route(const View *v) {
    clip_set(0, 11, SW, SH - 12);
    for (int pass = 0; pass < 2; pass++) for (int i = rt_seg; i < rt_n - 1; i++) {
        int x0 = rt_pts[i].x, y0 = rt_pts[i].y;
        if (i == rt_seg) { float l = rt_pts[i + 1].d - rt_pts[i].d, f = l > 0 ? (rt_done - rt_pts[i].d) / l : 0; x0 += (rt_pts[i + 1].x - x0) * f; y0 += (rt_pts[i + 1].y - y0) * f; }
        map_line(v, x0, y0, rt_pts[i + 1].x, rt_pts[i + 1].y, pass ? 5 : 9, pass ? 2 : 4, pass ? M_ROUTE : M_ROUTE2);
    }
    clip_reset();
}
static void draw_probe(int sx, int sy, float dt) {              // vue de 3/4 dessus ; le nez part dans le virage avant que la carte ne tourne
    static const Sprite *f[2][3] = {{&spr_carte_0, &spr_carte_1, &spr_carte_2}, {&spr_carten_0, &spr_carten_1, &spr_carten_2}}; static float lacet;
    float d = car_kmh > 3 ? fmodf(gps.course - car_hdg + 900, 360) - 180 : 0; lacet += (d - lacet) * (dt * 8 > 1 ? 1 : dt * 8);
    float a = fabsf(lacet); int k = a < 6 ? 0 : a < 20 ? 1 : 2, x = sx - 26, y = sy - 25;
    if (isnight) { static const signed char dx[3] = {0, -6, -14}, dy[3] = {8, 7, 4}; int gx = sx + (lacet < 0 ? -dx[k] : dx[k]); glow(gx - 9, sy + dy[k], 10, R(5), 6); glow(gx + 9, sy + dy[k], 10, R(5), 6); }   // halo des feux, il suit l'arriere
    if (lacet < 0) spr_flip(f[isnight][k], x, y); else spr(f[isnight][k], x, y);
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
static void guide_tick(void) {                                 // bips, arrivee et reprise du trajet : sur tous les ecrans
    static int said, sid = -1, at, tried, was; float dist;
    if (!tried && car_ok && map_nnodes) { tried = 1; if (cfg.going && rt_state == RT_NONE) { rt_go(cfg.dest.x, cfg.dest.y, cfg.dest.name); ui_toast("Trajet repris", cfg.dest.name); } }
    if (rt_state == RT_ARRIVED) {
        if (was != RT_ARRIVED) { at = T; cfg.going = 0; if (scr != S_MAP) ui_toast("Tu es arriv\xe9 !", rt_dest); }
        else if (T - at > 500) guide_end();
    }
    was = rt_state; if (rt_state != RT_OK) { sid = -1; return; }
    int i = rt_next(&dist); if (i < 0) return;
    const Maneuver *m = &rt_mv[i]; if (sid != m->pt) { sid = m->pt; said = 0; }
    int k = m->type == MV_ARRIVE ? 1 : m->left ? 3 : 4; float far = car_kmh > 75 ? 500 : 220;
    if (!(said & 1) && dist < far && dist > 60) { said |= 1; au_beep(k); }
    if (!(said & 2) && dist < 45) { said |= 3; au_beep(k); }
}
static void guide_mini(int x0, int y, int w) {                                // prochaine manoeuvre, hors de l'ecran carte
    float dist; char b[40]; if (rt_state != RT_OK) return;
    int i = rt_next(&dist); if (i < 0 || dist > (car_kmh > 75 ? 900 : 400)) return;
    const Maneuver *m = &rt_mv[i]; panel(x0, y, w, 18, N(1)); rect(x0 + 2, y + 2, 15, 14, dist < 120 && T / 10 & 1 ? A(5) : A(3));
    spr_tint(mv_icon(m->type), x0 + 4, y + 3, N(7), N(4), m->left, 1);
    fdist(b, dist); text8(x0 + 21, y + 5, b, Y(6)); int x = x0 + 25 + w8(b), n = (x0 + w - 2 - x) / 4 + 1; snprintf(b, n < 1 ? 1 : n > 39 ? 39 : n, "%s", mv_text(m)); text3(x, y + 7, b, N(7));
}

static void guidance(int hit) {
    char b[64]; float dist; int i = rt_state == RT_OK ? rt_next(&dist) : -1;
    if (i >= 0) {
        Maneuver *m = &rt_mv[i];
        panel(3, 14, 132, 30, N(1)); rect(5, 16, 28, 26, dist < 120 && T / 10 & 1 ? A(5) : A(3));
        spr_tint(mv_icon(m->type), 8, 18, N(7), N(4), m->left, 2);
        if (m->type == MV_ROUND) { sprintf(b, "%d", m->exit); text3(21, 24, b, Y(7)); }
        fdist(b, dist); text8s(38, 18, b, Y(6), K);
        snprintf(b, 24, "%s", mv_text(m));
        text3(38, 29, b, N(7));
        rect(38, 37, 92, 2, N(0)); if (dist < 500) rect(38, 37, 92 - dist * 92 / 500, 2, G(5));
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
    int ask = confirm_t > 0, h2 = menu || ask ? 0 : hit, r2 = menu || ask ? 0 : rep;
    if (r2 & B_UP && cfg.zoom > 0) cfg.zoom--;
    if (r2 & B_DOWN && cfg.zoom < 9) cfg.zoom++;
    if (h2 & B_LEFT) au_next(-1);
    if (h2 & B_RIGHT) au_next(1);
    if (h2 & B_SQ) cfg.mode7 ^= 1;
    if (h2 & B_X) panning = 0;
    float z = zooms[cfg.zoom]; if (mz == 0) mz = z;
    mz += (z - mz) * (dt * 9 > 1 ? 1 : dt * 9);
    if (!menu && (lx || ly)) {
        if (!panning) { panning = 1; panx = car_ok ? car_x : map_cx; pany = car_ok ? car_y : map_cy; }
        float k = mz / (float)world_mpu(pany) * dt * 1.3f; panx += lx * k; pany += ly * k;
    }
    int follow = !panning && car_ok, tilt = cfg.mode7 && follow && cfg.zoom < 6;
    View v = {follow ? car_x : panning ? panx : map_cx, follow ? car_y : panning ? pany : map_cy, follow && cfg.zoom < 6 ? car_hdg : 0,
              mz * (tilt ? .6f : 1), tilt, 0, 11, SW, SH - 12, 120, follow ? (tilt ? 104 : 88) : 67};
    map_draw(&v, T);
    if (rt_state == RT_OK) draw_route(&v);
    if ((rt_state == RT_OK || rt_state == RT_BUSY) && map_point(&v, rt_dx, rt_dy, &sx, &sy)) spr_tint(&spr_ic_flag, sx - 1, sy - 10, N(7), R(5), 0, 1);
    if (car_ok && map_point(&v, car_x, car_y, &sx, &sy)) { if (tilt) draw_probe(sx, sy, dt); else draw_car(sx, sy, car_hdg - v.hdg, 0); }
    if (panning) { hline(116, 124, 67, N(7)); rect(120, 63, 1, 9, N(7)); }

    if (T - st_t > 20) { st_t = T; street[0] = 0; limit = 0; if (car_ok) map_street(car_x, car_y, street, sizeof street, &limit); }
    rect(0, SH - 12, SW, 12, N(0)); hline(0, SW - 1, SH - 12, K); hline(0, SW - 1, SH - 11, N(2));
    if (gps.state != GPS_FIX) text3(4, SH - 7, gps_text(b), Y(6));
    else {                                                     // nom long : petite police plutot qu'un texte qui defile au volant
        const char *s = street[0] ? street : "Hors route"; int w = rt_state == RT_OK ? 136 : 180;
        if (w8(s) <= w) text8(4, SH - 9, s, N(7)); else { char c[46]; snprintf(c, w / 4 + 1, "%s", s); text3(4, SH - 7, c, N(7)); }
    }
    if (rt_state == RT_OK) {
        char d[16]; fdist(d, rt_total - rt_done); ScePspDateTime t; sceRtcGetCurrentClockLocalTime(&t);
        int m = t.hour * 60 + t.minute + (int)(rt_secs * (1 - rt_done / (rt_total + 1)) / 60) + 1;
        sprintf(b, "%s  ARR %02d:%02d", d, m / 60 % 24, m % 60); text3(SW - 3 - w3(b), SH - 7, b, B(6));
    } else {
        int m = 24 * z; sprintf(b, m < 1000 ? "%d M" : "%d KM", m < 1000 ? m : m / 1000);
        hline(SW - 28, SW - 4, SH - 4, N(5)); text3(SW - 4 - w3(b), SH - 10, b, N(4));
    }
    guidance(h2);
    if (!map_ok) { panel(20, 50, 200, 40, N(1)); text8(30, 56, "Aucune carte", Y(6)); text3(30, 68, "CREE-LA SUR PC : TOOLS/MAKE_MAP.PY", N(6)); text3(30, 76, "PUIS COPIE-LA DANS PROBE/MAPS/", N(6)); }
    int al = limit && car_kmh > limit + 3;
    panel(SW - 49, 14, 46, 24, N(0)); sprintf(b, "%3d", (int)(car_kmh + .5f)); seg7(SW - 46, 18, 10, 16, 2, b, al ? R(6) : L_HOT, N(1)); text3(SW - 9, 20, "K", N(4)); text3(SW - 9, 27, "H", N(4));
    if (limit) limit_sign(SW - 13, 49, limit, al);

    if (menu) { dither(0, 11, SW, SH - 11, K); scr_menu(hit, rep); }
    else if (ask) {
        confirm_t--; panel(34, 60, 172, 26, N(1)); text8(42, 65, "Couper le guidage ?", N(7)); text3(42, 77, "X OUI     O NON", Y(6));
        if (hit & B_X) { guide_end(); confirm_t = 0; } else if (hit & B_O) confirm_t = 0;
    } else if (hit & B_TRI) { menu = 1; mcur = mtop = 0; }
    else if (hit & B_O && rt_state == RT_OK) confirm_t = 240;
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
static void scr_dash(int hit, float dt) {
    static int cs, page, sure; static float chrono; char b[40], val[6][32];
    static const char *labs[2][6] = {{"TRAJET", "V. MAX", "ALTITUDE", "COMPTEUR", "0-100", "RECORD"}, {"MOYENNE", "ROULAGE", "DEPUIS PLEIN", "AUTONOMIE", "RESTE", "CONSO"}}, *dn[8] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"};
    if (hit & B_LEFT) au_next(-1);
    if (hit & B_RIGHT) au_next(1);
    if (hit & B_SQ) { trip_km = max_kmh = trip_s = 0; cs = 0; }
    if (hit & B_TRI) page ^= 1;
    if (sure > 0) sure--;
    if (hit & B_X && page) { if (sure) { cfg.fuelm = sure = 0; ui_toast("Plein not\xe9", "AUTONOMIE REMISE A ZERO"); cfg_save(); } else sure = 200; }
    if (hit & B_X && !page) cs = cs == 1 ? 0 : 1;                       // chrono arme : part tout seul au demarrage
    if (cs == 1) { chrono = 0; if (gps.speed >= 4) cs = 2; }
    else if (cs == 2) { chrono += dt; if (gps.speed >= 100) { cs = 3; if (!cfg.best || chrono < cfg.best) { cfg.best = chrono; cfg_save(); } au_beep(1); } else if (chrono > 60) cs = 0; }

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

// ---------- reglages ----------
static void scr_help(void) {
    static const char *h[][2] = {{"L / R", "CHANGER D'ECRAN"}, {"START", "LECTURE / PAUSE PARTOUT"}, {"SELECT", "ECRAN DE NUIT (SUR K7 : DECOR)"}, {"K7", "GAUCHE DROITE : PISTE (LONG : AVANCE)"}, {"", "HAUT BAS : SON    CARRE : ALEATOIRE"},
        {"CARTE", "HAUT BAS : ZOOM   STICK : EXPLORER"}, {"", "X : RECENTRER     CARRE : 2D / MODE 7"}, {"", "TRIANGLE : MENU   ROND : FIN GUIDAGE"}, {"BORD", "X : CHRONO 0-100  CARRE : ZERO"}, {"", "TRIANGLE : MOYENNE ET CARBURANT"}};
    grid_bg(); header("AIDE", "O RETOUR");
    for (int i = 0; i < 10; i++) { text3(6, 30 + i * 10, h[i][0], Y(6)); text3(38, 30 + i * 10, h[i][1], N(6)); }
}
enum { O_CAR, O_THEME, O_NIGHT, O_SCENE, O_SCAN, O_EQ, O_LOUD, O_SHUF, O_REP, O_AUTO, O_OFF, O_GPS, O_MAP, O_VIEW, O_ALERT, O_BEEP, O_CONSO, O_TANK, O_ODO, O_HELP, NOPT };
static void scr_set(int hit, int rep) {
    static int cur, top, help, sure;
    static const char *lab[NOPT] = {"Couleur Probe", "Cadrans", "\xc9" "clairage", "D\xe9" "cor K7", "Lignes CRT", "Son", "Volume route", "Lecture al\xe9" "atoire", "R\xe9p\xe9tition", "D\xe9marrage auto", "Arr\xeat contact coup\xe9",
        "Source GPS", "Carte", "Vue carte", "Alerte vitesse", "Bips de guidage", "Consommation", "R\xe9servoir", "Compteur \xe0 z\xe9ro", "Aide"};
    static const char *th[4] = {"VERT", "AMBRE", "ROUGE", "BLEU"}, *ca[6] = {"ROUGE", "BLANC", "NOIR", "BLEU", "VERT", "ARGENT"},
        *ni[3] = {"JOUR", "NUIT", "AUTO"}, *sc[3] = {"ARRIERE", "PROFIL", "CASSETTE"}, *oo[2] = {"NON", "OUI"}, *rp[3] = {"NON", "TOUT", "1 TITRE"}, *gp[3] = {"COUPE", "PSP-290", "DEMO"};
    if (help) { scr_help(); if (hit & (B_O | B_X)) help = 0; return; }
    int d = rep & B_RIGHT || hit & B_X ? 1 : rep & B_LEFT ? -1 : 0;
    move(&cur, &top, NOPT, 8, rep & (B_UP | B_DOWN));
    if (d) switch (cur) {
        case O_THEME: cfg.theme = (cfg.theme + d + 4) % 4; break;
        case O_CAR: cfg.car = (cfg.car + d + 6) % 6; break;
        case O_NIGHT: cfg.night = (cfg.night + d + 3) % 3; break;
        case O_SCENE: cfg.scene = (cfg.scene + d + 3) % 3; break;
        case O_SCAN: cfg.scan ^= 1; break;
        case O_EQ: au_set_eq(cfg.eq + d); break;
        case O_LOUD: cfg.loud ^= 1; break;
        case O_OFF: cfg.autooff ^= 1; break;
        case O_CONSO: cfg.conso += d; if (cfg.conso < 40) cfg.conso = 40; if (cfg.conso > 200) cfg.conso = 200; break;
        case O_TANK: cfg.tank += d; if (cfg.tank < 30) cfg.tank = 30; if (cfg.tank > 90) cfg.tank = 90; break;
        case O_SHUF: cfg.shuffle ^= 1; au_reshuffle(); break;
        case O_REP: cfg.repeat = (cfg.repeat + d + 3) % 3; break;
        case O_AUTO: cfg.autoplay ^= 1; break;
        case O_GPS: guide_end(); cfg.gps = (cfg.gps + d + 3) % 3; ui_loading("GPS"); gps_stop(); gps_start(); break;
        case O_MAP: guide_end(); panning = 0; ui_loading("LECTURE DE LA CARTE"); map_list_next(d); gps_start(); break;
        case O_VIEW: cfg.mode7 ^= 1; break;
        case O_ALERT: cfg.alert ^= 1; break;
        case O_BEEP: cfg.beep ^= 1; au_beep(1); break;
        case O_ODO: if (hit & B_X) { if (sure > 0) { cfg.odo = 0; cfg.odom = 0; sure = 0; } else sure = 200; } break;
        case O_HELP: if (hit & B_X) help = 1; break;
    }
    if (d && cur <= O_NIGHT) isnight = ui_is_night(), gfx_set_look(cfg.theme, cfg.car, ui_is_night());
    char odo[16], con[24], tan[16], b[48]; if (sure > 0) sure--;
    if (sure) strcpy(odo, "X : CONFIRMER"); else sprintf(odo, "%d KM", (int)cfg.odo);
    sprintf(con, "%d.%d L/100", cfg.conso / 10, cfg.conso % 10); sprintf(tan, "%d L", cfg.tank);
    const char *v[NOPT] = {ca[cfg.car % 6], th[cfg.theme & 3], ni[cfg.night], sc[cfg.scene % 3], oo[cfg.scan], eq_names[cfg.eq], oo[cfg.loud], oo[cfg.shuffle], rp[cfg.repeat], oo[cfg.autoplay], oo[cfg.autooff], gp[cfg.gps],
        cfg.map[0] ? cfg.map : "AUCUNE", cfg.mode7 ? "MODE 7" : "2D", oo[cfg.alert], oo[cfg.beep], con, tan, odo, ">"};
    grid_bg(); header("REGLAGES", "< > MODIFIER");
    for (int i = 0; i < 8; i++) {
        int k = top + i, y = 25 + i * 12; list_bar(y, 12, k == cur);
        text8(6, y + 2, lab[k], k == cur ? N(7) : N(5)); snprintf(b, 26, "%s", v[k]); text3(SW - 12 - w3(b), y + 4, b, k == cur ? Y(7) : B(6));
    }
    scrollbar(25, 96, NOPT, 8, top);
    if (cur <= O_NIGHT) {                                      // garage : apercu en direct
        panel(2, 62, 232, 61, K); clip_set(4, 57, 232, 123); rect(4, 64, 228, 38, isnight ? N(0) : W(6)); rect(4, 102, 228, 21, isnight ? K : W(5));
        clip_set(4, 64, 232, 102); glow(118, 84, 100, isnight ? N(1) : W(7), 12); clip_set(4, 57, 232, 123);
        if (T / 240 & 1) spr(&spr_ar_0, 30, 55); else { spr(isnight ? &spr_av_3 : &spr_av_0, 30, 55); if (isnight) { glow(30 + PHARE_AV0X, 55 + PHARE_AV0Y, 10, Y(6), 7); glow(30 + PHARE_AV1X, 55 + PHARE_AV1Y, 10, Y(6), 7); } }
        clip_reset();
    }
    rect(0, 123, SW, 13, K); text3(4, 127, gps_text(b), gps.state == GPS_FIX ? G(6) : Y(5));
    sprintf(b, "%d IMAGES/S", (int)(fps + .5f)); text3(SW - 4 - w3(b), 127, b, N(4));
}

static void scr_veille(void) {                                  // conduite de nuit : presque rien d'allume
    char b[16]; ScePspDateTime d; sceRtcGetCurrentClockLocalTime(&d);
    rect(0, 0, SW, SH, K); sprintf(b, "%02d:%02d", d.hour, d.minute); seg7(75, 46, 18, 34, 3, b, L_DIM, 0);
    if (car_kmh >= 3) { sprintf(b, "%d KM/H", (int)(car_kmh + .5f)); text8((SW - w8(b)) / 2, 92, b, limit && car_kmh > limit + 3 ? R(5) : L_DIM); }
    guide_mini(38, 14, 164);
}
// contact coupe : la prise allume-cigare ne donne plus rien, on previent puis on dort
static float off_s; static int was_on = -1, resume_play, avale;
int ui_power(int hit, float dt) {
    int on = !!scePowerIsPowerOnline();
    if (was_on == 1 && !on && cfg.autooff) { off_s = 30; resume_play = !au_paused; au_paused = 1; veille = 0; }
    was_on = on; if (off_s <= 0) return 0;
    if (on || hit) { off_s = 0; avale = hit != 0; if (resume_play) au_paused = 0; resume_play = 0; return 0; }
    off_s -= dt; if (off_s > 0) return 0;
    off_s = 0; return 1;
}
void ui_resumed(void) { was_on = -1; off_s = 0; if (resume_play) au_paused = 0; resume_play = 0; }
static void power_box(void) {
    if (off_s <= 0) return; char b[40]; dither(0, 0, SW, SH, K); panel(26, 44, 188, 46, N(1)); text8s(34, 50, "Contact coup\xe9", Y(6), K);
    sprintf(b, "MISE EN VEILLE DANS %d S", (int)off_s + 1); text3(34, 64, b, N(7)); text3(34, 74, "UNE TOUCHE POUR CONTINUER", N(5));
    rect(34, 82, 172, 3, N(0)); rect(34, 82, off_s * 172 / 30, 3, Y(5));
}

static int volet;
void ui_frame(int hit, int rep, int held, int lx, int ly, float dt) {
    static int alt, seen, low;
    if (off_s > 0 || avale) hit = rep = held = avale = 0;         // la touche qui annule la veille ne fait rien d'autre
    if (veille && hit & ~B_START) { veille = 0; hit = rep = held = 0; }
    else if (hit & B_SEL && scr != S_K7) { veille = 1; hit = rep = held = 0; }
    T++; gfx_t = T; spectrum(); cover_tick(); fps += (1 / (dt > .001f ? dt : .001f) - fps) * .05f;
    if (T % 64 == 1 && isnight != ui_is_night()) { isnight = ui_is_night(); gfx_set_look(cfg.theme, cfg.car, isnight); }   // feux et couleurs changent ensemble
    if (hit & (B_L | B_R)) { if (scr == S_SET) cfg_save(); scr = (scr + (hit & B_R ? 1 : NSCREEN - 1)) % NSCREEN; hit = rep = held = 0; }
    if (hit & B_START) au_toggle();
    if (alt > 0) alt--;
    if (cfg.alert && limit && car_kmh > limit + 5 && alt <= 0) { char b[24]; au_beep(2); alt = 600; if (scr != S_MAP) { sprintf(b, "Limite \xe0 %d", limit); ui_toast(b, street); } }
    if (au_gen != seen) { if (seen && scr != S_K7 && !veille) ui_toast(now.title, now.artist); seen = au_gen; }   // apres l'ouverture du fichier : c'est le bon titre
    if (cfg.fuelm && !low && T > 300 && cfg.tank * 1000.0f / cfg.conso - cfg.fuelm / 1000.0f < 60) { low = 1; ui_toast("Pense au plein", "CARTE > TRIANGLE > STATIONS-SERVICE"); }
    guide_tick();
    // le nom de rue et la limitation restent a jour hors de l'ecran carte
    static int st; if (scr != S_MAP && ++st % 30 == 0 && car_ok) map_street(car_x, car_y, street, sizeof street, &limit);
    if (veille) { advance(dt); scr_veille(); toast(); power_box(); return; }
    switch (scr) {
        case S_K7: scr_k7(hit, held, dt); break;
        case S_DISC: scr_disc(hit, rep); break;
        case S_MAP: scr_map(hit, rep, lx, ly, dt); break;
        case S_DASH: scr_dash(hit, dt); break;
        default: scr_set(hit, rep);
    }
    topbar(); if (scr == S_DASH) guide_mini(128, 14, 108); else if (scr != S_MAP) guide_mini(38, 12, 164);
    toast(); power_box();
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
