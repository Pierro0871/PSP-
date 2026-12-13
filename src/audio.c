// Lecteur : un thread decode vers un tampon circulaire, un autre alimente la carte son.
#include <pspkernel.h>
#include <pspaudio.h>
#include <psprtc.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include "app.h"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "lib/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#include "lib/dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include "lib/dr_wav.h"

#define RING 65536              // ~1,5 s a 44,1 kHz
#define BLOCK 1024
TrackInfo now;
volatile int au_paused = 1, au_index = -1, au_gen;
short au_vis[1024];
const char *eq_names[7] = {"PLAT", "BASSES", "ROCK", "VOIX", "AIGUS", "MEGA BASS", "PERSO"};

static short ring[RING * 2];
static volatile unsigned int wr, rd, flushreq;
static unsigned int start_wr; static int base_ms;
static volatile int pending, pend_ms;         // position affichee pendant un saut
static volatile int running, cmd, cmd_track, cmd_ms, beep_kind, beep_t;
static int *order, norder, opos, queue_dir = -1, *qlist, nqlist;       // queue_dir -2 : qlist
static SceUID th_dec, th_out, cmd_sema;

// ---------- decodeurs ----------
static struct {
    int type, start, end; MFile f;                         // 1 mp3, 2 flac, 3 wav
    drmp3dec mp3; unsigned char buf[16384]; int have, at; int toc_ok; unsigned char toc[100];
    drflac *flac; drwav wav;
} D;

static size_t cb_read(void *u, void *b, size_t n) { int r = mf_read(u, b, n); return r < 0 ? 0 : r; }
static drflac_bool32 cb_fseek(void *u, int o, drflac_seek_origin w) { MFile *f = u;
    return mf_seek(f, w == DRFLAC_SEEK_SET ? o : w == DRFLAC_SEEK_CUR ? f->pos + o : f->size + o) >= 0; }
static drflac_bool32 cb_ftell(void *u, drflac_int64 *c) { *c = ((MFile *)u)->pos; return 1; }
static drwav_bool32 cb_wseek(void *u, int o, drwav_seek_origin w) { MFile *f = u;
    return mf_seek(f, w == DRWAV_SEEK_SET ? o : w == DRWAV_SEEK_CUR ? f->pos + o : f->size + o) >= 0; }
static drwav_bool32 cb_wtell(void *u, drwav_int64 *c) { *c = ((MFile *)u)->pos; return 1; }

static TrackInfo *meta_dst;
static void cb_meta(void *u, drflac_metadata *m) {
    TrackInfo *t = meta_dst;
    if (m->type == DRFLAC_METADATA_BLOCK_TYPE_PICTURE && m->data.picture.pictureDataOffset && m->data.picture.pictureDataSize > 64 && (!t->artlen || m->data.picture.type == 3)) {
        t->artoff = m->data.picture.pictureDataOffset; t->artlen = m->data.picture.pictureDataSize; return; }
    if (m->type != DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) return;
    drflac_vorbis_comment_iterator it; drflac_uint32 len; const char *s; char tmp[160];
    drflac_init_vorbis_comment_iterator(&it, m->data.vorbis_comment.commentCount, m->data.vorbis_comment.pComments);
    while ((s = drflac_next_vorbis_comment(&it, &len))) {
        int n = len < sizeof tmp - 1 ? len : sizeof tmp - 1; memcpy(tmp, s, n); tmp[n] = 0;
        if (!strncasecmp(tmp, "TITLE=", 6)) to_latin1(tmp + 6, t->title, sizeof t->title);
        else if (!strncasecmp(tmp, "ARTIST=", 7)) to_latin1(tmp + 7, t->artist, sizeof t->artist);
        else if (!strncasecmp(tmp, "ALBUM=", 6)) to_latin1(tmp + 6, t->album, sizeof t->album);
    }
}

static void id3_text(const unsigned char *p, int n, char *out, int max) {
    char u8[600]; int k = 0;
    if (n < 2) return;
    int enc = p[0]; p++; n--;
    if (enc == 1 || enc == 2) {
        int be = enc == 2;
        if (n >= 2 && ((p[0] == 0xff && p[1] == 0xfe) || (p[0] == 0xfe && p[1] == 0xff))) { be = p[0] == 0xfe; p += 2; n -= 2; }
        for (int i = 0; i + 1 < n && k < 590; i += 2) {
            int c = be ? p[i] << 8 | p[i + 1] : p[i + 1] << 8 | p[i];
            if (!c) break;
            if (c < 0x80) u8[k++] = c;
            else if (c < 0x800) { u8[k++] = 0xc0 | c >> 6; u8[k++] = 0x80 | (c & 63); }
            else { u8[k++] = 0xe0 | c >> 12; u8[k++] = 0x80 | (c >> 6 & 63); u8[k++] = 0x80 | (c & 63); }
        }
    } else for (; k < n && k < 590 && p[k]; k++) u8[k] = p[k];
    u8[k] = 0;
    if (k) to_latin1(u8, out, max);
}

int id3_read(MFile *f, TrackInfo *t, int *end) {     // renvoie la taille du tag v2
    unsigned char h[10]; int skip = 0; *end = f->size;
    mf_seek(f, 0);
    if (mf_read(f, h, 10) == 10 && !memcmp(h, "ID3", 3)) {
        int size = (h[6] & 127) << 21 | (h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127), v = h[3], at = 10;
        skip = size + 10;
        if (h[5] & 0x40) { unsigned char e[4]; mf_read(f, e, 4);
            int es = v == 4 ? (e[0] & 127) << 21 | (e[1] & 127) << 14 | (e[2] & 127) << 7 | (e[3] & 127) : (e[0] << 24 | e[1] << 16 | e[2] << 8 | e[3]) + 4;
            if (es > 0 && es < size) at += es; }
        for (int guard = 0; guard < 64 && at + 10 < skip; guard++) {
            int hl = v == 2 ? 6 : 10, fs; unsigned char body[512];
            mf_seek(f, at);
            if (mf_read(f, h, hl) != hl || h[0] < 'A') break;
            if (v == 2) fs = h[3] << 16 | h[4] << 8 | h[5];
            else if (v == 4) fs = (h[4] & 127) << 21 | (h[5] & 127) << 14 | (h[6] & 127) << 7 | (h[7] & 127);
            else fs = h[4] << 24 | h[5] << 16 | h[6] << 8 | h[7];
            if (fs <= 0 || fs > skip) break;
            char *dst = 0;
            if (!memcmp(h, v == 2 ? "TT2" : "TIT2", v == 2 ? 3 : 4)) dst = t->title;
            else if (!memcmp(h, v == 2 ? "TP1" : "TPE1", v == 2 ? 3 : 4)) dst = t->artist;
            else if (!memcmp(h, v == 2 ? "TAL" : "TALB", v == 2 ? 3 : 4)) dst = t->album;
            if (dst) { int n = mf_read(f, body, fs < (int)sizeof body ? fs : (int)sizeof body); if (n > 0) id3_text(body, n, dst, 96); }
            if (!memcmp(h, v == 2 ? "PIC" : "APIC", v == 2 ? 3 : 4) && !t->artlen && fs > 64) {   // on cherche l'en-tete de l'image
                int n = mf_read(f, body, sizeof body < (unsigned)fs ? sizeof body : fs);
                for (int i = 0; i + 4 < n; i++) if ((body[i] == 0xff && body[i + 1] == 0xd8 && body[i + 2] == 0xff) || !memcmp(body + i, "\x89PNG", 4)) { t->artoff = at + hl + i; t->artlen = fs - i; break; }
            }
            at += hl + fs;
        }
    }
    if (f->size > 128) {
        unsigned char b[129]; b[0] = 0;
        mf_seek(f, f->size - 128);
        if (mf_read(f, b + 1, 128) == 128 && !memcmp(b + 1, "TAG", 3)) {
            *end = f->size - 128;
            char *d[3] = {t->title, t->artist, t->album};
            for (int i = 0; i < 3; i++) if (!d[i][0]) {
                unsigned char q[32]; q[0] = 0; memcpy(q + 1, b + 4 + i * 30, 30); q[31] = 0;
                int n = 30; while (n && (q[n] == ' ' || !q[n])) n--;
                if (n) id3_text(q, n + 1, d[i], 96);
            }
        }
    }
    return skip;
}

static void mp3_fill(void) {
    if (D.at) { memmove(D.buf, D.buf + D.at, D.have - D.at); D.have -= D.at; D.at = 0; }
    int want = sizeof D.buf - D.have;
    if (want > D.end - D.f.pos) want = D.end - D.f.pos;
    if (want > 0) { int r = mf_read(&D.f, D.buf + D.have, want); if (r > 0) D.have += r; }
}
static int mp3_frame(short *pcm, drmp3dec_frame_info *fi) {
    for (int guard = 0; guard < 400; guard++) {
        if (D.have - D.at < 4096) mp3_fill();
        if (D.have - D.at < 8) return 0;
        int n = drmp3dec_decode_frame(&D.mp3, D.buf + D.at, D.have - D.at, pcm, fi);
        if (!fi->frame_bytes) { if (D.have - D.at < 4096) return 0; D.at += 2048; continue; }
        D.at += fi->frame_bytes;
        if (n > 0) return n;
    }
    return 0;
}

static void dec_close(void) {
    if (D.type == 2 && D.flac) drflac_close(D.flac);
    if (D.type == 3) drwav_uninit(&D.wav);
    if (D.type) mf_close(&D.f);
    D.type = 0; D.flac = 0;
}

static short pcm[DRMP3_MAX_SAMPLES_PER_FRAME * 2];
static int dec_open(const char *path, TrackInfo *t) {
    dec_close(); memset(t, 0, sizeof *t); snprintf(t->path, sizeof t->path, "%s", path);
    const char *e = strrchr(path, '.');
    if (!e || mf_open(&D.f, path) < 0) return -1;
    if (!strcasecmp(e, ".flac")) {
        meta_dst = t; D.type = 2; D.flac = drflac_open_with_metadata(cb_read, cb_fseek, cb_ftell, cb_meta, &D.f, 0);
        if (!D.flac) { dec_close(); return -1; }
        t->rate = D.flac->sampleRate; t->ch = D.flac->channels;
        t->ms = D.flac->totalPCMFrameCount * 1000 / t->rate; strcpy(t->fmt, "FLAC");
    } else if (!strcasecmp(e, ".wav")) {
        if (!drwav_init(&D.wav, cb_read, cb_wseek, cb_wtell, &D.f, 0)) { mf_close(&D.f); return -1; }
        D.type = 3; t->rate = D.wav.sampleRate; t->ch = D.wav.channels;
        t->ms = D.wav.totalPCMFrameCount * 1000 / t->rate; strcpy(t->fmt, "WAV");
    } else {
        D.type = 1; D.start = id3_read(&D.f, t, &D.end); D.have = D.at = 0; D.toc_ok = 0;
        mf_seek(&D.f, D.start); drmp3dec_init(&D.mp3);
        drmp3dec_frame_info fi; int n = 0;
        mp3_fill();
        // en-tete Xing / Info : duree exacte et table de recherche pour les VBR
        unsigned int frames = 0;
        for (int i = 0; i < D.have - 120 && i < 4096; i++)
            if (!memcmp(D.buf + i, "Xing", 4) || !memcmp(D.buf + i, "Info", 4)) {
                unsigned char *x = D.buf + i + 4; int fl = x[3]; x += 4;
                if (fl & 1) { frames = x[0] << 24 | x[1] << 16 | x[2] << 8 | x[3]; x += 4; }
                if (fl & 2) x += 4;
                if ((fl & 4) && x + 100 <= D.buf + D.have) { memcpy(D.toc, x, 100); D.toc_ok = 1; }
                break;
            }
        n = mp3_frame(pcm, &fi);
        if (!n) { dec_close(); return -1; }
        t->rate = fi.sample_rate; t->ch = fi.channels; t->kbps = fi.bitrate_kbps; strcpy(t->fmt, "MP3");
        if (frames) t->ms = (long long)frames * n * 1000 / t->rate;
        else t->ms = t->kbps ? (long long)(D.end - D.start) * 8 / t->kbps : 0;
        D.have = D.at = 0; mf_seek(&D.f, D.start); drmp3dec_init(&D.mp3);
    }
    if (t->ms > 0 && !t->kbps) t->kbps = (long long)D.f.size * 8 / t->ms;
    else if (t->ms > 0 && D.type == 1) t->kbps = (long long)(D.end - D.start) * 8 / t->ms;
    if (!t->title[0]) lib_name(path, t->title, sizeof t->title);
    if (t->rate < 8000 || t->rate > 96000 || t->ch < 1 || t->ch > 2) { dec_close(); return -1; }
    return 0;
}

static void dec_seek(TrackInfo *t, int ms) {
    if (ms < 0) ms = 0;
    if (D.type == 2) drflac_seek_to_pcm_frame(D.flac, (long long)ms * t->rate / 1000);
    else if (D.type == 3) drwav_seek_to_pcm_frame(&D.wav, (long long)ms * t->rate / 1000);
    else if (D.type == 1 && t->ms > 0) {
        float p = (float)ms / t->ms, f = p; if (p > .999f) p = f = .999f;
        if (D.toc_ok) { int i = p * 100; float a = D.toc[i], b = i < 99 ? D.toc[i + 1] : 256; f = (a + (b - a) * (p * 100 - i)) / 256; }
        mf_seek(&D.f, D.start + (int)(f * (D.end - D.start))); D.have = D.at = 0; drmp3dec_init(&D.mp3);
    }
}

static int dec_read(short *out) {                      // <= 1152 trames stereo
    int n = 0, ch = 2;
    if (D.type == 1) { drmp3dec_frame_info fi; n = mp3_frame(out, &fi); ch = fi.channels; }
    else if (D.type == 2) { ch = D.flac->channels; n = drflac_read_pcm_frames_s16(D.flac, 1152, out); }
    else if (D.type == 3) { ch = D.wav.channels; n = drwav_read_pcm_frames_s16(&D.wav, 1152, out); }
    if (ch == 1) for (int i = n - 1; i >= 0; i--) out[i * 2] = out[i * 2 + 1] = out[i];
    return n;
}

// ---------- egaliseur a 5 bandes : deux plateaux aux bouts, trois cloches au milieu ----------
typedef struct { float b0, b1, b2, a1, a2; int on; } Bq;
static Bq F[5]; static float Z[5][2][2], pre = 1; static volatile int eq_gen, eq_want;
static void biquad(Bq *f, int kind, float f0, float db) {
    float a = powf(10, db / 40), w = 2 * 3.14159265f * f0 / 44100, c = cosf(w), s = sinf(w), q = 2 * sqrtf(a) * s * .70710678f, al = s / 1.8f, a0; f->on = db != 0;
    if (kind == 1) { a0 = 1 + al / a; f->b0 = (1 + al * a) / a0; f->b1 = f->a1 = -2 * c / a0; f->b2 = (1 - al * a) / a0; f->a2 = (1 - al / a) / a0; return; }
    if (kind == 2) c = -c;                                     // le plateau aigu est le miroir du grave
    a0 = (a + 1) + (a - 1) * c + q; f->b0 = a * ((a + 1) - (a - 1) * c + q) / a0; f->b1 = 2 * a * ((a - 1) - (a + 1) * c) / a0; f->b2 = a * ((a + 1) - (a - 1) * c - q) / a0;
    f->a1 = -2 * ((a - 1) + (a + 1) * c) / a0; f->a2 = ((a + 1) + (a - 1) * c - q) / a0;
    if (kind == 2) { f->b1 = -f->b1; f->a1 = -f->a1; }
}
int au_band(int p, int k) {
    static const signed char g[6][5] = {{0, 0, 0, 0, 0}, {6, 3, 0, 0, 0}, {5, 2, -1, 3, 4}, {-5, -1, 3, 3, 1}, {0, 0, 0, 3, 6}, {10, 5, 0, 0, 2}};
    return p == 6 ? cfg.band[k] : g[p][k];
}
void au_set_eq(int p) { p = (p % 7 + 7) % 7; cfg.eq = p; eq_want = p; __sync_synchronize(); eq_gen++; }   // le fil du son refait les filtres : l'ecran n'attend jamais
static void eq_calc(int p) {
    static const float fq[5] = {100, 250, 1000, 3500, 8000}; int m = 0;
    for (int k = 0; k < 5; k++) { int g = au_band(p, k); if (g > m) m = g; biquad(&F[k], k == 0 ? 0 : k == 4 ? 2 : 1, fq[k], g); }
    pre = powf(10, -m * .7f / 20);
}
static inline int sat(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static void eq_run(short *s, int n) {
    static int vu = -1; int g = eq_gen; if (g != vu) { vu = g; eq_calc(eq_want); }
    int any = 0; for (int k = 0; k < 5; k++) { any |= F[k].on; if (!F[k].on) memset(Z[k], 0, sizeof Z[k]); } if (!any) return;
    for (int c = 0; c < 2; c++) {
        float v[BLOCK]; for (int i = 0; i < n; i++) v[i] = s[i * 2 + c] * pre;
        for (int k = 0; k < 5; k++) if (F[k].on) {
            float b0 = F[k].b0, b1 = F[k].b1, b2 = F[k].b2, a1 = F[k].a1, a2 = F[k].a2, z0 = Z[k][c][0], z1 = Z[k][c][1];
            for (int i = 0; i < n; i++) { float x = v[i], y = b0 * x + z0; z0 = b1 * x - a1 * y + z1; z1 = b2 * x - a2 * y; v[i] = y; }
            Z[k][c][0] = fabsf(z0) < 1e-6f ? 0 : z0; Z[k][c][1] = fabsf(z1) < 1e-6f ? 0 : z1;
        }
        for (int i = 0; i < n; i++) s[i * 2 + c] = sat((int)v[i]);
    }
}

// ---------- volume route : remonte les passages faibles, couverts par le bruit de la voiture ----------
static void road_run(short *s, int n) {
    static float env, g = 1; if (!cfg.loud) { env = 0; g = 1; return; }
    for (int a = 0; a < n; a += 64) {
        int m = n - a < 64 ? n - a : 64, pk = 0; short *q = s + a * 2;
        for (int i = 0; i < m * 2; i++) { int v = q[i] < 0 ? -q[i] : q[i]; if (v > pk) pk = v; }
        float p = pk / 32768.0f; env = p > env ? p : env + (p - env) * .0015f;       // monte d'un coup, redescend en une seconde environ
        float t = g; if (env > .004f) { t = powf(.92f / env, .7f); if (t > 3.5f) t = 3.5f; if (t < 1) t = 1; if (t > .99f / env) t = .99f / env; if (t < 1) t = 1; }
        float st = t < g ? (t - g) / 8 : (t - g) / m;                                  // baisse en 8 echantillons
        for (int i = 0; i < m; i++) { g += st; if ((st < 0 && g < t) || (st > 0 && g > t)) g = t; q[i * 2] = sat(q[i * 2] * g); q[i * 2 + 1] = sat(q[i * 2 + 1] * g); }
        g = t;
    }
}

// ---------- file d'attente ----------
static unsigned int seed = 1;
static int rnd(int n) { seed = seed * 1103515245 + 12345; return (seed >> 16) % n; }
void au_reshuffle(void) {
    if (!order) return;
    int curt = au_index, a = 0, n = ntracks;
    if (queue_dir >= 0 && queue_dir < ndirs) { a = dirs[queue_dir].first; n = dirs[queue_dir].count; } else if (queue_dir == -2) n = nqlist;
    for (int i = 0; i < n; i++) order[i] = queue_dir == -2 ? qlist[i] : a + i;
    if (cfg.shuffle) for (int i = n - 1; i > 0; i--) { int j = rnd(i + 1), t = order[i]; order[i] = order[j]; order[j] = t; }
    norder = n; opos = 0;
    for (int i = 0; i < n; i++) if (order[i] == curt) { if (cfg.shuffle) { order[i] = order[0]; order[0] = curt; } else opos = i; break; }
}
void au_queue_dir(int d) { queue_dir = d; au_reshuffle(); }
void au_queue_list(const int *t, int n) { if (n > ntracks) n = ntracks; memcpy(qlist, t, n * sizeof *t); nqlist = n; queue_dir = n ? -2 : -1; au_reshuffle(); }
int au_qpos(int *n) { *n = norder; return opos; }

static void send_cmd(int c, int tr, int ms) { sceKernelWaitSema(cmd_sema, 1, 0); if (c == 2 && cmd == 1) { c = 1; tr = cmd_track; } cmd_track = tr; cmd_ms = ms; pend_ms = ms; pending = 1; cmd = c; sceKernelSignalSema(cmd_sema, 1); }
void au_play(int t, int ms) {
    if (t < 0 || t >= ntracks) return;
    if (queue_dir >= 0 && tracks[t].dir != queue_dir) queue_dir = tracks[t].dir;
    au_index = t; au_reshuffle(); au_paused = 0; send_cmd(1, t, ms);
}
// ---------- a suivre : passe avant la suite de la file, sans la deranger ----------
static volatile int suite[32], nsuite;
int au_suite(int t) { if (t < 0 || t >= ntracks || nsuite >= 32) return 0; for (int i = 0; i < nsuite; i++) if (suite[i] == t) return 0; suite[nsuite++] = t; return nsuite; }
int au_nsuite(int *out) { int n = nsuite; if (out) for (int i = 0; i < n; i++) out[i] = suite[i]; return n; }
void au_suite_vide(void) { nsuite = 0; }
static int suite_pop(void) { if (nsuite <= 0) return -1; int t = suite[0]; for (int i = 1; i < nsuite; i++) suite[i - 1] = suite[i]; nsuite--; return t; }
void au_next(int d) {
    if (!norder) return;
    if (d < 0 && au_pos() > 4000) { send_cmd(1, au_index >= 0 ? au_index : order[opos], 0); return; }
    int s = d > 0 ? suite_pop() : -1; if (s >= 0) { au_index = s; send_cmd(1, s, 0); return; }
    opos = (opos + d + norder) % norder; au_index = order[opos]; send_cmd(1, order[opos], 0);
}
void au_seek(int ms) { if (au_index >= 0) send_cmd(2, 0, ms < 0 ? 0 : ms); }
void au_toggle(void) { if (au_index < 0) { if (ntracks) { au_reshuffle(); au_play(order[0], 0); } } else au_paused = !au_paused; }
int au_pos(void) {
    if (pending) return pend_ms;
    int d = (int)(rd - start_wr);
    int ms = base_ms + (d > 0 ? (int)((long long)d * 1000 / 44100) : 0);
    return now.ms && ms > now.ms ? now.ms : ms;
}
void au_beep(int k) { if (cfg.beep) { beep_kind = k; beep_t = 0; } }

static void rpush(const short *s, int n) {
    while (running && !cmd && RING - (wr - rd) < (unsigned)n) sceKernelDelayThread(10000);
    if (cmd) return;
    for (int i = 0; i < n; i++) { unsigned int k = (wr + i) & (RING - 1); ring[k * 2] = s[i * 2]; ring[k * 2 + 1] = s[i * 2 + 1]; }
    __sync_synchronize(); wr += n;
}
// ---------- fondu : les dernieres secondes decodees attendent ici, pour se meler au debut du morceau suivant ----------
#define HMAX (6 * 44100 + 4800)
static short *hold; static int hr, hn, mixn, mixlen;         // debut, taille ; reste a meler, longueur du fondu
static void hdrain(int keep) {
    while (hn > 0 && running && !cmd) {
        int m = hn - keep; if (m <= 0) { if (wr - rd >= 22050) return; m = 1152; }   // la reserve se vide plutot que de laisser un trou
        if (m > 1152) m = 1152; if (m > hn) m = hn; if (m > HMAX - hr) m = HMAX - hr;
        rpush(hold + hr * 2, m); hr = (hr + m) % HMAX; hn -= m;
    }
}
static void push(const short *s, int n) {
    static short mx[2400 * 2];
    if (!hold) { rpush(s, n); return; }
    if (mixn > 0) {
        int m = n < mixn ? n : mixn;
        for (int i = 0; i < m; i++) { float f = (float)(mixlen - mixn + i) / mixlen * 1.5708f, a = sinf(f), b = cosf(f); const short *q = hold + (hr + i) % HMAX * 2;
            mx[i * 2] = sat(s[i * 2] * a + q[0] * b); mx[i * 2 + 1] = sat(s[i * 2 + 1] * a + q[1] * b); }
        rpush(mx, m); hr = (hr + m) % HMAX; hn -= m; mixn -= m; s += m * 2; n -= m;
    }
    for (int i = 0; i < n; i++) { int k = (hr + hn + i) % HMAX; hold[k * 2] = s[i * 2]; hold[k * 2 + 1] = s[i * 2 + 1]; }
    hn += n; hdrain(cfg.fondu * 44100);
}
static void fin(int last) {                                  // fin de piste : on retire le silence, puis on attend presque la fin du tampon
    if (mixn || last) { hdrain(0); mixn = 0; }
    while (hn > 0) { const short *q = hold + (hr + hn - 1) % HMAX * 2; if (abs(q[0]) > 40 || abs(q[1]) > 40) break; hn--; }
    while (running && !cmd && wr - rd > (cfg.fondu && !last ? 22050 : 4096)) sceKernelDelayThread(10000);
    mixlen = mixn = hn;
}

static void flush_ring(void) { flushreq = 1; for (int i = 0; flushreq && running && i < 100; i++) sceKernelDelayThread(2000); }

static int dec_thread(SceSize a, void *p) {
    static TrackInfo ti; static short rs[2400 * 2]; int loaded = 0, fails = 0; float frac = 0; short last[2] = {0, 0};
    while (running) {
        if (cmd) {
            sceKernelWaitSema(cmd_sema, 1, 0); int c = cmd, t = cmd_track, ms = cmd_ms; cmd = 0; sceKernelSignalSema(cmd_sema, 1);
            flush_ring(); hn = mixn = 0;
            if (c == 1) { loaded = dec_open(tracks[t].path, &ti) >= 0; if (loaded) { now = ti; au_gen++; fails = 0; } else { const char *f = strrchr(tracks[t].path, '/'); rapport("Morceau illisible, passe : %s", f ? f + 1 : tracks[t].path); if (ti.title[0] == 0) lib_name(tracks[t].path, now.title, 96); } }
            if (loaded && (ms || c == 2)) { if (ms > ti.ms - 500 && ti.ms > 500) ms = ti.ms - 500; dec_seek(&ti, ms); }
            start_wr = wr; base_ms = ms; frac = 0;
            if (!cmd) pending = 0;
            if (!loaded && ++fails < 20 && fails < norder) { opos = (opos + 1) % norder; au_index = order[opos]; send_cmd(1, order[opos], 0); }
            continue;
        }
        if (!loaded) { sceKernelDelayThread(20000); continue; }
        int n = dec_read(pcm);
        if (n <= 0) {                                  // fin de piste
            int stop = (!norder || (opos == norder - 1 && !cfg.repeat)) && !nsuite; fin(stop && cfg.repeat != 2);
            if (cmd) continue;
            if (cfg.repeat == 2) { dec_seek(&ti, 0); start_wr = wr; base_ms = 0; continue; }
            if (stop) { loaded = 0; au_paused = 1; au_index = norder ? order[0] : -1; opos = 0;
                if (au_index >= 0) send_cmd(1, au_index, 0); continue; }
            { int sv = suite_pop(); if (sv >= 0) au_index = sv; else { opos = (opos + 1) % norder; au_index = order[opos]; } }
            if (dec_open(tracks[au_index].path, &ti) >= 0) { now = ti; au_gen++; start_wr = wr; base_ms = 0; frac = 0; }
            else send_cmd(1, au_index, 0);
            continue;
        }
        if (ti.rate == 44100) push(pcm, n);
        else {                                         // reechantillonnage lineaire vers 44,1 kHz
            float step = ti.rate / 44100.0f; int k = 0;
            while (frac < n && running && !cmd) {
                int i = (int)frac; float f = frac - i; const short *q = pcm + i * 2, *o = i ? q - 2 : last;
                rs[k * 2] = o[0] + (q[0] - o[0]) * f; rs[k * 2 + 1] = o[1] + (q[1] - o[1]) * f; frac += step;
                if (++k == 2400) { push(rs, k); k = 0; }
            }
            frac -= n; last[0] = pcm[n * 2 - 2]; last[1] = pcm[n * 2 - 1];
            if (k) push(rs, k);
        }
    }
    dec_close();
    return 0;
}

// ---------- sons du lancement, synthetises ----------
static volatile int sfx_t[6];
void au_sfx(int k) { if (k) sfx_t[k] = 1; else for (int i = 0; i < 6; i++) sfx_t[i] = 0; }
#define HZ(f) ((unsigned)((f) * 97391.55f))
static void sfx_mix(short *o) {
    static unsigned ph[8], nz = 1; static float lp;
    static const float root[4] = {174.61f, 196.0f, 220.0f, 220.0f}; static const float arp[4] = {1, 1.2599f, 1.4983f, 2};
    for (int k = 1; k < 6; k++) {
        int t0 = sfx_t[k]; if (!t0) continue;
        for (int i = 0; i < BLOCK; i++) {
            float t = (t0 + i) / 44100.0f, l = 0, r = 0; nz = nz * 1664525 + 1013904223; float w = (int)nz / 2147483648.0f;
            if (k == 1) { if (t > .85f) { sfx_t[k] = 0; break; } lp += (w - lp) * .12f; l = r = lp * 5200 * (t < .1f ? t * 10 : 1); }             // la cassette glisse
            else if (k == 2) {                                                                                                              // clac, puis bip de l'afficheur
                if (t > .5f) { sfx_t[k] = 0; break; } float e = t < .09f ? 1 - t / .09f : 0; ph[0] += HZ(150 - t * 900); l = r = ((int)ph[0] >> 16) * e * .35f + w * 9000 * e * e * e;
                if (t > .16f && t < .40f) { ph[1] += HZ(t < .28f ? 1318.5f : 1760); l += ph[1] >> 31 ? 1900 : -1900; r = l; }
            } else if (k == 3) {                                                                                                            // petit moteur des phares
                if (t > .42f) { sfx_t[k] = 0; break; } ph[2] += HZ(150 + t * 420); float e = t < .34f ? 1 : 0; l = r = (((int)ph[2] >> 16) * .07f + w * 700) * e + (t > .36f ? w * 8000 * (.42f - t) * 16 : 0);
            } else if (k == 4) {                                                                                                            // jingle synthe : fa, sol, la
                if (t > 3.2f) { sfx_t[k] = 0; break; }
                int b = t / .75f; if (b > 3) b = 3; float f = root[b], g = t > 2.3f ? (3.2f - t) / .9f : 1, st = fmodf(t, .125f), bt = fmodf(t, .375f); int n = t / .125f;
                ph[3] += HZ(f / 2 * (n & 1 ? 2 : 1)); ph[4] += HZ(f * 1.003f); ph[5] += HZ(f * 1.4983f); ph[6] += HZ(f * 1.2599f * .997f); ph[7] += HZ(f * 2 * arp[n & 3]);
                float s = ((int)ph[3] >> 16) * .13f * (1 - st * 4), c = (((int)ph[4] >> 16) + ((int)ph[5] >> 16) + ((int)ph[6] >> 16)) * .045f, a = (ph[7] >> 31 ? 2600 : -2600) * (1 - st * 6);
                float d = bt < .08f ? sinf(bt * (520 - bt * 2600)) * 9000 * (1 - bt / .08f) : 0; if (n % 6 == 3) d += w * 5200 * (1 - st * 8);
                l = (s + c + d + a * (n & 1 ? 1 : .35f)) * g; r = (s + c + d + a * (n & 1 ? .35f : 1)) * g;
                if (t < .25f) { l += w * 6000 * (1 - t * 4); r += w * 6000 * (1 - t * 4); }                                                 // cymbale du flash
            } else {                                                                                                                        // coup de gaz, puis passage devant la camera
                if (t > 1.3f) { sfx_t[k] = 0; break; } float f = t < .45f ? 42 + t * 190 : 128 - (t - .45f) * 50, e = t < .6f ? .5f + t * .8f : (1.3f - t) / .7f;
                ph[0] += HZ(f); ph[1] += HZ(f * 1.507f); lp += (w - lp) * .2f; float m = (((int)ph[0] >> 16) * .16f + ((int)ph[1] >> 16) * .09f + lp * 9000 * t) * e, pan = t < .5f ? .5f : .5f - (t - .5f) * .55f;
                l = m * (1.5f - pan); r = m * (.5f + pan);
            }
            o[i * 2] = sat(o[i * 2] + (int)l); o[i * 2 + 1] = sat(o[i * 2 + 1] + (int)r);
        }
        if (sfx_t[k]) sfx_t[k] = t0 + BLOCK;
    }
}

// ---------- voix : phrases en ADPCM 4 bits a 22 kHz (voix.bin, fait par tools/voix.py), la musique baisse pendant ce temps ----------
static unsigned char *vox; static int vsize, vn; static volatile int vreq; volatile int au_speaking;
static void voice_load(void) {
    char p[300]; MFile f; snprintf(p, sizeof p, "%s/voix.bin", app_dir); if (mf_open(&f, p) < 0) return;
    int h[2]; if (f.size > 100 && f.size < 3000000 && (vox = malloc(f.size)) && mf_read(&f, vox, f.size) == f.size) { memcpy(h, vox, 8); vsize = f.size; vn = h[0] == 0x31584f56 && h[1] > 0 && h[1] < 200 && 12 + h[1] * 4 <= vsize ? h[1] : 0; }
    mf_close(&f); if (!vn) return; int *o = (int *)(vox + 8); for (int i = 0; i < vn; i++) if (o[i] < 12 + vn * 4 || o[i + 1] < o[i] || o[i + 1] > vsize) { vn = 0; break; }
}
int au_say(int a, int b) { if (!cfg.beep || !cfg.voix || a >= vn || b >= vn) return 0; au_speaking = 1; vreq = 1 | (a + 1) << 8 | (b + 1) << 16; return 1; }
static void voice_mix(short *o) {
    static const short step[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
        1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
    static const signed char adj[8] = {-1, -1, -1, -1, 2, 4, 6, 8}; static int at, end, next = -1, pr, ix, half, wait; static float duck = 1;
    if (vreq) { int q = vreq; vreq = 0; next = (q >> 16 & 255) - 1; int c = (q >> 8 & 255) - 1, *of = (int *)(vox + 8); at = of[c]; end = of[c + 1]; pr = ix = half = 0; wait = 5; }
    int on = at < end || next >= 0; float tgt = on ? .3f : 1, d0 = duck; au_speaking = on || vreq;
    if (on || duck < .999f) { duck += (tgt - duck) * .3f; for (int i = 0; i < BLOCK; i++) { float g = d0 + (duck - d0) * i / BLOCK; o[i * 2] *= g; o[i * 2 + 1] *= g; } } else duck = 1;
    if (!on || (wait && wait--)) return;                      // le temps que la musique baisse
    static const short gain[5] = {90, 154, 256, 384, 560}; int g = gain[cfg.voixvol >= 0 && cfg.voixvol < 5 ? cfg.voixvol : 2];   // volume de la voix, 256 = tel quel
    for (int i = 0; i < BLOCK; i += 2) {
        if (at >= end) { if (next < 0) break; int *of = (int *)(vox + 8); at = of[next]; end = of[next + 1]; next = -1; pr = ix = half = 0; }
        int n = half ? vox[at] >> 4 : vox[at] & 15; if (half) at++; half ^= 1;
        int s = step[ix], d = s >> 3, old = pr; if (n & 4) d += s; if (n & 2) d += s >> 1; if (n & 1) d += s >> 2;
        pr = sat(n & 8 ? pr - d : pr + d); ix += adj[n & 7]; ix = ix < 0 ? 0 : ix > 88 ? 88 : ix; int m = (old + pr) / 2 * g >> 8, q = pr * g >> 8;
        o[i * 2] = sat(o[i * 2] + m); o[i * 2 + 1] = sat(o[i * 2 + 1] + m); o[i * 2 + 2] = sat(o[i * 2 + 2] + q); o[i * 2 + 3] = sat(o[i * 2 + 3] + q);
    }
}

static int out_thread(SceSize a, void *p) {
    static short __attribute__((aligned(64))) blk[2][BLOCK * 2]; int b = 0; float gain = 0;
    int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, BLOCK, PSP_AUDIO_FORMAT_STEREO);
    while (running) {
        short *o = blk[b ^= 1];
        if (flushreq) { rd = wr; flushreq = 0; gain = 0; }
        unsigned int have = wr - rd; int n = 0;
        if (gain > 0 || !au_paused) n = have < BLOCK ? have : BLOCK;
        float tgt = au_paused ? 0 : 1, st = (tgt - gain) / BLOCK;
        for (int i = 0; i < n; i++) { unsigned int k = (rd + i) & (RING - 1); o[i * 2] = ring[k * 2]; o[i * 2 + 1] = ring[k * 2 + 1]; }
        eq_run(o, n); road_run(o, n);                       // apres le tampon : un reglage s'entend tout de suite
        for (int i = 0; i < n; i++) { gain += st; o[i * 2] *= gain; o[i * 2 + 1] *= gain; }
        if (n < BLOCK) memset(o + n * 2, 0, (BLOCK - n) * 4);
        gain = tgt; rd += n;
        memcpy(au_vis, o, sizeof au_vis);
        voice_mix(o); sfx_mix(o);
        if (beep_kind) {
            int k = beep_kind, len = k == 2 ? 16000 : 9000; static const short fq[5][2] = {{0, 0}, {1047, 1047}, {1760, 1760}, {1320, 880}, {880, 1320}};
            for (int i = 0; i < BLOCK && beep_t < len; i++, beep_t++) {
                int f = fq[k][beep_t >= 4500], on = k > 2 || (beep_t / 2700) % 2 == 0;
                int v = on ? ((beep_t * f / 22050) & 1 ? 5200 : -5200) : 0;       // onde carree 8 bits
                o[i * 2] = sat(o[i * 2] * 6 / 10 + v); o[i * 2 + 1] = sat(o[i * 2 + 1] * 6 / 10 + v);
            }
            if (beep_t >= len) beep_kind = 0;
        }
        sceAudioOutputPannedBlocking(ch, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, o);
    }
    sceAudioChRelease(ch);
    return 0;
}

void au_init(void) {
    SceUInt64 t; sceRtcGetCurrentTick(&t); seed = (unsigned)t | 1;
    order = malloc((ntracks + 1) * sizeof(int)); qlist = malloc((ntracks + 1) * sizeof(int)); hold = malloc(HMAX * 4); voice_load(); au_set_eq(cfg.eq); au_reshuffle();
    running = 1; cmd_sema = sceKernelCreateSema("cmd", 0, 1, 1, 0);
    th_out = sceKernelCreateThread("son", out_thread, 0x10, 0x4000, PSP_THREAD_ATTR_USER, 0);
    th_dec = sceKernelCreateThread("decodeur", dec_thread, 0x18, 0x18000, PSP_THREAD_ATTR_USER, 0);
    sceKernelStartThread(th_out, 0, 0); sceKernelStartThread(th_dec, 0, 0);
}
void au_shutdown(void) { running = 0; SceUInt to = 1000000; sceKernelWaitThreadEnd(th_out, &to); to = 1000000; sceKernelWaitThreadEnd(th_dec, &to); }
