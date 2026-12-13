// Diagnostic du PSP-290 : relance le module, note ce que repond la PSP a chaque etape, puis ecrit diagnostic.txt. La position n'y figure jamais.
#include <pspkernel.h>
#include <psprtc.h>
#include <stdio.h>
#include <stdlib.h>
#include "app.h"
int diag_on; char diag_err[60];
static char jl[40][60]; static int njl, vu, err, lect, loin; static const char *ou; static unsigned int t0;   // vu : 1 pilotes, 2 module, 4 satellites, 8 position

int diag_s(void) { return (sceKernelGetSystemTimeLow() - t0) / 1000000; }
static void note(const char *s) { if (njl < 40) snprintf(jl[njl++], sizeof *jl, "%4d s  %s", diag_s(), s); }
int diag_phase(void) {
    if (gps.state == GPS_ERROR) return DG_ERREUR;
    if (gps.state == GPS_NODEV) return DG_ABSENT;
    return vu & 8 ? DG_OK : vu & 4 ? DG_FAIBLE : vu & 2 ? DG_CIEL : DG_CHARGE;
}
const char *diag_avis(int l) {
    static const char *a[6][2] = {{"CHARGEMENT DES PILOTES...", "QUELQUES SECONDES"}, {diag_err, "LE CODE EST DANS LE RAPPORT"}, {"PILOTES OK, MAIS PSP-290 NON DETECTE", "REBRANCHE-LE A FOND, PUIS APPUIE SUR X"},
        {"PSP-290 RECONNU, AUCUN SATELLITE POUR L'INSTANT", "METS-TOI DEHORS, A L'ARRET, ET ATTENDS"}, {"SATELLITES RECUS, POSITION PAS ENCORE CALCULEE", "LA PREMIERE FOIS, COMPTE PLUSIEURS MINUTES"}, {"TOUT FONCTIONNE", "LE GPS EST PRET POUR LA ROUTE"}};
    return a[diag_phase()][l];
}
static void diag_ecris(void) {
    char *b = malloc(6000); if (!b) return; int k, v = sceKernelDevkitVersion(); ScePspDateTime d; sceRtcGetCurrentClockLocalTime(&d);
    k = sprintf(b, "PROBE - DIAGNOSTIC DU GPS PSP-290\r\n%02d/%02d/%d %02d:%02d, firmware %d.%d%d\r\n\r\nRESULTAT : %s\r\n           %s\r\n\r\nETAPES (essai %d)\r\n", d.day, d.month, d.year, d.hour, d.minute, v >> 24, v >> 16 & 255, v >> 8 & 255, diag_avis(0), diag_avis(1), diag.essais);
    for (int i = 0; i < NETAPE; i++) {
        if (i < diag.fait) k += sprintf(b + k, "%-16s %s  %08X\r\n", gps_etape[i], etape_ok(i) ? "ok   " : "ECHEC", diag.code[i]);
        else k += sprintf(b + k, "%-16s pas fait\r\n", gps_etape[i]);
    }
    k += sprintf(b + k, "\r\nusb %08X, etat du module %d, lecture %08X\r\nsatellites vus : %d au plus, signal le plus fort : %d\r\npositions recues : %u\r\n\r\nDEROULEMENT\r\n", diag.usb, diag.etat, diag.lect, diag.satmax, diag.snrmax, gps.stamp);
    for (int i = 0; i < njl; i++) k += sprintf(b + k, "%s\r\n", jl[i]);
    k += sprintf(b + k, "\r\nTa position n'est pas ecrite dans ce fichier.\r\n"); file_put("diagnostic.txt", b, k); free(b);
}
void diag_open(void) {
    gps_stop(); diag_on = 1; njl = vu = err = lect = loin = 0; ou = 0; diag_err[0] = 0; t0 = sceKernelGetSystemTimeLow(); note("debut du test"); gps_start();
}
void diag_close(void) { if (!diag_on) return; diag_ecris(); diag_on = 0; if (cfg.gps != 1) { gps_stop(); gps_start(); } }
void diag_tick(void) {
    if (!diag_on) return;
    int n = njl, st = gps.state; char b[60];
    if (st == GPS_ERROR && gps.errwhere && (gps.err != err || gps.errwhere != ou)) { err = gps.err; ou = gps.errwhere; snprintf(diag_err, sizeof diag_err, "BLOQUE A L'ETAPE %s", ou); snprintf(b, sizeof b, "ECHEC %s %08X", ou, err); note(b); }
    if (st != GPS_ERROR && diag.fait == NETAPE && !(vu & 1)) { vu |= 1; note("pilotes charges"); }
    if ((st == GPS_SEARCH || st == GPS_FIX) && (loin || !(vu & 2))) { note(loin ? "PSP-290 revenu" : "PSP-290 reconnu"); vu |= 2; loin = 0; }
    if (st == GPS_NODEV && vu & 2 && !loin) { loin = 1; note("PSP-290 perdu"); }
    if (diag.lect < 0 && diag.lect != lect) { lect = diag.lect; snprintf(b, sizeof b, "lecture refusee %08X", lect); note(b); }
    if (diag.satmax > 0 && !(vu & 4)) { vu |= 4; note("premier satellite"); }
    if (st == GPS_FIX && !(vu & 8)) { vu |= 8; diag.t_fix = diag_s(); note("position trouvee"); }
    if (n != njl) diag_ecris();
}
