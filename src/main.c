// PROBE - autoradio et GPS pour PSP. Voir README.md
#include <pspkernel.h>
#include <pspctrl.h>
#include <psppower.h>
#include <pspdisplay.h>
#include <stdio.h>
#include <stdlib.h>
#include "gfx.h"
#include "app.h"
#include "ui.h"

PSP_MODULE_INFO("PROBE", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER);
PSP_MAIN_THREAD_STACK_SIZE_KB(256);
PSP_HEAP_SIZE_KB(-2048);

static volatile int quit, resumed;
static int cb_exit(int a, int b, void *c) { quit = 1; return 0; }
static int cb_power(int a, int info, void *c) { if (info & PSP_POWER_CB_RESUME_COMPLETE) resumed = 1; return 0; }
static int cb_thread(SceSize a, void *p) {
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", cb_exit, 0));
    scePowerRegisterCallback(0, sceKernelCreateCallback("power", cb_power, 0));
    sceKernelSleepThreadCB();
    return 0;
}

static int buttons(unsigned int b) {
    static const unsigned int m[12] = {PSP_CTRL_UP, PSP_CTRL_DOWN, PSP_CTRL_LEFT, PSP_CTRL_RIGHT, PSP_CTRL_CROSS, PSP_CTRL_CIRCLE,
        PSP_CTRL_SQUARE, PSP_CTRL_TRIANGLE, PSP_CTRL_LTRIGGER, PSP_CTRL_RTRIGGER, PSP_CTRL_START, PSP_CTRL_SELECT};
    int r = 0;
    for (int i = 0; i < 12; i++) if (b & m[i]) r |= 1 << i;
    return r;
}
static void remember(void) {
    if (au_index < 0) return;
    snprintf(cfg.last, sizeof cfg.last, "%s", tracks[au_index].path); cfg.lastpos = au_pos(); rep_note();
}

int main(int argc, char **argv) {
    if (argc > 0 && argv[0] && strchr(argv[0], '/')) { snprintf(app_dir, sizeof app_dir, "%s", argv[0]); *strrchr(app_dir, '/') = 0; }
    int th = sceKernelCreateThread("callbacks", cb_thread, 0x11, 0xFA0, PSP_THREAD_ATTR_USER, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);
    scePowerSetClockFrequency(333, 333, 166);
    sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    cfg_load(); int secours = demarrage() > 0;                    // le lancement d'avant s'est arrete juste apres son demarrage
    if (secours) { cfg.going = 0; cfg.nstep = 0; }              // ni trajet repris...
    jr_load(); gfx_init(); gfx_set_look(cfg.theme, cfg.car, ui_is_night());
    ui_loading("LECTURE DES DISQUES"); lib_scan();
    ui_loading("LECTURE DE LA CARTE"); map_list_next(0);
    rt_init(); cover_init(); au_init(); gps_start();

    SceCtrlData pad; int prev = ~0;
    for (int t = 0; t < ui_boot_len() && !quit; t++) {
        sceCtrlPeekBufferPositive(&pad, 1); int b = buttons(pad.Buttons);
        if (t > 20 && b & ~prev) { prev = b; break; }
        prev = b; ui_boot(t); gfx_present(cfg.scan);
    }
    gfx_fade(1); if (prev) au_sfx(0);
    if (secours) ui_secours(cfg.last);                          // ... ni musique : on le dit, et on le note dans le rapport
    else if (ntracks) {                                        // reprend la ou on a coupe le contact
        int k = -1;
        for (int i = 0; i < ntracks; i++) if (!strcmp(tracks[i].path, cfg.last)) { k = i; break; }
        if (k >= 0) lib_queue(cfg.queue, k);
        au_play(k < 0 ? 0 : k, k < 0 ? 0 : cfg.lastpos); au_paused = !cfg.autoplay;
    }

    unsigned int last = sceKernelGetSystemTimeLow(); int hold = 0, frame = 0, seen = -1; float tsave = 0, tlook = 0, tvie = 0;
    while (!quit) {
        unsigned int n = sceKernelGetSystemTimeLow(); float dt = (n - last) / 1e6f; last = n; if (dt > .25f) dt = .25f;
        sceCtrlPeekBufferPositive(&pad, 1);
        int b = buttons(pad.Buttons), hit = b & ~prev, rep = hit, lx = pad.Lx - 128, ly = pad.Ly - 128;
        if (b && b == prev) { if (++hold > 22 && hold % 5 == 0) rep |= b & (B_UP | B_DOWN | B_LEFT | B_RIGHT | B_SQ); } else hold = 0;
        prev = b; if (lx * lx + ly * ly < 45 * 45) lx = ly = 0;
        if (resumed) { resumed = 0; ui_resumed(); if (ui_eco()) scePowerSetClockFrequency(222, 222, 111); else scePowerSetClockFrequency(333, 333, 166); if (gps_mode() == 1) gps_start(); }
        if (ui_power(hit, dt)) { remember(); cfg_save(); jr_save(1); tr_flush(); lib_save(); demarrage_ok(); scePowerRequestSuspend(); }     // contact coupe depuis 30 s
        gps_tick(dt); if (frame++ % 6 == 0) rt_update();
        static int eco = 0; if (frame % 60 == 1 && ui_eco() != eco) { eco = !eco; if (eco) scePowerSetClockFrequency(222, 222, 111); else scePowerSetClockFrequency(333, 333, 166); }   // mode eco : moins vite, 30 images/s
        ui_frame(hit, rep, b, lx, ly, dt); gfx_present(cfg.scan && !eco); if (eco) sceDisplayWaitVblankStart();
        if (!au_paused || gps.state == GPS_FIX || gps.state == GPS_SEARCH) scePowerTick(0);    // pas de veille en roulant
        tsave += dt; tlook += dt; if (tvie < 30 && (tvie += dt) >= 30) demarrage_ok();     // 30 s sans souci : le prochain lancement sera normal
        if (tlook > 20) { tlook = 0; gfx_set_look(cfg.theme, cfg.car, ui_is_night()); }
        if ((au_index != seen && tsave > 4) || tsave > 45) { seen = au_index; tsave = 0; remember(); cfg_save(); jr_save(0); lib_save(); }
        if (ui_sauver()) { remember(); cfg_save(); jr_save(1); tr_flush(); lib_save(); }          // batterie presque vide
        rapport_ecris();
    }
    diag_close(); remember(); cfg_save(); jr_save(1); tr_flush(); lib_save(); au_shutdown(); gps_stop(); rapport_ecris(); demarrage_ok();
    sceKernelExitGame();
    return 0;
}
