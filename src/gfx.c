#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "gfx.h"
#include "app.h"

static unsigned char __attribute__((aligned(64))) bufs[2][STRIDE * 256];
static unsigned int __attribute__((aligned(64))) clut[2][256];
static unsigned int __attribute__((aligned(64))) list[8192];
static unsigned char pal[256][3];
unsigned char *fb = bufs[0]; int gfx_t;
static int cur, cx0, cy0, cx1 = SW, cy1 = SH;
static float fade = 1;

typedef struct { float u, v; short x, y, z; } VT;
typedef struct { unsigned int c; short x, y, z; } VC;

void gfx_init(void) {
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, 512);
    sceGuDispBuffer(480, 272, (void *)0x88000, 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuClearColor(0xff000000);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

void gfx_present(int scanlines) {
    unsigned int *cl = clut[cur];
    for (int i = 0; i < 256; i++) {
        int r = pal[i][0] * fade, g = pal[i][1] * fade, b = pal[i][2] * fade;
        cl[i] = 0xff000000 | (b << 16) | (g << 8) | r;
    }
    sceKernelDcacheWritebackAll();
    sceGuStart(GU_DIRECT, list);
    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuClutMode(GU_PSM_8888, 0, 0xff, 0);
    sceGuClutLoad(32, cl);
    sceGuTexMode(GU_PSM_T8, 0, 0, 0);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexFlush();
    sceGuTexImage(0, 256, 256, STRIDE, bufs[cur]);
    VT *v = sceGuGetMemory(2 * sizeof(VT));
    v[0].u = 0; v[0].v = 0; v[0].x = 0; v[0].y = 0; v[0].z = 0;
    v[1].u = SW; v[1].v = SH; v[1].x = 480; v[1].y = 272; v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
    if (scanlines) {
        sceGuDisable(GU_TEXTURE_2D);
        sceGuEnable(GU_BLEND);
        sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
        VC *l = sceGuGetMemory(SH * 2 * sizeof(VC));
        for (int i = 0; i < SH; i++) {
            l[i * 2].c = l[i * 2 + 1].c = 0x38000000;
            l[i * 2].x = 0; l[i * 2].y = i * 2 + 1; l[i * 2].z = 0;
            l[i * 2 + 1].x = 480; l[i * 2 + 1].y = i * 2 + 2; l[i * 2 + 1].z = 0;
        }
        sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, SH * 2, 0, l);
    }
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
    cur ^= 1;
    fb = bufs[cur];
}

unsigned char *gfx_prev(void) { return bufs[cur ^ 1]; }
void gfx_fade(float f) { fade = f < 0 ? 0 : f > 1 ? 1 : f; }

static void hex(int i, unsigned int h) { pal[i][0] = h >> 16; pal[i][1] = h >> 8; pal[i][2] = h; }
static void ramp(int base, int n, const unsigned int *st, int ns) {
    for (int i = 0; i < n; i++) {
        float t = (float)i / (n - 1) * (ns - 1);
        int k = (int)t; if (k > ns - 2) k = ns - 2;
        float f = t - k;
        for (int c = 0; c < 3; c++) {
            int a = (st[k] >> (16 - c * 8)) & 255, b = (st[k + 1] >> (16 - c * 8)) & 255;
            pal[base + i][c] = a + (b - a) * f;
        }
    }
}

static unsigned char cov[64][3]; static int lt, lc, ln_;
void gfx_set_cover(const unsigned char c[64][3]) { memcpy(cov, c, sizeof cov); gfx_set_look(lt, lc, ln_); }
static unsigned char satp[62][3]; static int nsatp;
void gfx_set_sat(const unsigned char (*c)[3], int n) { nsatp = n < 0 ? 0 : n > 62 ? 62 : n; memcpy(satp, c, nsatp * 3); gfx_set_look(lt, lc, ln_); }
static void paint(void) {                                       // peinture perso : un degrade construit autour de la teinte choisie
    static const float k[6] = {.15f, .40f, .72f, 1, 1.12f, 1.2f}, w[6] = {0, 0, 0, 0, .38f, .78f}; unsigned int st[6];
    float h = cfg.hsv[0] / 60.0f, s = cfg.hsv[1] / 100.0f, v = cfg.hsv[2] * 2.55f; int q = (int)h % 6; float f = h - (int)h, a = 1 - s, b = 1 - s * f, c = 1 - s * (1 - f);
    const float t[6][3] = {{1, c, a}, {b, 1, a}, {a, 1, c}, {a, b, 1}, {c, a, 1}, {1, a, b}};
    for (int i = 0; i < 6; i++) { st[i] = 0; for (int j = 0; j < 3; j++) { float x = t[q][j] * v * k[i]; if (x > 255) x = 255; st[i] = st[i] << 8 | (int)(x + (255 - x) * w[i]); } }
    ramp(88, 8, st, 6);
}
static int moment; void gfx_moment(int m) { moment = m; }
void gfx_set_look(int theme, int car, int night) {
    static const unsigned int sky[2][6] = {{0x3c70a8, 0x5a8cbc, 0x86aecc, 0xb4ccda, 0xd4dedf, 0xe8e8de}, {0x04060c, 0x070b16, 0x0c1424, 0x162238, 0x243248, 0x3c4858}};   // jour, nuit
    // retroeclairage des cadrans : vert, ambre, rouge, bleu
    static const unsigned int aa[4][4] = {{0x0a2016, 0x14623e, 0x36b874, 0xc4ffdc}, {0x2a1404, 0x8a4808, 0xf09820, 0xffe4a0}, {0x2c0806, 0x8c1c14, 0xf04a30, 0xffc8b0}, {0x08182c, 0x1c4c88, 0x4c98e0, 0xd0ecff}};
    static const unsigned int bb[4][4] = {{0x241404, 0x74440c, 0xe09828, 0xffe8b0}, {0x0a2016, 0x14623e, 0x36b874, 0xc4ffdc}, {0x241404, 0x74440c, 0xe09828, 0xffe8b0}, {0x14181c, 0x4a545c, 0xa4b0b8, 0xf4f8fa}};
    static const unsigned int cars[6][6] = {{0x22060e, 0x5c0c1c, 0xa41424, 0xdc2430, 0xff7058, 0xffd0b8},   // rouge
        {0x1c1c28, 0x545468, 0x9090a4, 0xd0d0dc, 0xf0f0f6, 0xffffff}, {0x060610, 0x10101c, 0x20202e, 0x343446, 0x70708c, 0xc8c8e0},
        {0x060a24, 0x0c1c54, 0x14389c, 0x2060d8, 0x60a8ff, 0xd0ecff}, {0x04180c, 0x083820, 0x0c5c38, 0x188850, 0x60c888, 0xd0ffe0},
        {0x14161c, 0x34383f, 0x646a74, 0x9aa0aa, 0xc8ced6, 0xffffff}};                                     // blanc noir bleu vert argent
    static const unsigned int day[16] = {0x2a2d30, 0x1c4a78, 0x23402c, 0x2e5636, 0x121416, 0x787c80, 0xb0b4b6, 0xf0d878,
        0xf0a840, 0xe87038, 0xe04848, 0x5a5c60, 0x40c8ff, 0x0c5484, 0x34373a, 0xffffff};
    static const unsigned int lcd[4][5] = {{0x08140e, 0x10261a, 0x1c6440, 0x44d488, 0xd4ffe0}, {0x180c04, 0x2a1608, 0x8c4808, 0xffa028, 0xfff0b0},
        {0x180606, 0x2c0c0a, 0x8c2018, 0xff5840, 0xffd8c8}, {0x040c18, 0x0c1a30, 0x1c5090, 0x58b0ff, 0xe8f6ff}};
    lt = theme; lc = car; ln_ = night;
    memcpy(pal, base_pal, sizeof pal); memcpy(pal[160], cov, sizeof cov);
    for (int i = 0; i < nsatp; i++) memcpy(pal[i < 30 ? 130 + i : 194 + i], satp[i], 3);
    theme &= 3;
    ramp(16, 16, sky[night != 0], 6); ramp(40, 8, aa[theme], 4); ramp(48, 8, bb[theme], 4); if (car == 6) paint(); else ramp(88, 8, cars[car % 6], 6);
    for (int i = 0; i < 16; i++) hex(96 + i, day[i]);
    hex(117, 0x3c88c4); hex(118, 0xffe8b0); hex(119, 0x24272a); hex(M_BATI, 0x4e4943); hex(M_BATI2, 0x151618);
    for (int i = 0; i < 5; i++) hex(112 + i, lcd[theme][i]);
    if (!night && moment) {                                      // fond de studio teinte : rose pale a l'aube, orange au couchant
        static const unsigned char te[2][3] = {{100, 88, 92}, {108, 84, 62}};
        for (int i = 120; i < 128; i++) for (int c = 0; c < 3; c++) { int v = pal[i][c] * te[moment - 1][c] / 100; pal[i][c] = v > 255 ? 255 : v; }
    }
    if (night) for (int i = 1; i < 256; i++) if (i < 16 || i > 31) {      // nuit : moins de bleu et de lumiere ; les photos assombries sans virer au brun
        int ph = (i >= 130 && i < 160) || i >= 224;
        pal[i][0] = pal[i][0] * (ph ? 62 : 74) / 100; pal[i][1] = pal[i][1] * (ph ? 62 : 65) / 100; pal[i][2] = pal[i][2] * (ph ? 60 : 62) / 100;
    }
}

void clip_set(int x0, int y0, int x1, int y1) {
    cx0 = x0 < 0 ? 0 : x0; cy0 = y0 < 0 ? 0 : y0; cx1 = x1 > SW ? SW : x1; cy1 = y1 > SH ? SH : y1;
}
void clip_reset(void) { clip_set(0, 0, SW, SH); }
void px(int x, int y, int c) { if (x >= cx0 && x < cx1 && y >= cy0 && y < cy1) fb[y * STRIDE + x] = c; }
void hline(int x0, int x1, int y, int c) {
    if (y < cy0 || y >= cy1) return;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (x0 < cx0) x0 = cx0;
    if (x1 >= cx1) x1 = cx1 - 1;
    if (x1 >= x0) memset(fb + y * STRIDE + x0, c, x1 - x0 + 1);
}
void rect(int x, int y, int w, int h, int c) { if (w > 0) for (int i = 0; i < h; i++) hline(x, x + w - 1, y + i, c); }
void frame(int x, int y, int w, int h, int c) { rect(x, y, w, 1, c); rect(x, y + h - 1, w, 1, c); rect(x, y, 1, h, c); rect(x + w - 1, y, 1, h, c); }
void dither(int x, int y, int w, int h, int c) { for (int j = y; j < y + h; j++) for (int i = x + ((x + j) & 1); i < x + w; i += 2) px(i, j, c); }
void circle(int cx, int cy, int r, int c) { for (int y = -r; y <= r; y++) { int e = (int)sqrtf(r * r - y * y + r * .8f); hline(cx - e, cx + e, cy + y, c); } }
void panel(int x, int y, int w, int h, int b) { rect(x, y, w, h, b); frame(x, y, w, h, K); hline(x + 1, x + w - 2, y + 1, b + 2); hline(x + 1, x + w - 2, y + h - 2, b - 1); }

static int outcode(int x, int y, int m) { return (x < cx0 - m) | (x >= cx1 + m) << 1 | (y < cy0 - m) << 2 | (y >= cy1 + m) << 3; }
void line(int x0, int y0, int x1, int y1, int w, int c) {
    // decoupe Cohen-Sutherland (les cartes envoient des coordonnees tres loin de l'ecran)
    int m = w + 1, a = outcode(x0, y0, m), b = outcode(x1, y1, m);
    for (int it = 0; it < 8 && (a | b); it++) {
        if (a & b) return;
        int o = a ? a : b; float fx = x0, fy = y0, dx = x1 - x0, dy = y1 - y0, x, y;
        if (o & 8)      { y = cy1 + m - 1; x = fx + dx * (y - fy) / dy; }
        else if (o & 4) { y = cy0 - m;     x = fx + dx * (y - fy) / dy; }
        else if (o & 2) { x = cx1 + m - 1; y = fy + dy * (x - fx) / dx; }
        else            { x = cx0 - m;     y = fy + dy * (x - fx) / dx; }
        if (o == a) { x0 = x; y0 = y; a = outcode(x0, y0, m); } else { x1 = x; y1 = y; b = outcode(x1, y1, m); }
    }
    if (a | b) return;
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy, o = w / 2;
    int steep = -dy > dx;
    for (;;) {
        if (w == 1) px(x0, y0, c);
        else if (w >= 4) rect(x0 - o, y0 - o, w, w, c);
        else if (steep) hline(x0 - o, x0 - o + w - 1, y0, c);
        else for (int i = 0; i < w; i++) px(x0, y0 - o + i, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}

void poly(const short *p, int n, int c) {
    int lo = 32767, hi = -32768;
    for (int i = 0; i < n; i++) { int y = p[i * 2 + 1]; if (y < lo) lo = y; if (y > hi) hi = y; }
    if (lo < cy0) lo = cy0;
    if (hi >= cy1) hi = cy1 - 1;
    static float xs[128];
    for (int y = lo; y <= hi; y++) {
        int k = 0; float fy = y + .5f;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            float ya = p[i * 2 + 1], yb = p[j * 2 + 1];
            if ((ya > fy) != (yb > fy) && k < 128) {
                float x = p[i * 2] + (fy - ya) * (p[j * 2] - p[i * 2]) / (yb - ya);
                int q = k++;
                while (q > 0 && xs[q - 1] > x) { xs[q] = xs[q - 1]; q--; }
                xs[q] = x;
            }
        }
        for (int i = 0; i + 1 < k; i += 2) {
            int a = xs[i] < -9 ? -9 : xs[i] > 999 ? 999 : (int)xs[i], b = xs[i + 1] < -9 ? -9 : xs[i + 1] > 999 ? 999 : (int)xs[i + 1];
            hline(a, b, y, c);
            if (c == M_WATER && !(y & 3)) for (int q = a < cx0 ? cx0 : a; q <= b && q < cx1; q++) if ((q + y * 11 + gfx_t / 5 * (y & 4 ? 1 : -1) + 4096) % 29 < 4) fb[y * STRIDE + q] = M_WAVE;
        }
    }
}

void spr(const Sprite *s, int x, int y) {
    for (int j = 0; j < s->h; j++) for (int i = 0; i < s->w; i++) { int v = s->px[j * s->w + i]; if (v) px(x + i, y + j, v); }
}
void spr_flip(const Sprite *s, int x, int y) {
    for (int j = 0; j < s->h; j++) for (int i = 0; i < s->w; i++) { int v = s->px[j * s->w + i]; if (v) px(x + s->w - 1 - i, y + j, v); }
}
void glow(int cx, int cy, int r, int c, int force) {
    static const unsigned char bay[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) { int d = x * x + y * y; if (d < r * r && force * (r * r - d) / (r * r) > bay[(cy + y) & 3][(cx + x) & 3]) px(cx + x, cy + y, c); }
}
void spr_scaled(const Sprite *s, int cx, int by, float sc) {
    int w = s->w * sc, h = s->h * sc;
    if (w < 2 || h < 2 || w > 600) return;
    int x = cx - w / 2, y = by - h, ux = (s->w << 12) / w, uy = (s->h << 12) / h;
    for (int j = 0; j < h; j++) {
        if (y + j < cy0 || y + j >= cy1) continue;
        const unsigned char *r = s->px + ((j * uy) >> 12) * s->w;
        for (int i = 0; i < w; i++) { int v = r[(i * ux) >> 12]; if (v) px(x + i, y + j, v); }
    }
}
void spr_tint(const Sprite *s, int x, int y, int c1, int c2, int flip, int k) {
    for (int j = 0; j < s->h; j++) for (int i = 0; i < s->w; i++) {
        int v = s->px[j * s->w + (flip ? s->w - 1 - i : i)];
        if (v) rect(x + i * k, y + j * k, k, k, v == N(7) ? c1 : c2);
    }
}

int text8(int x, int y, const char *s, int c) {
    for (; *s; s++, x += 8) {
        if (x < -8 || x >= SW) continue;
        const unsigned char *g = font8[(unsigned char)*s];
        for (int j = 0; j < 8; j++) for (int i = 0, b = g[j]; b; i++, b >>= 1) if (b & 1) px(x + i, y + j, c);
    }
    return x;
}
void text8s(int x, int y, const char *s, int c, int sh) { text8(x + 1, y + 1, s, sh); text8(x, y, s, c); }
void text_big(int x, int y, const char *s, int k, int c) {
    static const unsigned char gr[10] = {7, 7, 6, 6, 3, 3, 2, 2, 1, 1};
    for (; *s; s++, x += 8 * k) {
        const unsigned char *g = font8[(unsigned char)*s];
        for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) if (g[j] >> i & 1)
            for (int b = 0; b < k; b++) {
                int q = (j * k + b) * 10 / (7 * k);
                hline(x + i * k, x + i * k + k - 1, y + j * k + b, c < 0 ? CH(gr[q > 9 ? 9 : q]) : c);
            }
    }
}
// Latin-1 -> capitale sans accent
static int pli(int ch) {
    static const char t[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYPS";
    if (ch >= 'a' && ch <= 'z') return ch - 32;
    if (ch >= 0xE0) return ch == 0xF7 ? '/' : t[ch - 0xE0];
    if (ch >= 0xC0) return t[ch - 0xC0];
    return ch < 128 ? ch : ' ';
}
int text3(int x, int y, const char *s, int c) {
    for (; *s; s++, x += 4) {
        const unsigned char *g = font3[pli((unsigned char)*s)];
        for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) if (g[j] >> (2 - i) & 1) px(x + i, y + j, c);
    }
    return x;
}
int w8(const char *s) { return strlen(s) * 8; }
int w3(const char *s) { return strlen(s) * 4 - 1; }
void text8_fit(int x, int y, int w, const char *s, int c, int t) {
    int tw = w8(s), ox0 = cx0, oy0 = cy0, ox1 = cx1, oy1 = cy1;
    if (tw <= w) { text8(x, y, s, c); return; }
    clip_set(x > ox0 ? x : ox0, oy0, x + w < ox1 ? x + w : ox1, oy1);
    int per = tw + 24, o = t < 90 ? 0 : ((t - 90) / 2) % per;
    text8(x - o, y, s, c); text8(x - o + per, y, s, c);
    cx0 = ox0; cy0 = oy0; cx1 = ox1; cy1 = oy1;
}

void seg7(int x, int y, int w, int h, int t, const char *s, int on, int off) {
    static const unsigned char m[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    int hh = h / 2;
    for (; *s; s++) {
        if (*s == ':') { rect(x, y + hh / 2, t, t, on); rect(x, y + hh + hh / 2, t, t, on); x += t * 2 + 1; continue; }
        if (*s == '.') { rect(x - 1, y + h - t, t, t, on); x += t + 1; continue; }
        int b = *s == '-' ? 0x40 : (*s >= '0' && *s <= '9') ? m[*s - '0'] : 0;
        for (int i = 0; i < 7; i++) {
            int c = b >> i & 1 ? on : off;
            if (!c) continue;
            switch (i) {
                case 0: for (int k = 0; k < t; k++) hline(x + 1 + k, x + w - 2 - k, y + k, c); break;
                case 3: for (int k = 0; k < t; k++) hline(x + 1 + k, x + w - 2 - k, y + h - 1 - k, c); break;
                case 6: rect(x + t, y + hh - t / 2, w - 2 * t, t, c); break;
                case 1: for (int k = 0; k < t; k++) rect(x + w - 1 - k, y + 1 + k, 1, hh - 2 - k, c); break;
                case 2: for (int k = 0; k < t; k++) rect(x + w - 1 - k, y + hh + 1, 1, h - hh - 2 - k, c); break;
                case 4: for (int k = 0; k < t; k++) rect(x + k, y + hh + 1, 1, h - hh - 2 - k, c); break;
                case 5: for (int k = 0; k < t; k++) rect(x + k, y + 1 + k, 1, hh - 2 - k, c); break;
            }
        }
        x += w + t;
    }
}
