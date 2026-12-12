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
#define VITE 8
int psp_main(int argc, char **argv);

// ---------- PSP simulee ----------
static volatile unsigned long long us; static volatile int frames, btn, power = 1, sleeps, stickx = 128, sticky = 128;
static char root[200] = "racine";
static const char *path(const char *p) { static __thread char b[4][900]; static __thread int k; k = (k + 1) & 3; snprintf(b[k], 900, "%s%s", root, strncmp(p, "ms0:", 4) ? p : p + 4); return b[k]; }
static Cb cbs[8]; static int ncb;
int sceKernelCreateCallback(const char *n, Cb f, void *a) { int k = !strcmp(n, "exit") ? 0 : 1; cbs[k] = f; ncb++; return k; }
int sceKernelRegisterExitCallback(int c) { return 0; } int scePowerRegisterCallback(int s, int c) { return 0; } int sceKernelSleepThreadCB(void) { for (;;) pause(); }
static struct { int (*f)(SceSize, void *); pthread_t t; } th[32]; static int nth;
static void *tramp(void *a) { th[(intptr_t)a].f(0, 0); return 0; }
int sceKernelCreateThread(const char *n, int (*f)(SceSize, void *), int p, int st, int at, void *o) { th[nth].f = f; return nth++; }
int sceKernelStartThread(int t, int n, void *a) { return pthread_create(&th[t].t, 0, tramp, (void *)(intptr_t)t); }
int sceKernelWaitThreadEnd(int t, SceUInt *to) { struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_sec += 3; return pthread_timedjoin_np(th[t].t, 0, &ts); }
int sceKernelTerminateDeleteThread(int t) { return 0; } int sceKernelDelayThread(int u) { usleep(u / VITE + 1); return 0; } void sceKernelExitGame(void) {}
static sem_t sems[16]; static int nsem;
int sceKernelCreateSema(const char *n, int a, int i, int m, void *o) { sem_init(&sems[nsem], 0, i); return nsem++; }
int sceKernelWaitSema(int s, int n, SceUInt *to) { while (sem_wait(&sems[s]) < 0) {} return 0; } int sceKernelSignalSema(int s, int n) { return sem_post(&sems[s]); }
unsigned int sceKernelGetSystemTimeLow(void) { return us; }
int sceCtrlPeekBufferPositive(SceCtrlData *p, int n) { p->Buttons = btn; p->Lx = stickx; p->Ly = sticky; return 1; }
int scePowerIsPowerOnline(void) { return power; } int scePowerRequestSuspend(void) { sleeps++; if (cbs[1]) cbs[1](0, PSP_POWER_CB_RESUME_COMPLETE, 0); return 0; }
static int heure = 14; int sceRtcGetCurrentClockLocalTime(ScePspDateTime *d) { int s = us / 1000000; d->year = 2026; d->month = 6; d->day = 15; d->hour = (heure + s / 3600) % 24; d->minute = s / 60 % 60; d->second = s % 60; d->microsecond = 0; return 0; }
static unsigned long long played; static double pow_sum; static long pow_n; static volatile int peak_out;
int sceAudioOutputPannedBlocking(int c, int l, int r, void *b) {
    short *s = b; for (int i = 0; i < 2048; i++) { pow_sum += (double)s[i] * s[i]; if (abs(s[i]) > peak_out) peak_out = abs(s[i]); } pow_n += 2048;
    played += 1024; while (played * 1000000 / 44100 > us) usleep(300); if (played * 1000000 / 44100 + 200000 < us) played = us * 44100 / 1000000; return 0;
}
int sceIoOpen(const char *p, int f, int m) { return open(path(p), (f & 2 ? O_WRONLY : O_RDONLY) | (f & 0x200 ? O_CREAT : 0) | (f & 0x400 ? O_TRUNC : 0), 0666); }
int sceIoRead(int f, void *b, int n) { return read(f, b, n); } int sceIoWrite(int f, const void *b, int n) { return write(f, b, n); } int sceIoLseek32(int f, int o, int w) { return lseek(f, o, w); } int sceIoClose(int f) { return close(f); }
int sceIoRemove(const char *p) { return unlink(path(p)); } int sceIoRename(const char *a, const char *b) { return rename(path(a), path(b)); }
static DIR *dirp[16]; static char dpath[16][900];
int sceIoDopen(const char *p) { for (int i = 0; i < 16; i++) if (!dirp[i]) { if (!(dirp[i] = opendir(path(p)))) return -1; snprintf(dpath[i], 900, "%s", path(p)); return i; } return -1; }
int sceIoDread(int d, SceIoDirent *e) { struct dirent *q = readdir(dirp[d]); if (!q) return 0; char b[1200]; struct stat st; snprintf(b, sizeof b, "%s/%s", dpath[d], q->d_name); stat(b, &st); e->d_stat.st_mode = S_ISDIR(st.st_mode); snprintf(e->d_name, 256, "%s", q->d_name); return 1; }
int sceIoDclose(int d) { closedir(dirp[d]); dirp[d] = 0; return 0; }
// GPS : roule tout droit, ou suit l'itineraire quand `suit` vaut 1
static volatile double glat = 51.5079, glon = -0.1281; static volatile float gkmh, gcap; static volatile int gfix = 1, suit;
int sceUsbGpsGetData(SceUsbGpsPositionData *p, SceUsbGpsSatelliteData *s) {
    static unsigned long long l; static float done; static int was; float dt = l ? (us - l) / 1e6f : 0; l = us; float m = gkmh / 3.6f * dt;
    if (suit && rt_state == RT_OK && rt_n > 1) {
        if (!was) done = 0; done += m; int i = 0; while (i < rt_n - 2 && rt_pts[i + 1].d < done) i++;
        float len = rt_pts[i + 1].d - rt_pts[i].d, f = len > 0 ? (done - rt_pts[i].d) / len : 1; if (f > 1) f = 1; if (f < 0) f = 0; double a, b;
        int dx = rt_pts[i + 1].x - rt_pts[i].x, dy = rt_pts[i + 1].y - rt_pts[i].y; world_to_ll(rt_pts[i].x + dx * f, rt_pts[i].y + dy * f, &a, &b); glat = a; glon = b;
        if (dx || dy) gcap = fmodf(atan2f(dx, -dy) * 57.29578f + 360, 360); was = 1;
    } else { was = 0; glat += m * cos(gcap / 57.29578) / 111320; glon += m * sin(gcap / 57.29578) / 111320 / cos(glat / 57.29578); }
    sceRtcGetCurrentClockLocalTime(&p->datetime); p->quality = p->mode = gfix; p->latitude = glat; p->longitude = glon; p->speed = gkmh; p->course = gcap; p->altitude = 35; p->hdop = 1;
    s->num_sv_view = 9; for (int i = 0; i < 9; i++) { s->sv_view[i].id = i * 3 + 1; s->sv_view[i].snr = 25 + i * 2; s->sv_view[i].used = gfix && i < 7; } return 0;
}
static const unsigned int *clut; static const unsigned char *tex; static char want[64]; static volatile int saved;
void sceGuClutLoad(int n, const void *p) { clut = p; } void sceGuTexImage(int l, int w, int h, int s, const void *p) { tex = p; } void *sceGuGetMemory(int n) { static double m[2048]; return m; }
void sceGuSwapBuffers(void) {
    if (want[0] && !saved) { char b[120]; snprintf(b, sizeof b, "images/%s.ppm", want); FILE *f = fopen(b, "wb"); fprintf(f, "P6 240 136 255\n"); for (int y = 0; y < 136; y++) for (int x = 0; x < 240; x++) fwrite(&clut[tex[y * 256 + x]], 1, 3, f); fclose(f); saved = 1; }
    us += 16667; frames++; usleep(16667 / VITE - 400);
}

// ---------- scenarios ----------
static int bad, total;
#define CHECK(c, ...) do { total++; int ok_ = (c); if (!ok_) bad++; printf("%s  ", ok_ ? "ok   " : "ECHEC"); printf(__VA_ARGS__); printf("\n"); fflush(stdout); } while (0)
static void attend(float s) { int f = frames + s * 60; while (frames < f) usleep(200); }
static void appui(int b) { btn = b; attend(.07f); btn = 0; attend(.12f); }
static void photo(const char *n) { snprintf(want, sizeof want, "%s", n); saved = 0; while (!saved) usleep(200); want[0] = 0; }
static int jusqua(int state, float s) { for (; s > 0 && rt_state != state; s -= .1f) attend(.1f); return rt_state == state; }
static double niveau(float s) { pow_sum = 0; pow_n = 0; peak_out = 0; attend(s); return sqrt(pow_sum / (pow_n + 1)); }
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

static void essai1(void) {                                     // ancien fichier de reglages, musique, guidage, coupure de contact
    attend(6.9f); photo("01_logo"); attend(1.6f); photo("02_k7");
    CHECK(ntracks == 4, "4 morceaux trouves (%d)", ntracks);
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
    cfg.loud = 0; attend(2); double a = niveau(2); cfg.loud = 1; attend(3); double b = niveau(2);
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
    CHECK(cfg.going && cfg.nrec == 1, "destination memorisee : %s", cfg.rec[0].name);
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
    for (int i = 0; i < 2; i++) { appui(DOWN); appui(DOWN); appui(DOWN); appui(DOWN); appui(DOWN); appui(DOWN); appui(DOWN); photo(i ? "15_reglages" : "14_reglages"); }
    // trajet a reprendre au prochain demarrage
    for (int i = 0; i < 3; i++) appui(R1); attend(.3f); glat = 51.5079; glon = -0.1281; attend(3); appui(TRI); appui(DOWN); appui(X); photo("16_trajets"); appui(X); CHECK(jusqua(RT_OK, 20) && cfg.going, "derniers trajets : nouveau depart"); attend(1);
}
static void essai2(void) {                                     // on remet le contact : tout doit revenir
    attend(9); CHECK(cfg.odo >= 60000 && cfg.nfav == 1 && cfg.nrec == 1, "reglages relus"); CHECK(jusqua(RT_OK, 20), "trajet repris tout seul vers %s", rt_dest); attend(.3f); photo("17_repris"); CHECK(au_pos() > 0 && !au_paused, "musique reprise");
}
static void essai3(void) {                                     // ni musique, ni carte, ni satellites, fichier abime : on essaie toutes les touches
    static const int t[] = {UP, DOWN, LEFT, RIGHT, X, O, SQ, TRI, R1, L1, PSP_CTRL_SELECT, PSP_CTRL_START}; attend(9); srand(7);
    for (int i = 0; i < 1500; i++) { btn = t[rand() % 12]; stickx = rand() % 20 ? 128 : rand() % 256; attend(.034f); btn = 0; attend(.034f); if (i % 300 == 299) power ^= 1; if (cfg.gps != 1 && rand() % 9 == 0) gfix ^= 1; }
    CHECK(1, "1500 touches au hasard sans plantage");
}
static void *scenario(void *a) { (depart == 1 ? essai1 : depart == 2 ? essai2 : essai3)(); cbs[0](0, 0, 0); return 0; }

static void ancien(void) {                                     // fichier ecrit par la version precedente (936 octets, sans les ajouts)
    Config c; memset(&c, 0, sizeof c); c.theme = 1; c.repeat = 1; c.autoplay = 1; c.gps = 1; c.mode7 = 1; c.alert = 1; c.beep = 1; c.zoom = 2; c.odo = 60000; c.nfav = 1;
    ll_to_world(51.5138, -0.0984, &c.fav[0].x, &c.fav[0].y); strcpy(c.fav[0].name, "Saint Paul"); int m = 0x50524231, sz = offsetof(Config, odom); FILE *f = fopen(path("/PSP/GAME/PROBE/probe.cfg"), "wb"); fwrite(&m, 4, 1, f); fwrite(&sz, 4, 1, f); fwrite(&c, sz, 1, f); fclose(f);
}
int main(int argc, char **argv) {
    char *av[2] = {"ms0:/PSP/GAME/PROBE/EBOOT.PBP", 0}; pthread_t t; depart = atoi(argv[1]); snprintf(root, sizeof root, "%s", argv[2]); if (depart == 1) ancien();
    if (depart == 3) gfix = 0;
    pthread_create(&t, 0, scenario, 0); psp_main(1, av); pthread_join(t, 0); printf("essai %d : %d / %d\n", depart, total - bad, total); fflush(stdout); _exit(bad != 0);
}
