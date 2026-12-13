#pragma once
enum { B_UP = 1, B_DOWN = 2, B_LEFT = 4, B_RIGHT = 8, B_X = 16, B_O = 32, B_SQ = 64, B_TRI = 128, B_L = 256, B_R = 512, B_START = 1024, B_SEL = 2048 };
void ui_boot(int t);                                   // animation de demarrage
int  ui_boot_len(void);
void ui_loading(const char *what);
void ui_frame(int hit, int rep, int held, int lx, int ly, float dt);  // appuis, repetition, maintenus, stick
void ui_toast(const char *a, const char *b);
int  ui_is_night(void);
int  ui_power(int hit, float dt);                      // courant de la voiture : 1 = il est temps de dormir
void ui_resumed(void);
int  ui_etat(int *rapide);                             // ecran courant, menu rapide ouvert (banc d'essai)
int  ui_eco(void);                                    // mode eco actif : processeur ralenti, 30 images/s
void ui_secours(const char *morceau);                 // demarrage de secours : le dire au lieu de l'accueil
int  ui_sauver(void);                                  // 1 une fois : la batterie est presque vide, tout ecrire
