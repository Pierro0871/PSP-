// Rendu 240x136 en 256 couleurs, agrandi x2 par le GU (vrais gros pixels).
#pragma once
#include "assets.h"
#define SW 240
#define SH 136
#define STRIDE 256

#define K 1
#define N(i) (2 + (i))
#define SKY(i) (16 + (i))
#define CH(i) (32 + (i))
#define A(i) (40 + (i))
#define B(i) (48 + (i))
#define Y(i) (56 + (i))
#define R(i) (64 + (i))
#define G(i) (72 + (i))
#define T(i) (80 + (i))
#define C(i) (88 + (i))
#define W(i) (120 + (i))                        // arbres de la carte, fond studio
enum { M_LAND = 96, M_WATER, M_WOOD, M_PARK, M_CASE, M_MINOR, M_TERT, M_SEC, M_PRIM, M_TRUNK, M_MOTOR, M_RAIL,
       M_ROUTE, M_ROUTE2, M_GRID, M_LABEL, M_WAVE = 117, M_LINE, M_FOAM, M_BATI = 128, M_BATI2 };   // batiments et leur ombre
extern int gfx_t;                               // compteur d'images (vagues, scintillements)
enum { L_BG = 112, L_OFF, L_DIM, L_ON, L_HOT };

extern unsigned char *fb;                       // tampon courant (STRIDE x SH)

void gfx_init(void);
void gfx_present(int scanlines);
void gfx_set_look(int theme, int car, int night); // recalcule la palette
void gfx_moment(int m);                           // lumiere du studio : 0 plein jour, 1 aube, 2 couchant (avant gfx_set_look)
void gfx_set_cover(const unsigned char rgb[64][3]); // couleurs 160..223, reservees a la pochette
void gfx_set_sat(const unsigned char (*rgb)[3], int n); // couleurs des photos : 130..159 puis 224..255 (62 au plus)
unsigned char *gfx_prev(void);                  // derniere image envoyee a l'ecran
void gfx_fade(float f);                           // 0 = noir, 1 = normal

void clip_set(int x0, int y0, int x1, int y1);    // bornes x1,y1 exclues
void clip_reset(void);
void px(int x, int y, int c);
void rect(int x, int y, int w, int h, int c);
void frame(int x, int y, int w, int h, int c);
void hline(int x0, int x1, int y, int c);
void line(int x0, int y0, int x1, int y1, int w, int c);
void poly(const short *xy, int n, int c);         // remplissage pair-impair
void dither(int x, int y, int w, int h, int c);   // damier
void circle(int cx, int cy, int r, int c);        // disque plein
void spr(const Sprite *s, int x, int y);
void spr_flip(const Sprite *s, int x, int y);                 // en miroir
void spr_scaled(const Sprite *s, int cx, int by, float sc);   // ancre : bas-centre
void glow(int cx, int cy, int r, int c, int force);           // halo trame
void spr_tint(const Sprite *s, int x, int y, int c1, int c2, int flip, int scale);
void panel(int x, int y, int w, int h, int base);             // cadre biseaute

int  text8(int x, int y, const char *s, int c);                 // police 8x8, renvoie x final
void text8s(int x, int y, const char *s, int c, int sh);        // avec ombre
void text_big(int x, int y, const char *s, int scale, int c);   // c<0 : degrade chrome
int  text3(int x, int y, const char *s, int c);                 // mini 3x5
int  w8(const char *s);
int  w3(const char *s);
void text8_fit(int x, int y, int w, const char *s, int c, int t); // defile si trop long
void seg7(int x, int y, int w, int h, int t, const char *s, int on, int off);
