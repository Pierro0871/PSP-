// Pochettes d'album reduites en pixel art 48x48, 64 couleurs, sur un thread de fond.
#include <pspkernel.h>
#include <stdlib.h>
#include <stdio.h>
#include "app.h"
void gfx_set_cover(const unsigned char rgb[64][3]);   // gfx.h definit des macros d'une lettre, incompatibles avec stb
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 2000
#include "lib/stb_image.h"

unsigned char cover_px[COVER * COVER]; volatile int cover_ok;
static SceUID sema; static volatile int state;               // 0 libre, 1 en cours, 2 pret, 3 rien
static struct { char path[512]; int off, len; } rq;
static unsigned char out[COVER * COVER], cpal[64][3];

static unsigned char *lire_bloc(const char *p, int off, int *len) {
    MFile f; if (mf_open(&f, p) < 0) return 0;
    if (!off) *len = f.size;
    unsigned char *b = 0;
    if (*len > 0 && *len < 2500000 && (b = malloc(*len)) && (mf_seek(&f, off) < 0 || mf_read(&f, b, *len) <= 0)) { free(b); b = 0; }
    mf_close(&f); return b;
}

// coupe mediane : 64 couleurs
static unsigned char sm[COVER * COVER][3]; static short ord[COVER * COVER]; static int axis;
static int cmp(const void *a, const void *b) { return sm[*(short *)a][axis] - sm[*(short *)b][axis]; }
static void quant(void) {
    static struct { short a, n; } box[64]; int nb = 1; const int N_ = COVER * COVER;
    for (int i = 0; i < N_; i++) ord[i] = i;
    box[0].a = 0; box[0].n = N_;
    while (nb < 64) {
        int bi = -1, ba = 0; long best = 0;
        for (int i = 0; i < nb; i++) for (int c = 0; c < 3; c++) {
            int lo = 255, hi = 0; for (int k = 0; k < box[i].n; k++) { int v = sm[ord[box[i].a + k]][c]; if (v < lo) lo = v; if (v > hi) hi = v; }
            long s = (long)(hi - lo) * (box[i].n > 40 ? 40 : box[i].n); if (box[i].n > 1 && s > best) { best = s; bi = i; ba = c; }
        }
        if (bi < 0) break;
        axis = ba; qsort(ord + box[bi].a, box[bi].n, sizeof(short), cmp);
        int h = box[bi].n / 2; box[nb].a = box[bi].a + h; box[nb++].n = box[bi].n - h; box[bi].n = h;
    }
    memset(cpal, 0, sizeof cpal);
    for (int i = 0; i < nb; i++) {
        int s[3] = {0, 0, 0}; for (int k = 0; k < box[i].n; k++) for (int c = 0; c < 3; c++) s[c] += sm[ord[box[i].a + k]][c];
        for (int c = 0; c < 3; c++) cpal[i][c] = s[c] / box[i].n;
        for (int k = 0; k < box[i].n; k++) out[ord[box[i].a + k]] = 160 + i;
    }
}

static int make(const unsigned char *b, int len) {
    int w, h, c; if (!stbi_info_from_memory(b, len, &w, &h, &c) || w < 16 || h < 16 || w * h > 2300000) return 0;
    unsigned char *p = stbi_load_from_memory(b, len, &w, &h, &c, 3); if (!p) return 0;
    int s = w < h ? w : h, ox = (w - s) / 2, oy = (h - s) / 2;
    for (int y = 0; y < COVER; y++) for (int x = 0; x < COVER; x++) {
        int x0 = ox + x * s / COVER, x1 = ox + (x + 1) * s / COVER, y0 = oy + y * s / COVER, y1 = oy + (y + 1) * s / COVER, n = 0, v[3] = {0, 0, 0};
        if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1;
        for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++, n++) for (int k = 0; k < 3; k++) v[k] += p[(j * w + i) * 3 + k];
        for (int k = 0; k < 3; k++) sm[y * COVER + x][k] = v[k] / n;
    }
    stbi_image_free(p); quant(); return 1;
}

static int worker(SceSize a, void *arg) {
    static const char *nm[] = {"cover.jpg", "folder.jpg", "Cover.jpg", "Folder.jpg", "cover.png"};
    for (;;) {
        sceKernelWaitSema(sema, 1, 0);
        int ok = 0, len = rq.len; unsigned char *b = rq.len ? lire_bloc(rq.path, rq.off, &len) : 0;
        if (b) { ok = make(b, len); free(b); }
        char *s = strrchr(rq.path, '/');
        for (int i = 0; !ok && s && i < 5; i++) { char p[560]; snprintf(p, sizeof p, "%.*s/%s", (int)(s - rq.path), rq.path, nm[i]); len = 0; if ((b = lire_bloc(p, 0, &len))) { ok = make(b, len); free(b); } }
        state = ok ? 2 : 3;
    }
    return 0;
}
void cover_init(void) {
    sema = sceKernelCreateSema("pochette", 0, 0, 1, 0);
    SceUID t = sceKernelCreateThread("pochette", worker, 0x40, 0x10000, PSP_THREAD_ATTR_USER, 0); if (t >= 0) sceKernelStartThread(t, 0, 0);
}
void cover_tick(void) {
    static char cur[512];
    if (state >= 2) { if (state == 2) { memcpy(cover_px, out, sizeof out); gfx_set_cover((const unsigned char (*)[3])cpal); cover_ok = 1; } state = 0; }
    if (state || !now.path[0] || !strcmp(cur, now.path)) return;
    strcpy(cur, now.path); strcpy(rq.path, now.path); rq.off = now.artoff; rq.len = now.artlen; cover_ok = 0; state = 1; sceKernelSignalSema(sema, 1);
}
