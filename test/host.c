// Banc d'essai : l'appli entiere sur une PSP simulee, 8 fois plus vite que le temps reel. `make -C test`
#define _GNU_SOURCE
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <errno.h>
#include <time.h>
#include "psp/stub.h"
#include "../src/app.h"
#ifndef VITE
#define VITE 8
#endif
int psp_main(int argc, char **argv);

// ---------- PSP simulee ----------
static volatile unsigned long long us; static volatile int frames, btn, power = 1, sleeps, stickx = 128, sticky = 128;
static char root[200] = "racine";
static const char *path(const char *p) { static __thread char b[4][900]; static __thread int k; k = (k + 1) & 3; snprintf(b[k], 900, "%s%s", root, strncmp(p, "ms0:", 4) ? p : p + 4); return b[k]; }
static Cb cbs[8]; static int ncb;
int sceKernelCreateCallback(const char *n, Cb f, void *a) { int k = !strcmp(n, "exit") ? 0 : 1; cbs[k] = f; ncb++; return k; }
int sceKernelRegisterExitCallback(int c) { return 0; } int scePowerRegisterCallback(int s, int c) { return 0; } int sceKernelSleepThreadCB(void) { for (;;) pause(); }
static struct { int (*f)(SceSize, void *); pthread_t t; } th[4096]; static int nth;          // la PSP supprime les taches finies ; ici on ne recycle pas
static void *tramp(void *a) { th[(intptr_t)a].f(0, 0); return 0; }
int sceKernelCreateThread(const char *n, int (*f)(SceSize, void *), int p, int st, int at, void *o) { th[nth].f = f; return nth++; }
int sceKernelStartThread(int t, int n, void *a) { return pthread_create(&th[t].t, 0, tramp, (void *)(intptr_t)t); }
int sceKernelWaitThreadEnd(int t, SceUInt *to) { struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_sec += 3; return pthread_timedjoin_np(th[t].t, 0, &ts); }
int sceKernelTerminateDeleteThread(int t) { return 0; } int sceKernelDelayThread(int u) { usleep(u / VITE + 1); return 0; } void sceKernelExitGame(void) {}
static sem_t sems[64]; static int nsem;
int sceKernelCreateSema(const char *n, int a, int i, int m, void *o) { sem_init(&sems[nsem], 0, i); return nsem++; }
int sceKernelWaitSema(int s, int n, SceUInt *to) { while (sem_wait(&sems[s]) < 0) {} return 0; } int sceKernelSignalSema(int s, int n) { return sem_post(&sems[s]); }
unsigned int sceKernelGetSystemTimeLow(void) { return us; }
int sceCtrlPeekBufferPositive(SceCtrlData *p, int n) { p->Buttons = btn; p->Lx = stickx; p->Ly = sticky; return 1; }
static volatile int pile = 80; int scePowerGetBatteryLifePercent(void) { return pile; }
int scePowerIsPowerOnline(void) { return power; } int scePowerRequestSuspend(void) { sleeps++; if (cbs[1]) cbs[1](0, PSP_POWER_CB_RESUME_COMPLETE, 0); return 0; }
static int h0 = 14; int sceRtcGetCurrentClockLocalTime(ScePspDateTime *d) { int s = us / 1000000; d->year = 2026; d->month = 6; d->day = 15 + (h0 + s / 3600) / 24; d->hour = (h0 + s / 3600) % 24; d->minute = s / 60 % 60; d->second = s % 60; d->microsecond = 0; return 0; }
static int gps_avance;                                          // secondes d'avance de l'heure du GPS sur l'horloge de la PSP
static void gps_heure(ScePspDateTime *d) {                       // le GPS donne l'heure UTC : 2 h de moins en juin (fuseau 60 min, heure d'ete)
    long long s = us / 1000000 + h0 * 3600LL - 7200 + gps_avance; d->year = 2026; d->month = 6; d->day = 15 + (int)(s / 86400); s %= 86400;
    d->hour = s / 3600; d->minute = s / 60 % 60; d->second = s % 60; d->microsecond = 0;
}
int sceUtilityGetSystemParamInt(int id, int *v) { *v = id == PSP_SYSTEMPARAM_ID_INT_TIMEZONE ? 60 : id == PSP_SYSTEMPARAM_ID_INT_DAYLIGHTSAVINGS ? 1 : 0; return 0; }
static int libre_test = 1 << 20;                                 // Ko libres sur la carte memoire simulee
int sceIoDevctl(const char *dev, unsigned int cmd, void *in, int inlen, void *out, int outlen) {
    if (cmd != 0x02425818 || inlen < (int)sizeof(void *) || strcmp(dev, "ms0:")) return -1;
    unsigned int *c = *(unsigned int **)in; c[0] = 1 << 20; c[1] = libre_test / 32; c[2] = 0; c[3] = 512; c[4] = 64; return 0;   // grappes de 32 Ko
}
static FILE *film; static int pcm = -1; static unsigned long long played; static double pow_sum; static long pow_n; static volatile int peak_out; static volatile double min_bloc; static volatile int vides, raz;   // blocs muets ; remise a zero faite par le fil audio lui-meme, sinon elle se perd
int sceAudioOutputPannedBlocking(int c, int l, int r, void *b) {
    if (raz) { pow_sum = 0; pow_n = 0; peak_out = 0; vides = 0; raz = 0; }
    short *s = b; double bl = 0; for (int i = 0; i < 2048; i++) { bl += (double)s[i] * s[i]; pow_sum += (double)s[i] * s[i]; if (abs(s[i]) > peak_out) peak_out = abs(s[i]); } pow_n += 2048; bl = sqrt(bl / 2048); if (bl < min_bloc) min_bloc = bl; if (bl < 1) vides++;
    if (pcm >= 0) pwrite(pcm, s, 4096, played * 4);
    played += 1024; while (played * 1000000 / 44100 > us) usleep(300); if (played * 1000000 / 44100 + 200000 < us) played = us * 44100 / 1000000; return 0;
}
int sceIoOpen(const char *p, int f, int m) { return open(path(p), (f & 2 ? O_WRONLY : O_RDONLY) | (f & 0x200 ? O_CREAT : 0) | (f & 0x400 ? O_TRUNC : 0), 0666); }
int sceIoRead(int f, void *b, int n) { return read(f, b, n); } int sceIoWrite(int f, const void *b, int n) { return write(f, b, n); } int sceIoLseek32(int f, int o, int w) { return lseek(f, o, w); } int sceIoClose(int f) { return close(f); }
int sceIoMkdir(const char *p, int m) { return mkdir(path(p), 0777); } int sceIoRemove(const char *p) { return unlink(path(p)); } int sceIoRename(const char *a, const char *b) { return rename(path(a), path(b)); }
static DIR *dirp[16]; static char dpath[16][900];
int sceIoDopen(const char *p) { for (int i = 0; i < 16; i++) if (!dirp[i]) { if (!(dirp[i] = opendir(path(p)))) return -1; snprintf(dpath[i], 900, "%s", path(p)); return i; } return -1; }
int sceIoDread(int d, SceIoDirent *e) { struct dirent *q = readdir(dirp[d]); if (!q) return 0; char b[1200]; struct stat st; snprintf(b, sizeof b, "%s/%s", dpath[d], q->d_name); stat(b, &st); e->d_stat.st_mode = S_ISDIR(st.st_mode); e->d_stat.st_size = st.st_size; snprintf(e->d_name, 256, "%s", q->d_name); return 1; }
int sceIoDclose(int d) { closedir(dirp[d]); dirp[d] = 0; return 0; }
// GPS : roule tout droit, ou suit l'itineraire quand `suit` vaut 1
static volatile double glat = 51.5079, glon = -0.1281; static volatile float gkmh, gcap; static volatile int gfix = 1, suit, gsat = 9; volatile int usb_err, usb_etat = PSP_USBGPS_STATE_WORKING;
int sceUsbGpsGetData(SceUsbGpsPositionData *p, SceUsbGpsSatelliteData *s) {
    static unsigned long long l; static float done; static int was; float dt = l ? (us - l) / 1e6f : 0; l = us; float m = gkmh / 3.6f * dt;
    if (suit && rt_state == RT_OK && rt_n > 1) {
        static const RPoint *vu; static float vt; if (!was || rt_pts != vu || rt_total != vt) { done = 0; vu = rt_pts; vt = rt_total; }   // nouveau trajet : il part de la voiture
        done += m; int i = 0; while (i < rt_n - 2 && rt_pts[i + 1].d < done) i++;
        float len = rt_pts[i + 1].d - rt_pts[i].d, f = len > 0 ? (done - rt_pts[i].d) / len : 1; if (f > 1) f = 1; if (f < 0) f = 0; double a, b;
        int dx = rt_pts[i + 1].x - rt_pts[i].x, dy = rt_pts[i + 1].y - rt_pts[i].y; world_to_ll(rt_pts[i].x + dx * f, rt_pts[i].y + dy * f, &a, &b); glat = a; glon = b;
        if (dx || dy) gcap = fmodf(atan2f(dx, -dy) * 57.29578f + 360, 360); was = 1;
    } else { was = 0; glat += m * cos(gcap / 57.29578) / 111320; glon += m * sin(gcap / 57.29578) / 111320 / cos(glat / 57.29578); }
    gps_heure(&p->datetime); p->quality = p->mode = gfix; p->latitude = glat; p->longitude = glon; p->speed = gkmh; p->course = gcap; p->altitude = 35; p->hdop = 1;
    s->num_sv_view = gsat; for (int i = 0; i < gsat; i++) { s->sv_view[i].id = i * 3 + 1; s->sv_view[i].snr = 25 + i * 2; s->sv_view[i].used = gfix && i < 7; } return 0;
}

static const unsigned int *clut; static const unsigned char *tex; static char want[64]; static volatile int saved;
void sceGuClutLoad(int n, const void *p) { clut = p; } void sceGuTexImage(int l, int w, int h, int s, const void *p) { tex = p; } void *sceGuGetMemory(int n) { static double m[2048]; return m; }
void sceGuSwapBuffers(void) {
    if (want[0] && !saved) { char b[120]; snprintf(b, sizeof b, "images/%s.ppm", want); FILE *f = fopen(b, "wb"); fprintf(f, "P6 240 136 255\n"); for (int y = 0; y < 136; y++) for (int x = 0; x < 240; x++) fwrite(&clut[tex[y * 256 + x]], 1, 3, f); fclose(f); saved = 1; }
    if (film && frames & 1) { static unsigned char im[240 * 136 * 3]; for (int y = 0, k = 0; y < 136; y++) for (int x = 0; x < 240; x++, k += 3) memcpy(im + k, &clut[tex[y * 256 + x]], 3); fwrite(im, 1, sizeof im, film); }
    us += 16667; frames++; usleep(16667 / VITE - 400);
}

// ---------- scenarios ----------
static int bad, total;
#define CHECK(c, ...) do { total++; int ok_ = (c); if (!ok_) bad++; printf("%s  ", ok_ ? "ok   " : "ECHEC"); printf(__VA_ARGS__); printf("\n"); fflush(stdout); } while (0)
static void attend(float s) { int f = frames + s * 60; while (frames < f) usleep(200); }
static void appui(int b) { btn = b; attend(.07f); btn = 0; attend(.12f); }
static void photo(const char *n) { snprintf(want, sizeof want, "%s", n); saved = 0; while (!saved) usleep(200); want[0] = 0; }
static int jusqua(int state, float s) { for (; s > 0 && rt_state != state; s -= .1f) attend(.1f); return rt_state == state; }
static double niveau(float s) { raz = 1; while (raz) attend(.01f); attend(s); return sqrt(pow_sum / (pow_n + 1)); }
#define UP PSP_CTRL_UP
#define DOWN PSP_CTRL_DOWN
#define LEFT PSP_CTRL_LEFT
#define RIGHT PSP_CTRL_RIGHT
#define X PSP_CTRL_CROSS
#define O PSP_CTRL_CIRCLE
#define SQ PSP_CTRL_SQUARE
#define TRI PSP_CTRL_TRIANGLE
#define R1 PSP_CTRL_RTRIGGER
#define L1 PSP_CTRL_LTRIGGER
static int depart;
int ui_etat(int *r); int ui_eco(void); int ui_drapeaux(void); int ui_liste(int *sur);

static void essai1(void) {                                     // ancien fichier de reglages, musique, guidage, coupure de contact
    attend(.2f); cfg.ecran = 0; cfg.aide = 0; attend(6.7f); photo("01_logo"); attend(1.6f); photo("02_k7");
    CHECK(ntracks == 6, "6 morceaux trouves sur toute la carte, sans les bruitages des jeux (%d)", ntracks);
    CHECK(cfg.odo == 60000 && cfg.nfav == 1 && cfg.theme == 1, "ancien fichier de reglages relu : %d km, %d favori", (int)cfg.odo, cfg.nfav);
    CHECK(cfg.conso == 90 && cfg.tank == 58 && cfg.autooff == 1, "nouveaux reglages a leur valeur par defaut");
    CHECK(au_index >= 0 && !au_paused && au_pos() > 100, "la musique demarre (%d ms)", au_pos());
    appui(R1); attend(.2f); photo("03_disques"); appui(R1); attend(1);
    for (int i = 0; i < ntracks; i++) {                        // le titre affiche suit bien la piste
        int g = au_gen; appui(RIGHT); attend(.6f); char n[96]; lib_name(tracks[au_index].path, n, 96);
        CHECK(au_gen != g && !strcmp(now.path, tracks[au_index].path), "piste %d : %s / %s", au_index, now.title, now.artist);
        if (!strcmp(now.fmt, "FLAC")) { attend(.5f); CHECK(now.artlen > 0 && cover_ok, "pochette lue dans le FLAC"); appui(L1); appui(L1); appui(PSP_CTRL_SELECT); appui(PSP_CTRL_SELECT); attend(5); photo("04_flac"); appui(PSP_CTRL_SELECT); appui(R1); appui(R1); }
    }
    // volume route, sur le morceau faible
    for (int i = 0; i < ntracks && !strstr(now.path, "faible"); i++) { appui(RIGHT); attend(.4f); }
    cfg.loud = 0; attend(2); double a = niveau(2); int va = vides, pa_ = au_pos(); cfg.loud = 1; attend(3); double b = niveau(2); printf("       faible : %.0f puis %.0f, blocs muets %d et %d, position %d puis %d ms, %s\n", a, b, va, vides, pa_, au_pos(), now.path);
    CHECK(a > 0 && b / a > 2 && b / a < 4 && peak_out < 32767, "volume route : passage faible x%.1f, crete %d", b / a, peak_out);
    for (int i = 0; i < ntracks && !strstr(now.path, "fort"); i++) { appui(RIGHT); attend(.4f); }
    attend(1); peak_out = 0; cfg.loud = 0; attend(1.5f); a = niveau(1.5f); cfg.loud = 1; attend(1.5f); b = niveau(1.5f); CHECK(b / a > .9 && b / a < 1.5 && peak_out < 32768, "volume route : morceau deja a 65 %% x%.2f, crete %d", b / a, peak_out);
    cfg.loud = 0; cfg.repeat = 2;                              // un seul morceau en boucle : pas de bulle sur les images
    // compteur
    int m0 = cfg.odo * 1000 + cfg.odom; gkmh = 90; gcap = 80; attend(40); gkmh = 0; attend(4); int m1 = cfg.odo * 1000 + cfg.odom;
    CHECK(abs(m1 - m0 - 1000) < 80, "compteur a 60 000 km : 40 s a 90 km/h = %d m", m1 - m0);
    CHECK(trip_s > 35 && trip_s < 46, "temps de roulage %d s", (int)trip_s);
    // guidage : favori, puis sens de la marche
    glat = 51.5079; glon = -0.1281; attend(2); int ut[2];
    appui(TRI); photo("05_menu"); appui(DOWN); appui(DOWN); appui(X); photo("06_favoris"); appui(X);
    CHECK(jusqua(RT_OK, 20), "itineraire calcule : %d m, %d manoeuvres", (int)rt_total, rt_nmv); int long0 = rt_total, cap = atan2f(rt_pts[1].x - rt_pts[0].x, rt_pts[0].y - rt_pts[1].y) * 57.29578f + 360;
    attend(.3f); CHECK((ui_drapeaux() & 1) && !cfg.going && cfg.nrec == 1, "apercu avant de partir : %s", cfg.rec[0].name); photo("06b_apercu");
    appui(RIGHT); CHECK(jusqua(RT_OK, 20) && cfg.route == 1 && rt_total <= long0 + 1 && (ui_drapeaux() & 1), "apercu, droite : trajet court %d m (rapide %d m)", (int)rt_total, long0); photo("06c_apercu_court"); appui(LEFT); jusqua(RT_OK, 20);
    appui(X); attend(.2f); CHECK(cfg.going && cfg.route == 0 && !(ui_drapeaux() & 1), "X : c'est parti, destination memorisee");
    for (int k = 0; k < 2; k++) { glat = 51.5079; glon = -0.1281; gcap = (cap + 180 * k) % 360; gkmh = 10; attend(.3f); while (car_kmh < 8.5f) attend(.05f); rt_go(rt_dx, rt_dy, rt_dest); attend(.1f); jusqua(RT_OK, 20); ut[k] = rt_mv[0].type == MV_UTURN; gkmh = 0; attend(1); }
    CHECK(!ut[0], "dans le bon sens : pas de demi-tour"); int nd = 0, nl = 0; static const double dep[5][2] = {{51.5155, -0.1180}, {51.5125, -0.1390}, {51.5200, -0.1300}, {51.5060, -0.0950}, {51.5180, -0.1050}};
    for (int q = 0; q < 5; q++) {                              // ailleurs : repartir a contresens doit donner un demi-tour ou un autre chemin
        glat = dep[q][0]; glon = dep[q][1]; attend(1.5f); rt_go(rt_dx, rt_dy, rt_dest); attend(.1f); if (!jusqua(RT_OK, 20)) continue;
        int l0 = rt_total, c = atan2f(rt_pts[1].x - rt_pts[0].x, rt_pts[0].y - rt_pts[1].y) * 57.29578f + 540; gcap = c % 360; gkmh = 10; attend(.3f); while (car_kmh < 8.5f) attend(.05f);
        rt_go(rt_dx, rt_dy, rt_dest); attend(.1f); jusqua(RT_OK, 20); gkmh = 0; nd += rt_mv[0].type == MV_UTURN; nl += abs((int)rt_total - l0) > 20; attend(1);
    }
    CHECK(nd + nl >= 2, "a contresens, 5 departs : %d demi-tours, %d autres chemins", nd, nl); glat = 51.5079; glon = -0.1281; attend(1.5f); rt_go(rt_dx, rt_dy, rt_dest); attend(.1f); jusqua(RT_OK, 20);
    suit = 1; gkmh = 45; attend(4); photo("07_carte");
    for (int k = 0; k < 2; k++) { cfg.night = k; attend(1.2f); float e = 0; for (int i = 0; i < 3000 && fabsf(e) < 14; i++) { usleep(300); e = fmodf(gps.course - car_hdg + 900, 360) - 180; } attend(.15f); photo(k ? "07c_nuit" : "07b_virage"); } cfg.night = 0; attend(1.2f);
    appui(R1); attend(.5f); photo("08_bord"); appui(TRI); attend(.3f); photo("09_bord2");
    appui(X); appui(X); CHECK(cfg.fuelm < 100, "plein note"); attend(4.5f); appui(R1); appui(R1);
    float dist = 9999; for (int i = 0; i < 1500 && dist > 110; i++) { attend(.05f); if (rt_state != RT_OK) break; rt_next(&dist); } photo("10_k7_guidage");
    appui(L1); appui(PSP_CTRL_SELECT); attend(.2f); photo("11_nuit"); appui(O); attend(.2f);
    gkmh = 70; CHECK(jusqua(RT_ARRIVED, 400), "arrivee a destination"); attend(1); photo("12_arrivee"); CHECK(!cfg.going, "rien a reprendre apres l'arrivee"); gkmh = suit = 0; attend(9); cfg.repeat = 1;
    // coupure de contact
    au_paused = 0; power = 0; attend(3); CHECK(au_paused && !sleeps, "contact coupe : pause"); photo("13_contact"); power = 1; attend(.5f); CHECK(!au_paused && !sleeps, "le courant revient : la musique reprend");
    power = 0; attend(2); appui(X); attend(32); CHECK(!au_paused && !sleeps, "une touche annule la veille"); power = 1; attend(1); power = 0; attend(31); CHECK(sleeps == 1, "veille au bout de 30 s"); attend(1); CHECK(!au_paused, "la musique repart au reveil"); power = 1;
    // reglages : toutes les lignes
    for (int i = 0; i < 7; i++) appui(DOWN); photo("14_reglages"); appui(TRI); appui(TRI); for (int i = 0; i < 4; i++) appui(DOWN); photo("15_reglages"); appui(SQ); appui(SQ);
    // trajet a reprendre au prochain demarrage
    for (int i = 0; i < 3; i++) appui(R1); attend(.3f); glat = 51.5079; glon = -0.1281; attend(3); appui(TRI); appui(DOWN); appui(X); photo("16_trajets"); appui(X); CHECK(jusqua(RT_OK, 20) && (ui_drapeaux() & 1) && !cfg.going, "derniers trajets : apercu");
    suit = 1; gkmh = 40; for (int i = 0; i < 90 && !cfg.going; i++) attend(.1f); CHECK(cfg.going && !(ui_drapeaux() & 1), "la voiture roule : le guidage part tout seul"); attend(.2f); photo("16b_cest_parti"); gkmh = suit = 0; attend(1);
}
static void essai2(void) {                                     // on remet le contact : tout doit revenir
    attend(9); CHECK(cfg.odo >= 60000 && cfg.nfav == 1 && cfg.nrec == 1, "reglages relus"); CHECK(jusqua(RT_OK, 20), "trajet repris tout seul vers %s", rt_dest); attend(.3f); photo("17_repris"); CHECK(au_pos() > 0 && !au_paused, "musique reprise");
}
static int dans(const char *p, const char *q);
static void essai3(void) {                                     // ni musique, ni carte, ni satellites, fichier abime : on essaie toutes les touches
    static const int t[] = {UP, DOWN, LEFT, RIGHT, X, O, SQ, TRI, R1, L1, PSP_CTRL_SELECT, PSP_CTRL_START}; attend(9); srand(7);
    if (!strcmp(root, "vide")) CHECK(dans("/PSP/GAME/PROBE/rapport.txt", "Reglages illisibles : remis a zero") && dans("/PSP/GAME/PROBE/rapport.txt", "abime.pmp : ce n'est pas une carte PROBE"), "carte memoire abimee : note dans le rapport");
    for (int i = 0; i < 1500; i++) { btn = t[rand() % 12]; stickx = rand() % 20 ? 128 : rand() % 256; attend(.034f); btn = 0; attend(.034f); if (i % 300 == 299) power ^= 1; if (cfg.gps != 1 && rand() % 9 == 0) gfix ^= 1; }
    CHECK(1, "1500 touches au hasard sans plantage");
}
static int existe(const char *p) { struct stat st; return !stat(path(p), &st) && st.st_size > 0; }
static int viole(void) {                                       // l'itineraire affiche passe-t-il par un virage interdit ?
    int n = 0; for (int i = 1; i + 2 < rt_n - 1; i++) for (int k = 0; k < map_nbans; k++) { Ban *b = &map_bans[k]; Node *f = &map_nodes[b->from], *v = &map_nodes[b->via], *t = &map_nodes[b->to];
        if (v->x == rt_pts[i + 1].x && v->y == rt_pts[i + 1].y && f->x == rt_pts[i].x && f->y == rt_pts[i].y && t->x == rt_pts[i + 2].x && t->y == rt_pts[i + 2].y) n++; }
    return n;
}
static void essai4(void) {                                     // musique, voix, interdictions, etapes, journal, habillages
    attend(10); cfg.ecran = 0; cfg.aide = 0; cfg.fondu = 4; cfg.autooff = 0; rt_stop(); cfg.going = 0; attend(.3f);
    // bibliotheque
    for (int i = 0; i < 100 && !lib_done; i++) attend(.1f); CHECK(lib_done && existe("/PSP/GAME/PROBE/titres.idx"), "titres indexes"); int l[32], n = lib_list(0, l);
    CHECK(nlists == 1 && n == 2 && strstr(tracks[l[0]].path, "02 faible") && strstr(tracks[l[1]].path, "pochette"), "liste M3U venue d'un PC : %d morceaux", n);
    char f[8]; fold("\xe9\xc0\xfcz", f, 8); CHECK(!strcmp(f, "EAUZ"), "accents ignores : %s", f);
    n = lib_find("POCHETTE", l, 32); CHECK(n >= 1 && strstr(tracks[l[0]].path, "flac"), "recherche par nom : %d", n); if (tracks[l[0]].ar[0]) { char u[96]; fold(tracks[l[0]].ar, u, 23); CHECK(lib_find(u, l, 32) >= 1, "recherche par artiste : %s", u); }
    int a0 = au_index, nf = lib_favs(0); appui(O); CHECK(tracks[a0].fav && lib_favs(0) == nf + 1 && existe("/PSP/GAME/PROBE/favoris.m3u"), "favori ajoute"); photo("20_favori");
    appui(R1); attend(.2f); appui(DOWN); photo("21_disques"); appui(DOWN); appui(DOWN); appui(DOWN); appui(DOWN); appui(X); photo("22_liste"); appui(X); attend(.5f); int q; au_qpos(&q); CHECK(q == 2 && cfg.queue[0] == 'L', "la liste est en lecture (%d morceaux)", q);
    appui(R1); appui(TRI); appui(RIGHT); appui(RIGHT); appui(RIGHT); appui(RIGHT); appui(RIGHT); appui(X); attend(.2f); photo("23_chercher"); appui(O); appui(L1); attend(5);
    // fondu : jamais de blanc entre deux morceaux
    int k = 0; for (int i = 0; i < ntracks; i++) if (strstr(tracks[i].path, "01 fort")) k = i; cfg.repeat = 1; au_queue_dir(-1); au_play(k, 0); attend(1); au_seek(now.ms - 7000); attend(1); min_bloc = 1e9; int g = au_gen; for (int i = 0; i < 120 && au_gen == g; i++) attend(.1f); attend(5);
    CHECK(au_gen != g && min_bloc > 150, "fondu : le passage le plus faible reste a %d", (int)min_bloc); CHECK(au_pos() > 1500 && au_pos() < 9000, "position du nouveau morceau %d ms", au_pos());
    cfg.fondu = 0; au_play(k, 0); attend(1); au_seek(now.ms - 4000); g = au_gen; for (int i = 0; i < 90 && au_gen == g; i++) attend(.1f); attend(1); CHECK(au_gen != g && !au_paused, "sans fondu : enchainement normal"); cfg.fondu = 4;
    // egaliseur
    cfg.loud = 0; cfg.repeat = 2; au_set_eq(0); au_play(k, 0); attend(2); double e0 = niveau(2); for (int i = 0; i < 5; i++) cfg.band[i] = -12; au_set_eq(6); attend(.5f); double e1 = niveau(2); CHECK(e1 < e0 * .45, "egaliseur tout en bas : x%.2f", e1 / e0);
    for (int i = 0; i < 5; i++) cfg.band[i] = (int[5]){9, 4, -3, 2, 7}[i]; au_set_eq(6); attend(1); CHECK(peak_out < 32768, "egaliseur perso");
    // voix
    au_paused = 1; attend(1); e0 = niveau(.5f); int ok = au_say(V_200, V_DROITE); attend(.4f); e1 = niveau(1.2f); CHECK(ok && e0 < 5 && e1 > 800, "voix audible (%d)", (int)e1); attend(3); CHECK(!au_speaking, "la phrase se termine"); au_paused = 0; attend(1);
    e0 = niveau(1); au_say(V_ARRIVE, -1); attend(2.5f); attend(1); e1 = niveau(1); CHECK(e1 > e0 * .5, "la musique remonte apres la voix");
    // interdictions de tourner
    CHECK(map_nbans > 50, "%d virages interdits dans la carte", map_nbans); int sans = 0, avec = 0, faits = 0, nb = map_nbans; gkmh = 0; glat = 51.5079; glon = -0.1281; attend(2); srand(3);
    for (int i = 0; i < 40; i++) { Node *d = &map_nodes[rand() % map_nnodes]; map_nbans = 0; rt_go(d->x, d->y, "t"); attend(.1f); int o = jusqua(RT_OK, 10); map_nbans = nb; if (!o) continue; sans += viole() > 0; rt_go(d->x, d->y, "t"); attend(.1f); if (jusqua(RT_OK, 10)) { faits++; avec += viole() > 0; } }
    CHECK(faits > 25 && !avec && sans, "%d trajets : %d en infraction avant, %d maintenant", faits, sans, avec);
    Node *d = &map_nodes[map_nnodes / 5]; float lg[2], tp[2]; for (int m = 0; m < 2; m++) { cfg.route = m; rt_go(d->x, d->y, "t"); attend(.1f); jusqua(RT_OK, 10); lg[m] = rt_total; tp[m] = rt_secs; } cfg.route = 0; CHECK(lg[1] <= lg[0] + 1 && tp[1] >= tp[0] - 1, "rapide %d m %d s, court %d m %d s", (int)lg[0], (int)tp[0], (int)lg[1], (int)tp[1]); rt_stop();
    // etapes
    appui(R1); appui(R1); attend(.5f); appui(TRI); photo("24_menu"); for (int i = 0; i < 3; i++) appui(DOWN); appui(X); appui(DOWN); appui(X); attend(.2f); photo("25_parkings"); appui(X); jusqua(RT_OK, 15); appui(X); CHECK(rt_state == RT_OK && cfg.going, "parking choisi : %s", cfg.dest.name); attend(3);
    appui(TRI); appui(DOWN); appui(DOWN); appui(X); appui(X); attend(.2f); photo("26_etape"); appui(X); CHECK(jusqua(RT_OK, 15) && cfg.nstep == 1, "etape ajoutee : %s", cfg.step[0].name); appui(TRI); for (int i = 0; i < 5; i++) appui(DOWN); appui(X); photo("27_etapes"); appui(O); appui(O);
    int j0 = ntrips, jm = ntrips ? trips[0].m : 0; suit = 1; gkmh = 60; for (int i = 0; i < 4000 && cfg.nstep; i++) { attend(.1f); if (i == 80) photo("28_voix"); } CHECK(!cfg.nstep && cfg.going, "etape atteinte, on continue"); CHECK(jusqua(RT_ARRIVED, 400), "arrivee finale"); suit = 0; gkmh = 0; attend(10);
    CHECK(ntrips >= 1 && (ntrips > j0 || trips[0].m > jm) && trips[0].m > 1000, "journal : %d trajets, le dernier fait %d m en %d s", ntrips, trips[0].m, trips[0].s); jr_save(1); CHECK(existe("/PSP/GAME/PROBE/journal.csv"), "journal pour tableur"); int y, m, dd; jr_date(jr_now(), &y, &m, &dd); CHECK(y == 2026 && m == 6 && dd == 15, "dates : %d/%d/%d", dd, m, y);
    appui(R1); appui(TRI); appui(TRI); attend(.2f); photo("29_journal"); appui(TRI);
    // ecrans
    appui(R1); appui(DOWN); appui(X); for (int i = 0; i < 40; i++) appui(UP); attend(.2f); photo("30_peinture"); CHECK(cfg.car == 6, "peinture perso"); appui(O); appui(TRI); appui(DOWN); attend(.1f); photo("31_reglages"); appui(X); attend(.2f); photo("32_egaliseur"); appui(O);
    cfg.car = 0; appui(R1); attend(5); for (int i = 0; i < 3; i++) { cfg.facade = i; cfg.meteo = i; cfg.scene = 0; attend(1.3f); char b[32]; sprintf(b, "33_facade%d", i); photo(b); } cfg.scene = 1; attend(1); photo("34_pluie"); cfg.night = 1; attend(1.5f); photo("35_pluie_nuit"); cfg.scene = 0; attend(1); photo("36_nuit"); cfg.night = 0; cfg.meteo = 1; cfg.scene = 3; attend(2); photo("37_plateau"); attend(1.2f); photo("38_plateau"); cfg.night = 1; attend(2.5f); photo("39_plateau_nuit"); cfg.night = 0; cfg.meteo = 0; cfg.scene = 0; au_paused = 1; attend(33); photo("40_plateau_seul"); au_paused = 0;
}
static void poser(int x, int y) { double a, b; world_to_ll(x, y, &a, &b); glat = a; glon = b; }
static void essai5(void) {                                     // trace, zones, pause, paroles, reprise, ecoutes, decors
    attend(9); cfg.ecran = 0; cfg.aide = 0; cfg.autooff = 0; cfg.fondu = 0; cfg.night = 0; cfg.meteo = 0; cfg.scene = 0; cfg.facade = 0; cfg.loud = 0; rt_stop(); cfg.going = 0; suit = 0; gkmh = 0; au_paused = 0; attend(.5f);
    int a = -1, b = -1, ms, l[60]; for (int i = 0; i < ntracks; i++) { if (strstr(tracks[i].path, "MUSIC/Essai MP3/01 fort")) a = i; if (strstr(tracks[i].path, "pochette")) b = i; }
    // paroles
    lib_queue("D", a); cfg.repeat = 2; au_play(a, 0); attend(1); CHECK(lrc_n == 6, "paroles : %d lignes", lrc_n); au_seek(9000); attend(1.5f); CHECK(!strncmp(lrc_txt(lrc_at(au_pos())), "Deuxi\xe8me ligne", 14), "ligne en cours : %s", lrc_txt(lrc_at(au_pos())));
    photo("41_paroles"); cfg.paroles = 2; attend(.2f); photo("42_paroles2"); cfg.paroles = 1;
    // ecoutes et reprise
    int p0 = tracks[a].plays; attend(now.ms < 60000 ? now.ms / 2000 + 2 : 32); CHECK(tracks[a].plays == p0 + 1 && lib_top(l) >= 1, "ecoute comptee : %d", tracks[a].plays); au_seek(12000); attend(1.2f); int q = au_pos();
    lib_queue("D", b); au_play(b, 0); attend(1); int r = rep_get("D", a, &ms); CHECK(r == a && abs(ms - q) < 400, "le dossier reprendra a %d ms (quitte a %d)", ms, q); lib_save(); CHECK(existe("/PSP/GAME/PROBE/reprises.dat") && existe("/PSP/GAME/PROBE/ecoutes.dat"), "ecoutes et reprises enregistrees");
    appui(R1); for (int i = 0; i < 5 + nlists + tracks[a].dir; i++) appui(DOWN); appui(X); attend(.2f); photo("43_reprise"); appui(X); attend(1.2f); CHECK(au_index == a && au_pos() > ms && au_pos() < ms + 4000, "dossier rouvert : piste %d a %d ms", au_index, au_pos()); attend(4.5f);
    appui(R1); appui(O); for (int i = 0; i < 20; i++) appui(UP); appui(L1);
    // cassette qui se retourne
    cfg.scene = 2; attend(.5f); appui(R1); appui(L1); lib_queue("D", b); au_play(b, 0); attend(.1f); for (int i = 0; i < 4; i++) { char n[32]; sprintf(n, "44_cassette%d", i); photo(n); attend(.19f); } attend(1); photo("45_cassette");
    // zone de danger et rappel de pause
    cfg.scene = 0; CHECK(map_nzones > 5, "%d zones de danger", map_nzones); Zone *z = &map_zones[0]; poser(z->x, z->y); gkmh = 35; gcap = 0; attend(2); CHECK(zone_ici, "dans la zone"); photo("46_zone"); appui(R1); appui(R1); attend(.4f); photo("47_zone_carte"); cfg.zones = 0; attend(1); CHECK(!zone_ici, "alerte coupee"); cfg.zones = 1; attend(4);
    int etroite = 0; for (int i = 0; i < map_nzones; i++) etroite += map_zones[i].r < 300; CHECK(!etroite, "aucune zone de moins de 600 m de large");
    gkmh = 50; attend(1.5f); route_s = 7199; attend(1.2f); CHECK(route_s < 7000, "pause proposee apres deux heures"); photo("48_pause"); attend(4);
    // trace
    glat = 51.5079; glon = -0.1281; gkmh = 0; attend(2); Node *d = &map_nodes[map_nnodes / 5]; rt_go(d->x, d->y, "Bout du trajet"); attend(.1f); jusqua(RT_OK, 15); cfg.dest.x = d->x; cfg.dest.y = d->y; strcpy(cfg.dest.name, "Bout du trajet"); suit = 1; gkmh = 50; attend(6); photo("49_bandeau");
    jusqua(RT_ARRIVED, 400); gkmh = suit = 0; attend(9); Node *t; int n = tr_load(trips[0].t0, &t); CHECK(n > 20, "trace : %d points", n); float m = 0; for (int i = 1; i < n; i++) { float e = dist_m(t[i - 1].x, t[i - 1].y, t[i].x, t[i].y); if (e < 400) m += e; } CHECK(m > 800, "longueur de la trace %d m", (int)m); free(t);
    rt_stop(); appui(R1); appui(TRI); appui(TRI); attend(.2f); photo("50_journal"); appui(X); attend(.8f); photo("51_trace"); appui(O); attend(.2f); appui(L1); appui(L1);
    // decors et ambiances
    au_paused = 0; cfg.scene = 4; gkmh = 78; suit = 0; gcap = 10; attend(3); photo("52_interieur"); cfg.night = 1; attend(1.5f); photo("53_interieur_nuit"); cfg.night = 0; gkmh = 0; attend(2); photo("54_interieur_arret");
    for (int i = 3; i < 5; i++) for (int s = 0; s < 2; s++) { cfg.scene = s; cfg.night = 0; cfg.meteo = i; attend(1.3f); char c[32]; sprintf(c, "55_meteo%d%d", i, s); photo(c); cfg.night = 1; attend(1.8f); sprintf(c, "55_meteo%d%dn", i, s); photo(c); }
    cfg.meteo = 0; cfg.scene = 1; cfg.night = 3; attend(1.8f); photo("56_aube"); cfg.night = 4; attend(1.3f); photo("57_couchant"); cfg.meteo = 1; cfg.scene = 3; attend(.5f); photo("57_couchant2"); { int bave = 0; for (int i = 0; i < 12; i++) { attend(.7f); int f = frames; while (frames == f) usleep(100); for (int y = 14; y < 46; y++) for (int x = 2; x < 30; x++) { const unsigned char *c = (void *)&clut[tex[y * 256 + x]]; bave += c[0] < 60; } } CHECK(!bave, "plateau : le fond est bien efface (%d)", bave); } photo("57_plateau"); cfg.scene = 1; cfg.meteo = 0; cfg.night = 0; attend(1.3f);
    cfg.night = 1; for (int i = 0; i < 9; i++) { char c[32]; sprintf(c, "58_phares%d", i); photo(c); attend(.2f); } cfg.night = 0; attend(1.5f);
    // ecran de veille
    cfg.ecran = 1; attend(123); photo("59_ecran"); cfg.night = 1; attend(1.2f); photo("59_ecran_nuit"); cfg.night = 0; appui(O); attend(.1f); photo("60_retour"); cfg.ecran = 2;
}
static int dans(const char *p, const char *q) { static char b[8192]; FILE *f = fopen(path(p), "rb"); if (!f) return 0; int n = fread(b, 1, sizeof b - 1, f); b[n] = 0; fclose(f); return strstr(b, q) != 0; }
static int couleurs(int y0, int y1) { int f = frames, n = 0; while (frames == f) usleep(100); char vu[256] = {0}; for (int y = y0; y < y1; y++) for (int x = 0; x < 240; x++) vu[tex[y * 256 + x]] = 1; for (int i = 0; i < 256; i++) n += vu[i]; return n; }
static void essai7(void) {                                     // visualiseurs, mix, diagnostic GPS, gros affichage
    static const char *rap = "/PSP/GAME/PROBE/diagnostic.txt"; char c[40]; attend(9); cfg.ecran = 0; cfg.aide = 0; cfg.autooff = 0; cfg.fondu = 0; cfg.night = 0; cfg.meteo = 0; cfg.facade = 0; cfg.gros = 0; cfg.paroles = 1; rt_stop(); cfg.going = 0; suit = 0; gkmh = 0; au_paused = 0; attend(.5f);
    int a = 0; for (int i = 0; i < ntracks; i++) if (strstr(tracks[i].path, "MUSIC/Essai MP3/01 fort")) a = i;
    // visualiseurs
    lib_queue("D", a); cfg.repeat = 2; au_play(a, 0); cfg.scene = 4; attend(.5f);
    for (int i = 5; i < 8; i++) { appui(PSP_CTRL_SELECT); attend(1.5f); CHECK(cfg.scene == i, "decor %d", i); sprintf(c, "70_visu%d", i); photo(c); attend(3.4f); sprintf(c, "71_visu%d", i); photo(c); attend(1); int n = couleurs(0, 100); CHECK(n >= (i == 6 ? 5 : 3), "visualiseur %d : %d couleurs", i, n); }
    cfg.night = 1; attend(1.5f); photo("72_barres_nuit"); cfg.scene = 6; attend(1); photo("72_plasma_nuit"); cfg.night = 0; cfg.scene = 5; appui(PSP_CTRL_START); attend(1.5f); photo("73_pause"); appui(PSP_CTRL_START); for (int i = 0; i < 3; i++) appui(PSP_CTRL_SELECT); CHECK(cfg.scene == 0, "retour au premier decor");
    // mix : un favori, un jamais ecoute, un oublie, puis le reste
    int l[60], auj = jr_now(), u = 0; for (int i = 0; i < ntracks; i++) { tracks[i].fav = i == 0; tracks[i].plays = i != 1; tracks[i].vu = i == 2 ? auj - 60 * 1440 : auj - 1440; }
    for (int k = 0; k < 20; k++) { int n = lib_mix_new(), v = 0; lib_mix(l); for (int i = 0; i < n; i++) v |= 1 << l[i]; u += n == ntracks && v == (1 << ntracks) - 1 && l[0] == 0 && l[1] == 1 && l[2] == 2; }
    CHECK(u == 20, "20 mix : dosage respecte et aucun doublon (%d)", u);
    cfg.repeat = 1; appui(R1); appui(DOWN); appui(DOWN); appui(DOWN); attend(.2f); photo("74_disques"); appui(X); attend(.3f); photo("75_mix"); appui(O); appui(SQ); attend(.8f); int q; au_qpos(&q); lib_mix(l); CHECK(cfg.queue[0] == 'M' && q == ntracks && au_index == l[0], "carre : nouveau mix en lecture (%d morceaux)", q); photo("76_mix_k7");
    tracks[3].plays = 7; lib_play(3); lib_save(); CHECK(tracks[3].vu == auj || tracks[3].vu == jr_now(), "date de la derniere ecoute notee"); attend(4);
    // diagnostic : pilote refuse, module absent, puis dehors sous les satellites
    for (int i = 0; i < 4; i++) appui(R1); int lig = 0; usb_err = 0x80243007; gfix = 0; gsat = 0; cfg.gps = 2; for (int i = 0; i < 3; i++) appui(TRI); for (int i = 0; i < 8; i++) appui(DOWN); for (int i = 0; i < 4 && !diag_on; i++) { lig++; appui(X); }
    CHECK(diag_on, "ecran de diagnostic ouvert"); attend(1.5f); photo("77_diag_echec"); CHECK(diag_phase() == DG_ERREUR && dans(rap, "ECHEC  80243007") && dans(rap, "PILOTE GPS") && dans(rap, "firmware 6.61"), "pilote refuse : code dans le rapport");
    usb_err = 0; usb_etat = 0; appui(X); attend(1.5f); photo("78_diag_absent"); CHECK(diag_phase() == DG_ABSENT && cfg.gps == 2, "module absent"); usb_etat = PSP_USBGPS_STATE_WORKING; attend(1.5f); CHECK(diag_phase() == DG_CIEL, "module branche pendant le test"); gsat = 6; attend(3); photo("79_diag_ciel"); CHECK(diag_phase() == DG_FAIBLE, "satellites sans position");
    gsat = 9; gfix = 1; attend(1.5f); photo("80_diag_ok"); CHECK(diag_phase() == DG_OK && dans(rap, "position trouvee") && !dans(rap, "51.5"), "position trouvee, mais pas ecrite"); usb_etat = 0; attend(1); CHECK(dans(rap, "PSP-290 perdu"), "debranchement note"); usb_etat = PSP_USBGPS_STATE_WORKING;
    appui(R1); attend(1); CHECK(!diag_on && cfg.gps == 2 && gps.state == GPS_FIX && gps.alt == 42, "en quittant, la demo reprend"); cfg.gps = 1; gps_stop(); gps_start(); attend(2);
    // gros affichage
    cfg.gros = 1; cfg.zoom = 1; cfg.mode7 = 1; glat = 51.5079; glon = -0.1281; gcap = 80; attend(1); photo("81_gros_arret"); gkmh = 48; attend(3); photo("82_gros_k7"); gkmh = 0; attend(3); photo("83_retour"); cfg.gros = 2; attend(.3f); gfix = 0; attend(1); photo("84_gros_heure"); gfix = 1;
    glat = 51.5079; glon = -0.1281; attend(2); Node *d = &map_nodes[map_nnodes / 5]; cfg.dest.x = d->x; cfg.dest.y = d->y; strcpy(cfg.dest.name, "Marylebone"); rt_go(d->x, d->y, "Marylebone"); attend(.1f); CHECK(jusqua(RT_OK, 15), "trajet pour le gros affichage"); suit = 1; gkmh = 50; attend(5); photo("85_gros_k7_guide");
    appui(R1); appui(R1); attend(.5f); photo("86_gros_carte"); appui(SQ); attend(.4f); photo("87_gros_carte2d"); appui(SQ); cfg.night = 1; attend(1.3f); photo("88_gros_carte_nuit"); cfg.night = 0; appui(R1); attend(1.3f); photo("89_gros_bord"); float dist = 0; for (int i = 0; i < 900 && rt_state == RT_OK && dist < 450; i++) { attend(.1f); rt_next(&dist); } photo("90_gros_bord2");
    appui(L1); attend(1); photo("91_gros_carte3"); rt_stop(); attend(.5f); photo("92_gros_sans_trajet"); gkmh = 0; suit = 0; cfg.gros = 0; attend(1); appui(L1); appui(L1);
    // mini-lecteur, vue du trajet, menu rapide, transition, lettres
    int r; for (int i = 0; i < 6 && ui_etat(0) != 2; i++) appui(R1); attend(.3f); CHECK(ui_etat(0) == 2, "ecran carte");
    au_paused = 0; d = &map_nodes[map_nnodes / 3]; rt_go(d->x, d->y, "Essai"); CHECK(jusqua(RT_OK, 15), "trajet pour la vue d'ensemble"); attend(1); photo("93_mini_lecteur");
    int z0 = cfg.zoom, a0 = au_index; appui(RIGHT); attend(.5f); CHECK(au_index != a0, "droite sur la carte : morceau suivant");
    appui(TRI); appui(UP); attend(.1f); photo("94_menu_vue"); appui(X); attend(.4f); photo("95_vue_trajet"); CHECK(cfg.zoom > z0, "vue du trajet : zoom %d -> %d", z0, cfg.zoom); appui(X); attend(.2f); CHECK(cfg.zoom == z0, "X : retour sur la voiture au zoom d'avant");
    btn = L1 | R1; attend(.07f); btn = 0; attend(.15f); CHECK(ui_etat(&r) == 2 && r >= 1000, "L et R ensemble : menu rapide, sans changer d'ecran"); photo("96_menu_rapide");
    int g0 = cfg.gros; appui(DOWN); appui(DOWN); appui(RIGHT); CHECK(cfg.gros == (g0 + 1) % 3, "menu rapide : gros affichage change"); appui(LEFT); appui(O); CHECK(ui_etat(&r) == 2 && r < 1000 && cfg.gros == g0, "menu rapide ferme");
    btn = R1; attend(.05f); btn = R1 | L1; attend(.07f); btn = 0; attend(.15f); CHECK(ui_etat(&r) == 2 && r >= 1000, "R puis L un peu apres : menu rapide quand meme, on reste sur la carte"); appui(O);
    btn = R1; attend(.07f); btn = 0; attend(2 / 60.f); photo("97_glisse"); attend(.3f); CHECK(ui_etat(0) == 3, "R : ecran suivant apres la transition");
    rt_stop(); for (int i = 0; i < 3; i++) appui(R1); attend(.3f); CHECK(ui_etat(0) == 1, "ecran disques"); appui(RIGHT); attend(.1f); photo("98_lettre"); appui(RIGHT); appui(LEFT); appui(LEFT); appui(LEFT);
    for (int i = 0; i < 2; i++) appui(L1); for (int t = 0; t < 4; t++) { appui(TRI); char c2[24]; sprintf(c2, "99_rubrique%d", t); attend(.1f); photo(c2); }
    // demo
    for (int i = 0; i < 5 && (ui_etat(&r), r / 10 % 100 != 4); i++) appui(TRI); CHECK(ui_etat(&r) == 4 && r / 10 % 100 == 4, "rubrique DEMO"); attend(.2f); photo("100_demo");
    int sc0 = cfg.scene; appui(X); attend(4.5f); photo("101_visite"); CHECK(ui_etat(&r) == 0 && r % 10 == 1 && cfg.scene == 1, "visite guidee : decor %d", cfg.scene); attend(24); photo("102_visite"); appui(O); attend(.4f); CHECK(ui_etat(&r) == 4 && r % 10 == 0 && cfg.scene == sc0, "touche : fin de la visite, reglages remis");
    for (int i = 0; i < 3; i++) appui(DOWN); appui(X); attend(4); photo("103_alertes"); attend(13); CHECK(ui_etat(&r) == 4 && r % 10 == 0 && !zone_ici, "alertes jouees puis fin");
    int s0 = sleeps; appui(DOWN); appui(X); attend(1); photo("104_contact"); attend(11); CHECK(sleeps == s0, "contact coupe pour du faux : pas de mise en veille");
    appui(DOWN); appui(DOWN); appui(X); attend(3); photo("105_intro"); attend(7); CHECK(ui_etat(&r) == 4 && r % 10 == 0, "lancement rejoue, retour aux reglages"); attend(.5f); photo("106_apres_intro");
    // message d'accueil : clavier, A puis B, puis la touche >
    for (int i = 0; i < 5 && (ui_etat(&r), r / 10 % 100 != 0); i++) appui(TRI); appui(UP); appui(UP); appui(X); appui(X); appui(RIGHT); appui(X); appui(UP); appui(LEFT); appui(LEFT); attend(.1f); photo("107_prenom"); appui(X); attend(.2f);
    CHECK(!strcmp(cfg.prenom, "AB"), "prenom enregistre : %s", cfg.prenom); photo("108_prenom_ok");
    // mode eco
    cfg.eco = 2; attend(1.5f); photo("109_eco"); CHECK(ui_eco(), "mode eco toujours"); cfg.eco = 1; attend(1.2f); CHECK(!ui_eco(), "mode eco auto : batterie a 80 %%, pas actif"); cfg.eco = 0;
    // notes et a suivre
    lib_note(a, 5); lib_note(0, 4); int l2[64], nb = lib_best(l2); CHECK(nb >= 2 && l2[0] == a, "mes meilleurs : %d titres, le 5 etoiles en tete", nb); lib_save(); CHECK(existe("/PSP/GAME/PROBE/notes.dat"), "notes enregistrees");
    int sv = (au_index + 2) % ntracks; au_suite_vide(); CHECK(au_suite(sv) == 1 && !au_suite(sv), "a suivre : ajoute une fois"); au_next(1); attend(.5f); CHECK(au_index == sv && !au_nsuite(0), "a suivre joue ensuite");
    for (int i = 0; i < 6 && ui_etat(0) != 1; i++) appui(R1); for (int i = 0; i < 12; i++) appui(LEFT); appui(X); attend(.2f); appui(SQ); attend(.1f); photo("110_options"); appui(DOWN); appui(DOWN); appui(RIGHT); appui(RIGHT); appui(UP); appui(X); attend(.2f); photo("111_a_suivre"); CHECK(au_nsuite(0) == 1, "carre, a suivre : dans la file");
    // lieux importes
    { FILE *f; sceIoMkdir("ms0:/PSP/GAME/PROBE/lieux", 0777); f = fopen(path("ms0:/PSP/GAME/PROBE/lieux/pc.gpx"), "wb"); fputs("<?xml version=\"1.0\"?><gpx>\n<wpt lat=\"51.5138\" lon=\"-0.0984\"><name>Saint Paul &amp; caf\xc3\xa9</name></wpt>\n<wpt lon=\"-0.1246\" lat=\"51.5007\">\n <name><![CDATA[Big Ben]]></name></wpt></gpx>", f); fclose(f); }
    for (int i = 0; i < 6 && ui_etat(0) != 2; i++) appui(R1); attend(.5f); appui(TRI); appui(UP); appui(UP); appui(X); attend(.2f); photo("112_lieux"); appui(X); attend(.3f); CHECK(!strcmp(cfg.dest.name, "Big Ben"), "lieu importe le plus proche : %s", cfg.dest.name); rt_stop(); cfg.going = 0;
}
// essai 8 : chaos, pour chasser les plantages (graine dans GRAINE, nombre d'actions dans ACTIONS)
static void essai8(void) {
    static const int t[] = {UP, DOWN, LEFT, RIGHT, X, O, SQ, TRI, R1, L1, PSP_CTRL_SELECT, PSP_CTRL_START};
    int graine = getenv("GRAINE") ? atoi(getenv("GRAINE")) : 8, n = getenv("ACTIONS") ? atoi(getenv("ACTIONS")) : 3000; attend(9); srand(graine);
    for (int i = 0; i < n; i++) {
        int a = rand() % 100;
        if (a < 55) { btn = t[rand() % 12]; attend(rand() % 4 ? .04f : .3f + rand() % 100 / 60.f); btn = 0; attend(.04f); }            // appui court ou long
        else if (a < 65) { btn = t[rand() % 12] | t[rand() % 12]; attend(.06f); btn = 0; attend(.04f); }                              // deux touches
        else if (a < 70) { btn = L1 | R1; attend(.05f + rand() % 10 / 100.f); btn = 0; attend(.05f); }                                 // menu rapide
        else if (a < 76) { stickx = rand() % 256; sticky = rand() % 256; attend(.1f + rand() % 60 / 60.f); stickx = sticky = 128; }
        else if (a < 79) { power ^= 1; attend(rand() % 3 ? .2f : 2); }
        else if (a < 83) { gfix = rand() % 4 != 0; gsat = rand() % 12; }
        else if (a < 87) { gkmh = rand() % 4 ? rand() % 130 : 0; gcap = rand() % 360; suit = rand() % 3 != 0; }
        else if (a < 89) { usb_etat = rand() % 5 ? PSP_USBGPS_STATE_WORKING : 0; }
        else if (a < 91 && map_ok && map_nnodes) { Node *d = &map_nodes[rand() % map_nnodes]; rt_go(d->x, d->y, "Hasard"); }
        else attend(rand() % 120 / 60.f);
        if (i % 500 == 499) { int r, e = ui_etat(&r); printf("  %d actions, ecran %d, morceau %d, trajet %d\n", i + 1, e, au_index, rt_state); fflush(stdout); }
    }
    usb_etat = PSP_USBGPS_STATE_WORKING; power = 1; gfix = 1; btn = 0; attend(2);
    int r, e = ui_etat(&r); CHECK(e >= 0 && e < 5 && au_index >= -1 && au_index < (ntracks > 0 ? ntracks : 1), "%d actions au hasard (graine %d) sans plantage", n, graine);
}
// ---------- essai 9 : copies de secours, rapport, ecran de depart, aide, voix, batterie, usine, attente du GPS, trajet simule, carte abimee ----------
static unsigned fnv(const unsigned char *p, int n) { unsigned h = 2166136261u; while (n-- > 0) h = (h ^ *p++) * 16777619u; return h; }
static void ecrit(const char *p, const void *b, int n) { FILE *f = fopen(path(p), "wb"); if (f) { fwrite(b, 1, n, f); fclose(f); } }
static char *lit(const char *p, int *n) { FILE *f = fopen(path(p), "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET); char *b = malloc(*n + 1); if (fread(b, 1, *n, f) != (size_t)*n) *n = 0; fclose(f); return b; }
static void ecrit_cfg(const char *p, const Config *c) { int n = sizeof *c; char *b = malloc(n + 12); unsigned s = fnv((const void *)c, n); memcpy(b, &(int){0x50524232}, 4); memcpy(b + 4, &n, 4); memcpy(b + 8, c, n); memcpy(b + 8 + n, &s, 4); ecrit(p, b, n + 12); free(b); }
static int disque(Config *c) {                                 // probe.cfg tel qu'il est sur la carte memoire, s'il est sain
    int n, ok; char *b = lit("/PSP/GAME/PROBE/probe.cfg", &n); if (!b) return 0; unsigned s;
    ok = n == (int)sizeof *c + 12 && *(int *)b == 0x50524232 && (memcpy(&s, b + 8 + sizeof *c, 4), s == fnv((unsigned char *)b + 8, sizeof *c)); if (ok) memcpy(c, b + 8, sizeof *c); free(b); return ok;
}
static int encre(int x0, int y0, int x1, int y1) { int f = frames, n = 0; while (frames == f) usleep(100); for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { const unsigned char *c = (void *)&clut[tex[y * 256 + x]]; n += c[0] + c[1] + c[2] > 480; } return n; }   // texte clair dans un rectangle
static int notes9;
static void prepare9(void) {
    const char *d = "/PSP/GAME/PROBE/"; char p[200]; int n;
    for (int i = 0; i < 4; i++) { snprintf(p, sizeof p, "%s%s", d, (const char *[]){"probe.cfg", "probe.tmp", "probe.bak", "rapport.txt"}[i]); unlink(path(p)); }
    cfg_load(); cfg.depart = 2; cfg.aide = 2; cfg.gps = 1; cfg.autooff = 0; cfg.ecran = 0; cfg.theme = 2; cfg.car = 3; cfg.voixvol = 4; cfg.eq = 5; cfg.odo = 1234; strcpy(cfg.map, "DEMO_LONDRES.pmp");
    cfg.nfav = 1; ll_to_world(51.5138, -0.0984, &cfg.fav[0].x, &cfg.fav[0].y); strcpy(cfg.fav[0].name, "Saint Paul");
    ecrit_cfg("/PSP/GAME/PROBE/probe.bak", &cfg); memset(&cfg, 0, sizeof cfg);
    char z[1500]; memset(z, 0x5a, sizeof z); ecrit("/PSP/GAME/PROBE/probe.cfg", z, sizeof z);                       // reglages abimes
    char *b = lit("/PSP/GAME/PROBE/notes.dat", &n); notes9 = 0;                                                        // notes : la copie de secours est saine, le fichier non
    if (b && n >= 4) { for (int i = 1; i + 2 <= n / 4; i += 2) notes9 += ((int *)b)[i + 1] > 0; ecrit("/PSP/GAME/PROBE/notes.dat.bak", b, n); } free(b); ecrit("/PSP/GAME/PROBE/notes.dat", z, 64);
    b = lit("/PSP/GAME/PROBE/maps/DEMO_LONDRES.pmp", &n);                                                              // carte : un morceau sur trois abime
    if (b && n > 100) { unsigned *h = (unsigned *)b, nt = h[2], oi = h[3]; for (unsigned i = 0; i < nt && oi + i * 12 + 12 <= (unsigned)n; i += 3) { unsigned *t = (unsigned *)(b + oi + i * 12), o = t[1], sz = t[2]; if (o + 72 <= (unsigned)n && sz >= 72) memset(b + o + 4, 0xee, 68); } ecrit("/PSP/GAME/PROBE/maps/TUILES.pmp", b, n); }
    free(b);
}
static void essai9(void) {
    static const char *rap = "/PSP/GAME/PROBE/rapport.txt"; Config c; int r; attend(9);
    // reglages et notes abimes : les copies de secours servent, le rapport le dit, et probe.cfg est refait tout de suite
    CHECK(cfg.depart == 2 && cfg.odo == 1234 && cfg.theme == 2 && ui_etat(0) == 3, "reglages abimes : copie de secours relue, on demarre sur le tableau de bord");
    CHECK(dans(rap, "Reglages abimes : repris de la copie de secours") && disque(&c) && c.odo == 1234, "probe.cfg refait, et note dans le rapport");
    int nn = 0; for (int i = 0; i < ntracks; i++) nn += tracks[i].note > 0; CHECK(nn == notes9 && dans(rap, "notes.dat abime : repris de la copie de secours") && !dans(rap, "notes.dat illisible"), "notes reprises de la copie de secours : %d", nn);
    // aide des touches : en arrivant sur un ecran, une touche la cache
    for (int k = 0; k < 5; k++) { appui(R1); attend(.6f); char n[32]; sprintf(n, "120_aide%d", ui_etat(0)); CHECK(ui_drapeaux() & 2, "aide des touches sur l'ecran %d", ui_etat(0)); photo(n); }
    appui(UP); CHECK(!(ui_drapeaux() & 2), "une touche cache l'aide"); cfg.aide = 0;
    // rapport : dans les reglages, rubrique PLUS
    for (int i = 0; i < 6 && ui_etat(0) != 4; i++) appui(R1); for (int i = 0; i < 5 && (ui_etat(&r), r / 10 % 100 != 3); i++) appui(TRI);
    appui(UP); appui(UP); appui(X); attend(.3f); photo("121_rapport"); attend(.3f); CHECK((ui_drapeaux() & 8) && encre(100, 32, 230, 38) > 40, "rapport de problemes ouvert, messages lisibles (%d)", encre(100, 32, 230, 38)); appui(SQ); attend(.3f); CHECK(!existe(rap), "carre : rapport efface"); photo("122_rapport_vide"); appui(O); attend(.2f); CHECK(!(ui_drapeaux() & 8), "O : retour aux reglages");
    // batterie de la PSP a 8 % sans chargeur : une alerte, et tout est ecrit
    cfg.conso = 123; pile = 8; power = 0; attend(2.5f); CHECK((ui_drapeaux() & 16) && disque(&c) && c.conso == 123, "batterie a 8 %% : alerte, reglages ecrits"); photo("123_batterie");
    power = 1; attend(2.5f); CHECK(!(ui_drapeaux() & 16), "chargeur branche : fin de l'alerte"); pile = 80;
    // reglages d'usine : il faut confirmer ; lieux et compteurs restent
    appui(DOWN); appui(X); attend(.1f); photo("124_usine"); CHECK(cfg.theme == 2, "usine : X une fois ne suffit pas"); appui(X); attend(.3f);
    CHECK(!cfg.theme && !cfg.car && cfg.eq == 0 && cfg.voixvol == 2 && !cfg.depart && cfg.nfav == 1 && cfg.odo >= 1234 && cfg.conso == 123, "reglages d'usine : lieux, compteur et consommation gardes");
    CHECK(disque(&c) && !c.theme && c.nfav == 1, "reglages d'usine enregistres"); cfg.autooff = 0; cfg.ecran = 0; cfg.aide = 0;
    // volume de la voix
    au_paused = 1; attend(.5f); double v[2]; for (int k = 0; k < 2; k++) { cfg.voixvol = k * 4; au_say(V_200, V_DROITE); attend(.4f); v[k] = niveau(1.2f); attend(3); }
    CHECK(v[0] > 50 && v[1] > v[0] * 3, "volume de la voix : tres bas %d, tres fort %d", (int)v[0], (int)v[1]); cfg.voixvol = 2; au_paused = 0;
    // destination choisie sans position : le calcul part avec le GPS, puis l'apercu
    for (int i = 0; i < 6 && ui_etat(0) != 2; i++) appui(R1); glat = 51.5079; glon = -0.1281; gfix = 0; gps_stop(); gps_start(); attend(1.5f);
    appui(TRI); appui(DOWN); appui(DOWN); appui(X); appui(X); attend(.3f); CHECK((ui_drapeaux() & 4) && cfg.going && rt_state == RT_NONE, "sans position : le calcul attend le GPS"); photo("125_attente_gps");
    appui(O); attend(.1f); appui(X); attend(.2f); CHECK(!cfg.going && !(ui_drapeaux() & 4), "O puis X : attente annulee");
    appui(TRI); appui(DOWN); appui(DOWN); appui(X); appui(X); attend(.3f); gfix = 1; for (int i = 0; i < 60 && rt_state != RT_OK; i++) attend(.1f); attend(.5f);
    CHECK(rt_state == RT_OK && (ui_drapeaux() & 1) && !(ui_drapeaux() & 4) && !cfg.going, "position trouvee : apercu du trajet"); photo("126_apercu_gps");
    appui(O); attend(.2f); CHECK(rt_state == RT_NONE && !cfg.going && !(ui_drapeaux() & 1), "O : trajet abandonne");
    // trajet simule depuis la DEMO : la source GPS revient, et elle n'est jamais enregistree
    for (int i = 0; i < 6 && ui_etat(0) != 4; i++) appui(R1); for (int i = 0; i < 5 && (ui_etat(&r), r / 10 % 100 != 4); i++) appui(TRI);
    appui(DOWN); appui(X); for (int i = 0; i < 80 && !(rt_state == RT_OK && ui_drapeaux() & 1); i++) attend(.1f); attend(.5f);
    CHECK(cfg.gps == 2 && ui_etat(0) == 2 && rt_state == RT_OK && (ui_drapeaux() & 1), "trajet simule : apercu"); photo("127_simule_apercu");
    appui(X); attend(4); CHECK(cfg.going && disque(&c) && c.gps == 1 && !c.going, "trajet simule en route : la carte memoire garde le vrai GPS"); photo("128_simule");
    appui(O); attend(.1f); appui(X); attend(1); CHECK(cfg.gps == 1 && !cfg.going && rt_state == RT_NONE, "fin du trajet simule : le GPS reprend sa source"); attend(1);
    // carte dont un morceau sur trois est abime : on la lit quand meme
    for (int i = 0; i < 6 && ui_etat(0) != 4; i++) appui(R1); for (int i = 0; i < 5 && (ui_etat(&r), r / 10 % 100 != 2); i++) appui(TRI); appui(DOWN);
    for (int i = 0; i < 3 && strcmp(cfg.map, "TUILES.pmp"); i++) { appui(RIGHT); attend(.5f); }
    CHECK(!strcmp(cfg.map, "TUILES.pmp") && map_ok, "carte abimee ouverte");
    for (int i = 0; i < 6 && ui_etat(0) != 2; i++) appui(R1); attend(2); stickx = 255; attend(1.5f); stickx = 128; sticky = 0; attend(1.5f); sticky = 128; attend(.5f); photo("129_carte_abimee");
    CHECK(dans(rap, "Carte TUILES.pmp abimee : un morceau est ignore"), "morceaux abimes ignores et notes");
    for (int i = 0; i < 6 && ui_etat(0) != 4; i++) appui(R1); for (int i = 0; i < 3 && strcmp(cfg.map, "DEMO_LONDRES.pmp"); i++) { appui(RIGHT); attend(.5f); }
    CHECK(!strcmp(cfg.map, "DEMO_LONDRES.pmp") && map_nnodes > 0, "retour a la bonne carte");
}
// ---------- essai 10 : carte inventee autour du Creusot (test/carte_essai.py) ----------
#define LAT0 46.80
#define LON0 4.43
static void ici(double x, double y) { glat = LAT0 + y / 111320; glon = LON0 + x / (111320 * cos(LAT0 / 57.29578)); }    // en metres : x vers l'est, y vers le nord
static double loc_x(void) { return (glon - LON0) * 111320 * cos(LAT0 / 57.29578); } static double loc_y(void) { return (glat - LAT0) * 111320; }
static void prepare10(void) {
    const char *d = "/PSP/GAME/PROBE/"; char p[200];
    for (int i = 0; i < 4; i++) { snprintf(p, sizeof p, "%s%s", d, (const char *[]){"probe.cfg", "probe.tmp", "probe.bak", "rapport.txt"}[i]); unlink(path(p)); }
    cfg_load(); cfg.gps = 1; cfg.autooff = 0; cfg.ecran = 0; cfg.aide = 0; cfg.gros = 0; cfg.pause = 1; cfg.route = 0; cfg.autoplay = 1; strcpy(cfg.map, "ESSAI.pmp");
    cfg.going = 1; ll_to_world(LAT0 - 850 / 111320.0, LON0 + 5450 / (111320 * cos(LAT0 / 57.29578)), &cfg.dest.x, &cfg.dest.y); strcpy(cfg.dest.name, "Trajet d'avant");
    strcpy(cfg.last, "ms0:/MUSIC/Essai MP3/01 fort.mp3"); cfg.lastpos = 5000;
    ecrit_cfg("/PSP/GAME/PROBE/probe.cfg", &cfg); memset(&cfg, 0, sizeof cfg);
    ecrit("/PSP/GAME/PROBE/probe.run", "1", 1);                 // le lancement d'avant s'est arrete juste apres son demarrage
    libre_test = 1000; gps_avance = 75 * 60; ici(0, -800); gcap = 0; gkmh = 0;   // carte memoire presque pleine ; horloge de la PSP en retard de 75 min
}
static int sortie27(void) { for (int i = 0; i < rt_nmv; i++) if (!strncmp(rt_mv[i].name, "Sortie 27", 9)) return i; return -1; }
static float metres(int peage) { float m = 0; for (int i = 1; i < rt_n; i++) if (peage ? rt_pts[i].peage : rt_pts[i].cls == 11) m += rt_pts[i].d - rt_pts[i - 1].d; return m; }
static int nationale(void) { for (int i = 1; i < rt_n; i++) if (rt_pts[i].cls == 10) return 1; return 0; }
static int teinte(int x0, int y0, int x1, int y1, int c) { int f = frames, n = 0; while (frames == f) usleep(100); for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) n += tex[y * 256 + x] == c; return n; }
static int photos(int x0, int y0, int x1, int y1) { int f = frames, n = 0; while (frames == f) usleep(100); for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { int c = tex[y * 256 + x]; n += (c >= 130 && c < 160) || c >= 224; } return n; }   // cases des photos
static void menu_gps(int n) { appui(TRI); for (int i = 0; i < n; i++) appui(DOWN); appui(X); attend(.2f); }
static void essai10(void) {
    static const char *rap = "/PSP/GAME/PROBE/rapport.txt"; Config c; int n, sur; char *b; attend(9);
    // lancement d'avant interrompu : ni musique ni trajet ; carte memoire presque pleine ; heure donnee par le GPS
    CHECK(au_index < 0 && !cfg.going && rt_state == RT_NONE, "demarrage de secours : ni musique ni trajet repris");
    CHECK(dans(rap, "Demarrage de secours") && dans(rap, "01 fort.mp3"), "demarrage de secours note dans le rapport, avec le morceau");
    CHECK(map_ok && (map_feat & 7) == 7 && !strcmp(cfg.map, "ESSAI.pmp"), "carte d'essai : peages, sorties et lieux connus (%d)", map_feat);
    ScePspDateTime t; heure(&t); int ecart = ((t.hour * 60 + t.minute) - (14 * 60 + (int)(us / 60000000)) + 1440) % 1440;
    CHECK(abs(cfg.hdelta - 4500) <= 2 && ecart >= 74 && ecart <= 76, "heure corrigee par le GPS : %+d s, %02d:%02d", cfg.hdelta, t.hour, t.minute);
    CHECK(disque(&c) && abs(c.hdelta - 4500) <= 2, "correction de l'heure enregistree"); photo("130_secours");
    // lieux utiles, sans trajet : les plus proches
    for (int i = 0; i < 6 && ui_etat(0) != 2; i++) appui(R1);
    menu_gps(3); CHECK((ui_drapeaux() >> 8) == 8, "menu GPS : lieux utiles"); photo("131_lieux_utiles");
    static const int attendu[7] = {1, 2, 0, 2, 1, 1, 1}; int ok = 1;
    for (int k = 0; k < 7; k++) { appui(X); attend(.2f); n = ui_liste(0); if (n != attendu[k]) { ok = 0; printf("       categorie %d : %d au lieu de %d\n", k, n, attendu[k]); } if (k == 4) photo("132_hopitaux"); appui(O); appui(DOWN); }
    CHECK(ok, "stations, parkings, garages, aires, hopitaux, pharmacies et toilettes de la carte");
    appui(O); appui(O); CHECK(!(ui_drapeaux() >> 8), "menus fermes");
    CHECK(dans(rap, "Carte memoire presque pleine"), "carte memoire presque pleine : alerte et rapport (%d Ko)", libre_ko());     // 4 s apres l'animation de depart
    // l'hopital : apercu du trajet rapide, par l'autoroute a peage et la sortie 27
    menu_gps(3); for (int i = 0; i < 4; i++) appui(DOWN); appui(X); attend(.2f); appui(X); jusqua(RT_OK, 15); attend(.5f);
    int ms = sortie27(); Maneuver *a = &rt_mv[rt_nmv - 1];
    CHECK(rt_state == RT_OK && (ui_drapeaux() & 1) && !cfg.route && strstr(cfg.dest.name, "HOTEL-DIEU"), "hopital choisi : apercu du trajet rapide");
    CHECK(metres(0) > 3000 && metres(1) > 3000, "trajet rapide : %.0f m d'autoroute, dont %.0f m a peage", metres(0), metres(1));
    CHECK(ms >= 0 && rt_mv[ms].type == MV_SLIGHT && !rt_mv[ms].left && rt_mv[ms].cls == 11 && strstr(rt_mv[ms].name, "Chalon"), "sortie 27 annoncee meme si la bretelle s'ecarte peu : %s", ms >= 0 ? rt_mv[ms].name : "aucune");
    CHECK(a->type == MV_ARRIVE && a->exit && !a->left, "arrivee a droite (on descend l'avenue)"); photo("133_apercu_rapide");
    appui(RIGHT); appui(RIGHT); appui(RIGHT); jusqua(RT_OK, 15); attend(.5f); a = &rt_mv[rt_nmv - 1];
    CHECK(cfg.route == 3 && rt_state == RT_OK && metres(1) == 0 && nationale(), "sans peage : par la nationale");
    CHECK(a->type == MV_ARRIVE && a->exit && a->left, "arrivee a gauche (on remonte l'avenue)"); photo("134_apercu_sans_peage");
    appui(RIGHT); jusqua(RT_OK, 15); attend(.3f); CHECK(!cfg.route && metres(1) > 3000, "retour au trajet rapide");
    appui(X); attend(.5f); CHECK(cfg.going && !(ui_drapeaux() & 1), "X : en route");
    // detour : on evite les 3 km devant, l'autoroute est laissee pour la nationale
    float avant = rt_secs; menu_gps(4); jusqua(RT_OK, 15); attend(1);
    CHECK(rt_nev > 0 && !rt_pris && metres(0) == 0 && nationale() && rt_secs > avant + 30, "detour : par la nationale, %d s de plus", (int)(rt_secs - avant)); photo("135_detour");
    { int m7 = cfg.mode7, z = cfg.zoom; cfg.mode7 = 0; cfg.zoom = 6; attend(.3f); photo("135b_detour_vu_de_haut"); cfg.mode7 = m7; cfg.zoom = z; attend(.2f); }   // les routes evitees, en tirets
    // on repart vers l'hopital : les routes evitees sont oubliees
    menu_gps(3); for (int i = 0; i < 4; i++) appui(DOWN); appui(X); attend(.2f); appui(X); attend(.2f); appui(DOWN); appui(X); jusqua(RT_OK, 15); attend(.5f);
    CHECK(!rt_nev && metres(1) > 3000 && (ui_drapeaux() & 1), "nouveau trajet : les routes evitees sont oubliees"); appui(X); attend(.3f);
    // deux heures de route : l'aire suivante est proposee, X en fait une etape
    suit = 1; gkmh = 110; for (int i = 0; i < 900 && !(loc_y() > 200 && loc_x() > 1100); i++) attend(.1f);
    CHECK(loc_y() > 200 && loc_x() > 1100 && rt_state == RT_OK, "sur l'autoroute");
    route_s = 7199.5f; for (int i = 0; i < 40 && !(ui_drapeaux() & 32); i++) attend(.1f);
    CHECK((ui_drapeaux() & 32) && (ui_drapeaux() >> 6 & 3) == 2, "deux heures de route : aire proposee"); photo("136_pause");
    appui(X); attend(.3f); CHECK(cfg.nstep == 1 && strstr(cfg.step[0].name, "AIRE DU CREUSOT"), "X : l'aire devient la premiere etape (%s)", cfg.step[0].name);
    for (int i = 0; i < 600 && cfg.nstep; i++) attend(.1f); jusqua(RT_OK, 15); attend(.3f);
    CHECK(!cfg.nstep && cfg.going && rt_state == RT_OK, "aire atteinte : on repart vers l'hopital");
    menu_gps(3); for (int i = 0; i < 3; i++) appui(DOWN); appui(X); attend(.3f); n = ui_liste(&sur);
    CHECK(n == 2 && sur, "en route : l'aire de devant d'abord, a sa distance par la route"); photo("137_aires_en_route"); appui(O); appui(O); appui(O);
    // panneau de la sortie 27 : bleu, avec le numero
    float dist; ms = sortie27(); n = rt_next(&dist); attend(.2f);
    int bleu = teinte(38, 28, 184, 38, 97), blanc = teinte(39, 29, 60, 37, 9);          // M_WATER : le bleu des panneaux d'autoroute
    CHECK(ms >= 0 && n == ms && bleu > 300 && blanc > 20, "panneau de sortie : bleu %d, numero %d, a %.0f m", bleu, blanc, dist); photo("138_panneau_sortie");
    // detour sur l'autoroute : pas d'autre chemin
    menu_gps(4); jusqua(RT_OK, 15); attend(.5f);
    CHECK(rt_nev > 0 && rt_pris > 0 && sortie27() >= 0, "detour sur l'autoroute : pas d'autre chemin, on garde la sortie 27");
    // pres de l'arrivee : un parking est propose
    for (int i = 0; i < 1200 && !(ui_drapeaux() & 32); i++) attend(.1f);
    CHECK((ui_drapeaux() & 32) && (ui_drapeaux() >> 6 & 3) == 1 && rt_total - rt_done < 1000, "pres de l'arrivee : parking propose"); photo("139_parking");
    appui(X); attend(.3f); jusqua(RT_OK, 15);
    CHECK(strstr(cfg.dest.name, "PARKING DE LA MAIRIE") && !rt_nev && cfg.going, "X : direction %s", cfg.dest.name);
    for (int i = 0; i < 900 && rt_state != RT_ARRIVED && cfg.going; i++) attend(.1f);
    CHECK(rt_state == RT_ARRIVED || !cfg.going, "arrive au parking"); suit = 0; gkmh = 0;
    b = lit("/PSP/GAME/PROBE/probe.run", &n); CHECK(b && n >= 1 && b[0] == '0', "30 s sans souci : le prochain lancement sera normal"); free(b);
}
// ---------- essai 11 : batiments au sol, sur la carte d'essai ----------
static void prepare11(void) {
    const char *d = "/PSP/GAME/PROBE/"; char p[200];
    for (int i = 0; i < 5; i++) { snprintf(p, sizeof p, "%s%s", d, (const char *[]){"probe.cfg", "probe.tmp", "probe.bak", "rapport.txt", "probe.run"}[i]); unlink(path(p)); }
    cfg_load(); cfg.gps = 1; cfg.autooff = 0; cfg.ecran = 0; cfg.aide = 0; cfg.gros = 0; cfg.depart = 1; cfg.night = 0; cfg.mode7 = 0; cfg.zoom = 0; cfg.autoplay = 0; strcpy(cfg.map, "ESSAI.pmp");
    ecrit_cfg("/PSP/GAME/PROBE/probe.cfg", &cfg); memset(&cfg, 0, sizeof cfg); ici(0, -800); gcap = 0; gkmh = 0;
}
static void essai11(void) {
    int b, o; attend(9);
    CHECK(ui_etat(0) == 2 && map_ok && (map_feat & MF_BATI), "carte d'essai avec ses batiments (%d)", map_feat);
    b = teinte(0, 12, 240, 110, 128); o = teinte(0, 12, 240, 110, 129); photo("140_batiments");
    CHECK(b > 400 && o > 60, "rue de la Gare, de pres : maisons %d pixels, ombre %d", b, o);
    cfg.zoom = 2; attend(.6f); b = teinte(0, 12, 240, 110, 128); photo("141_batiments_zoom");
    CHECK(b > 150, "un peu plus haut : les maisons restent (%d pixels)", b);
    cfg.zoom = 3; attend(.6f); b = teinte(0, 12, 240, 110, 128);
    CHECK(b == 0, "de loin, plus de batiments : la carte reste lisible (%d)", b);
    cfg.mode7 = 1; cfg.zoom = 1; attend(.6f); b = teinte(0, 12, 240, 110, 128); photo("142_batiments_mode7");
    CHECK(b > 150, "Mode 7 : les maisons au sol (%d pixels)", b);
    cfg.mode7 = 0; cfg.zoom = 1; ici(5640, -650); attend(1.5f); b = teinte(0, 12, 240, 110, 128); photo("143_batiments_mairie");
    CHECK(b > 300, "pres de la mairie : maisons, mairie et hopital (%d pixels)", b);
    // vue satellite : photos inventees (photos_essai.py), une couleur par niveau : 16 vert, 15 brun, 14 bleu, au-dessus gris
    int vert = sat_teinte(64, 136, 60), brun = sat_teinte(156, 112, 64), bleu = sat_teinte(72, 96, 160), gris = sat_teinte(128, 128, 128), ph, r;
    CHECK(sat_ok && sat_zmin == 9 && sat_zmax == 16 && vert != brun && brun != bleu && bleu != gris, "photos de la carte d'essai : niveaux %d a %d", sat_zmin, sat_zmax);
    ici(0, -800); attend(1); menu_gps(10); attend(1.5f); ph = photos(0, 40, 240, 110); b = teinte(0, 40, 240, 110, vert); photo("144_satellite");
    CHECK(cfg.sat && ph > 15000, "menu GPS, vue satellite : les photos couvrent la carte (%d pixels)", ph);
    CHECK(b > ph * 3 / 4, "de pres, les photos les plus fines : niveau 16 (%d)", b);
    CHECK(teinte(0, 12, 240, 110, 128) == 0 && teinte(0, 12, 240, 110, 101) > 40, "routes en traits fins, sans batiments (%d)", teinte(0, 12, 240, 110, 101));   // M_BATI, M_MINOR
    cfg.zoom = 2; attend(1); CHECK(teinte(0, 40, 240, 110, brun) > photos(0, 40, 240, 110) * 3 / 4, "un peu plus haut : niveau 15");
    cfg.zoom = 4; attend(1); CHECK(teinte(0, 40, 240, 110, bleu) > photos(0, 40, 240, 110) * 3 / 4, "plus haut : niveau 14"); photo("145_satellite_haut");
    cfg.zoom = 6; attend(1); CHECK(teinte(0, 40, 240, 110, gris) > photos(0, 40, 240, 110) * 3 / 4, "de loin : les photos larges");
    cfg.mode7 = 1; cfg.zoom = 1; attend(1.5f); photo("146_satellite_mode7"); b = teinte(0, 88, 240, 108, vert); ph = photos(0, 34, 240, 50);
    CHECK(b > 2000 && ph > 1500 && teinte(0, 34, 240, 50, vert) < ph / 2, "Mode 7 : photos fines devant la voiture (%d), plus larges au loin (%d)", b, ph);
    menu_gps(10); attend(.5f); CHECK(!cfg.sat && photos(0, 12, 240, 124) == 0, "vue satellite coupee : la carte habituelle revient");
    // photos abimees : la carte reste, sans photos, et le rapport le dit
    ecrit("/PSP/GAME/PROBE/maps/ESSAI.sat", "PSAT\1\0\0\0abime", 13);
    for (int i = 0; i < 6 && ui_etat(0) != 4; i++) appui(R1); for (int i = 0; i < 5 && (ui_etat(&r), r / 10 % 100 != 2); i++) appui(TRI); appui(DOWN);
    for (int i = 0; i < 4 && strcmp(cfg.map, "DEMO_LONDRES.pmp"); i++) { appui(RIGHT); attend(.5f); }
    for (int i = 0; i < 4 && strcmp(cfg.map, "ESSAI.pmp"); i++) { appui(RIGHT); attend(.5f); }
    CHECK(!strcmp(cfg.map, "ESSAI.pmp") && map_ok && !sat_ok && dans("/PSP/GAME/PROBE/rapport.txt", "Photos ESSAI.sat abimees"), "photos abimees : la carte reste, sans photos, et c'est note");
    appui(DOWN); appui(DOWN); appui(X); attend(.2f); photo("147_sans_photos"); CHECK(!cfg.sat, "sans photos, la vue satellite reste coupee");
}
#include "film.h"
static void *scenario(void *a) { (depart == 11 ? essai11 : depart == 10 ? essai10 : depart == 9 ? essai9 : depart == 8 ? essai8 : depart == 7 ? essai7 : depart == 6 ? essai6 : depart == 5 ? essai5 : depart == 1 ? essai1 : depart == 2 ? essai2 : depart == 4 ? essai4 : essai3)(); cbs[0](0, 0, 0); return 0; }

static void ancien(void) {                                     // fichier ecrit par la version precedente (936 octets, sans les ajouts)
    Config c; memset(&c, 0, sizeof c); c.theme = 1; c.repeat = 1; c.autoplay = 1; c.gps = 1; c.mode7 = 1; c.alert = 1; c.beep = 1; c.zoom = 2; c.odo = 60000; c.nfav = 1;
    ll_to_world(51.5138, -0.0984, &c.fav[0].x, &c.fav[0].y); strcpy(c.fav[0].name, "Saint Paul"); int m = 0x50524231, sz = offsetof(Config, odom); FILE *f = fopen(path("/PSP/GAME/PROBE/probe.cfg"), "wb"); fwrite(&m, 4, 1, f); fwrite(&sz, 4, 1, f); fwrite(&c, sz, 1, f); fclose(f);
}
int main(int argc, char **argv) {
    char *av[2] = {"ms0:/PSP/GAME/PROBE/EBOOT.PBP", 0}; pthread_t t; depart = atoi(argv[1]); snprintf(root, sizeof root, "%s", argv[2]); if (depart == 1) ancien(); if (depart == 9) prepare9(); if (depart == 10) prepare10(); if (depart == 11) prepare11();
    if (depart == 3) gfix = 0;
    if (depart == 6) { film = popen(getenv("FILM"), "w"); pcm = open("film.pcm", O_RDWR | O_CREAT | O_TRUNC, 0666); }
    pthread_create(&t, 0, scenario, 0); psp_main(1, av); pthread_join(t, 0); printf("essai %d : %d / %d\n", depart, total - bad, total); fflush(stdout); if (film) pclose(film); _exit(bad != 0);
}
