// Calcul d'itineraire (A*) et guidage.
#include <pspkernel.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include "app.h"

#define NAME(e) ((e).name & 0xffffff)
#define RB(e) ((e).name >> 31)
volatile int rt_state; RPoint *rt_pts; int rt_n; Maneuver *rt_mv; int rt_nmv;
float rt_done, rt_total, rt_secs; int rt_seg; char rt_dest[48]; int rt_dx, rt_dy;
static RPoint *np; static int nn; static Maneuver *nm; static int nnm; static float ntot, nsec; static int *nnode, *rt_node, npris;   // carrefour de chaque point du trajet, -1 aux bouts
unsigned int rt_ev[128][2]; int rt_nev, rt_pris;                       // detour : troncons a eviter, dans le sens du trajet d'alors
static volatile int ready; static SceUID sema; static int sx, sy, ex, ey, shdg; static float offt;
static volatile int cancel; volatile int rt_redo; static int mode;       // mode : 0 rapide, 1 court, 2 sans autoroute, 3 sans peage

typedef struct { unsigned int f, n; } H; static H *heap; static int hn, hcap;
static int hpush(unsigned int f, unsigned int n) {
    if (hn == hcap) { H *q = realloc(heap, (hcap + 16384) * sizeof *q); if (!q) return -1; heap = q; hcap += 16384; }
    int i = hn++; while (i && heap[(i - 1) / 2].f > f) { heap[i] = heap[(i - 1) / 2]; i = (i - 1) / 2; } heap[i].f = f; heap[i].n = n; return 0;
}
static H hpop(void) {
    H r = heap[0], l = heap[--hn]; int i = 0;
    for (;;) { int c = i * 2 + 1; if (c >= hn) break; if (c + 1 < hn && heap[c + 1].f < heap[c].f) c++; if (heap[c].f >= l.f) break; heap[i] = heap[c]; i = c; }
    heap[i] = l; return r;
}

static int nearest(int x, int y, int hd, int *u, int *e, float *t) {   // troncon le plus proche, de preference dans le sens de la marche (hd < 0 : inconnu)
    float hx = sinf(hd / 57.29578f), hy = -cosf(hd / 57.29578f), pen = 15 / (float)world_mpu(y); pen *= pen; float best = 1e30f; *u = -1; int win = 8000;
    for (int pass = 0; pass < 2 && *u < 0; pass++, win = 400000) for (int i = 0; i < map_nnodes; i++) {
        int dx = map_nodes[i].x - x, dy = map_nodes[i].y - y; if (abs(dx) > win || abs(dy) > win) continue;
        for (unsigned int k = map_first[i]; k < map_first[i + 1]; k++) {
            Node *b = &map_nodes[map_edges[k].to]; float bx = b->x - map_nodes[i].x, by = b->y - map_nodes[i].y, q = (-dx * bx - dy * by) / (bx * bx + by * by + .01f);
            q = q < 0 ? 0 : q > 1 ? 1 : q; float fx = dx + bx * q, fy = dy + by * q, d = fx * fx + fy * fy; if (hd >= 0 && bx * hx + by * hy < 0) d += pen; if (d < best) { best = d; *u = i; *e = k; *t = q; }
        }
    }
    return *u >= 0;
}
static int find_edge(int a, int b) { int r = -1; for (unsigned int k = map_first[a]; k < map_first[a + 1]; k++) if ((int)map_edges[k].to == b && (r < 0 || map_edges[k].t < map_edges[r].t)) r = k; return r; }

static float brg(const RPoint *a, const RPoint *b) { return atan2f(b->x - a->x, a->y - b->y) * 57.29578f; }
static int branches(int n, int from, int to) {                     // sorties possibles hors trajet
    int c = 0; for (unsigned int k = map_first[n]; k < map_first[n + 1]; k++) if ((int)map_edges[k].to != from && (int)map_edges[k].to != to) c++; return c;
}

// Un etat = un carrefour. Quand un virage y est interdit, l'arrivee concernee a son propre etat : nnodes + rang dans map_bans.
static int ban_at(unsigned int via, unsigned int from) {
    int a = 0, b = map_nbans; while (a < b) { int m = (a + b) / 2; if (map_bans[m].via < via || (map_bans[m].via == via && map_bans[m].from < from)) a = m + 1; else b = m; }
    return a < map_nbans && map_bans[a].via == via && map_bans[a].from == from ? a : -1;
}
static int state(int v, int from) { int k = map_nbans ? ban_at(v, from) : -1; return k < 0 ? v : map_nnodes + k; }
static int nodeof(int s) { return s < map_nnodes ? s : (int)map_bans[s - map_nnodes].via; }
static int banned(int s, int to) {
    if (s < map_nnodes) return 0; int k = s - map_nnodes; unsigned int v = map_bans[k].via, f = map_bans[k].from;
    for (; k < map_nbans && map_bans[k].via == v && map_bans[k].from == f; k++) if ((int)map_bans[k].to == to) return 1;
    return 0;
}
static int evite(unsigned int a, unsigned int b) { for (int i = 0; i < rt_nev; i++) if (rt_ev[i][0] == a && rt_ev[i][1] == b) return 1; return 0; }
static unsigned int cost(int u, int e) {                           // jamais moins que l'estimation HEUR
    const Edge *q = &map_edges[e]; unsigned int c = mode == 1 ? q->len * .072f + 1 : (mode == 2 && E_CLS(*q) == 11) || (mode == 3 && E_PEAGE(*q)) ? q->t * 8u : q->t;
    return rt_nev && evite(u, q->to) ? c * 5 : c;                  // detour : une route a eviter compte cinq fois sa duree
}
static int panneau(const char *n) { return !strncmp(n, "Sortie ", 7) || !strncmp(n, "Dir. ", 5); }   // bretelle : on l'annonce meme si elle s'ecarte a peine

static int solve(void) {
    int su, se, du, de, n = map_nnodes, ns = n + map_nbans, direct; float st, dt, secs = 0; if (!nearest(sx, sy, shdg, &su, &se, &st) || !nearest(ex, ey, -1, &du, &de, &dt)) return -1;
    unsigned int *g = malloc(ns * 4), *pr = malloc(ns * 4); int ok = -1, goal = -1, dv = map_edges[de].to, sv = map_edges[se].to, cnt = 0; int *path = 0;
    if (!g || !pr) goto out;
    memset(g, 0xff, ns * 4); memset(pr, 0xff, ns * 4); hn = 0;
    float hk = mode == 1 ? world_mpu(sy) * .72f * .98f : world_mpu(sy) / (130 / 3.6f) * 10 * .98f;             // 1/10 s par unite a 130 km/h, ou en distance
#define HEUR(i) ((unsigned int)(sqrtf((float)(map_nodes[i].x - ex) * (map_nodes[i].x - ex) + (float)(map_nodes[i].y - ey) * (map_nodes[i].y - ey)) * hk))
    int back = find_edge(sv, su), rev = find_edge(dv, du), q = state(sv, su); direct = su == du && sv == dv && dt >= st;   // deja dans la bonne rue
    g[q] = cost(su, se) * (1 - st); hpush(g[q] + HEUR(sv), q);
    if (back >= 0) { q = state(su, sv); g[q] = cost(sv, back) * st + (shdg >= 0 ? 300 : 0); hpush(g[q] + HEUR(su), q); }   // demi-tour : compte 30 s
    while (!direct && hn && !cancel) {
        H h = hpop(); int s = h.n, u = nodeof(s); if (h.f > g[s] + HEUR(u) + 1) continue;
        if ((u == du && !banned(s, dv)) || (u == dv && rev >= 0 && !banned(s, du))) { goal = s; break; }
        for (unsigned int k = map_first[u]; k < map_first[u + 1]; k++) {
            unsigned int v = map_edges[k].to, c = g[s] + cost(u, k); if (banned(s, v)) continue;
            int w = state(v, u); if (c < g[w]) { g[w] = c; pr[w] = s; if (hpush(c + HEUR(v), w) < 0) goto out; }
        }
    }
    if (goal < 0 && !direct) goto out;
    for (int i = goal; i != -1; i = pr[i]) cnt++;
    path = malloc((cnt + 1) * sizeof(int)); np = malloc((cnt + 2) * sizeof(RPoint)); nm = malloc((cnt + 2) * sizeof(Maneuver)); nnode = malloc((cnt + 2) * sizeof(int)); if (!path || !np || !nm || !nnode) goto out;
    for (int i = goal, k = cnt; i != -1; i = pr[i]) path[--k] = nodeof(i);
    if (direct) secs = map_edges[se].t * (dt - st);
    else secs = (path[0] == sv ? map_edges[se].t * (1 - st) : map_edges[back].t * st) + (path[cnt - 1] == du ? map_edges[de].t * dt : map_edges[rev].t * (1 - dt));
    Node *a = &map_nodes[su], *b = &map_nodes[sv]; nn = 0; memset(np, 0, (cnt + 2) * sizeof *np); npris = 0;
    np[0].x = a->x + (b->x - a->x) * st; np[0].y = a->y + (b->y - a->y) * st; np[0].d = 0; np[0].kmh = 30; nnode[0] = cnt && path[0] == su ? sv : su; nn = 1;
    for (int i = 0; i < cnt; i++) { np[nn].x = map_nodes[path[i]].x; np[nn].y = map_nodes[path[i]].y; np[nn].d = np[nn - 1].d + dist_m(np[nn - 1].x, np[nn - 1].y, np[nn].x, np[nn].y);
        int e = i ? find_edge(path[i - 1], path[i]) : path[0] == sv ? se : back; if (i && e >= 0) secs += map_edges[e].t; np[nn].kmh = i && e >= 0 && map_edges[e].t ? map_edges[e].len * 3.6f / map_edges[e].t : 40;
        if (e >= 0) { np[nn].cls = E_CLS(map_edges[e]); np[nn].peage = E_PEAGE(map_edges[e]); } nnode[nn] = path[i]; if (i && rt_nev && evite(nnode[nn - 1], path[i])) npris++; nn++; }
    a = &map_nodes[du]; b = &map_nodes[dv]; np[nn].x = a->x + (b->x - a->x) * dt; np[nn].y = a->y + (b->y - a->y) * dt; np[nn].kmh = 30; np[nn].cls = E_CLS(map_edges[de]); np[nn].peage = E_PEAGE(map_edges[de]); nnode[nn] = -1;
    np[nn].d = np[nn - 1].d + dist_m(np[nn - 1].x, np[nn - 1].y, np[nn].x, np[nn].y); nn++;
    ntot = np[nn - 1].d; nsec = secs / 10; nnm = 0;
    if (shdg >= 0 && cnt && path[0] == su) { nm[0].pt = 0; nm[0].type = MV_UTURN; nm[0].left = 1; nm[0].exit = 0; nm[0].cls = 0; nm[0].name = ""; nnm = 1; }
    for (int i = 0; i + 1 < cnt; i++) {                             // i = noeud, point i+1 ; au premier carrefour, on arrive par le troncon de depart
        int fr = i ? path[i - 1] : path[0] == sv ? su : sv, in = i ? find_edge(path[i - 1], path[i]) : path[0] == sv ? se : back, ou = find_edge(path[i], path[i + 1]); if (in < 0 || ou < 0) continue;
        Maneuver *m = &nm[nnm]; m->pt = i + 1; m->exit = 0; m->cls = E_CLS(map_edges[ou]); m->name = NAME(map_edges[ou]) ? map_names + NAME(map_edges[ou]) : "";
        int p = i, q = i + 2; while (p > 0 && np[i + 1].d - np[p].d < 18) p--; while (q < nn - 1 && np[q].d - np[i + 1].d < 18) q++;
        if (RB(map_edges[ou]) && !RB(map_edges[in])) {
            int j = i + 1, ex_ = 0;
            for (; j < cnt - 1; j++) {
                int e = find_edge(path[j], path[j + 1]), leave = e >= 0 && !RB(map_edges[e]);
                for (unsigned int k = map_first[path[j]]; k < map_first[path[j] + 1]; k++) if (!RB(map_edges[k])) { ex_++; break; }
                if (leave) { m->name = NAME(map_edges[e]) ? map_names + NAME(map_edges[e]) : ""; break; }
            }
            m->type = MV_ROUND; m->left = 0; m->exit = ex_ ? ex_ : 1; nnm++; i = j; continue;
        }
        if (!branches(path[i], fr, path[i + 1])) continue;
        RPoint f = {map_nodes[fr].x, map_nodes[fr].y};                // voiture tout pres du carrefour : le sens du troncon de depart
        float an = brg(&np[i + 1], &np[q]) - (i || np[1].d > 8 ? brg(&np[p], &np[i + 1]) : brg(&f, &np[1])); while (an > 180) an -= 360; while (an < -180) an += 360;
        float ab = fabsf(an); int same = NAME(map_edges[in]) == NAME(map_edges[ou]), sortie = !same && panneau(m->name);
        if (!sortie && (ab < 28 || (same && ab < 55))) continue;
        m->left = an < 0; m->type = ab < 55 ? MV_SLIGHT : ab < 120 ? MV_TURN : ab < 160 ? MV_SHARP : MV_UTURN; nnm++;
    }
    nm[nnm].pt = nn - 1; nm[nnm].type = MV_ARRIVE; nm[nnm].left = 0; nm[nnm].exit = 0; nm[nnm].cls = 0; nm[nnm].name = rt_dest;
    {   float bx = np[nn - 1].x - np[nn - 2].x, by = np[nn - 1].y - np[nn - 2].y, l = sqrtf(bx * bx + by * by), c = l > 0 ? (bx * (ey - np[nn - 1].y) - by * (ex - np[nn - 1].x)) / l : 0;
        if (fabsf(c) * world_mpu(ey) > 6) { nm[nnm].exit = 1; nm[nnm].left = c < 0; } }      // la destination est d'un cote de la rue
    nnm++;
    ok = 0;
out:
    free(g); free(pr); free(path); free(heap); heap = 0; hcap = hn = 0;
    if (ok < 0) { free(np); free(nm); free(nnode); np = 0; nm = 0; nnode = 0; }
    return ok;
}
static int worker(SceSize a, void *p) { for (;;) { sceKernelWaitSema(sema, 1, 0); ready = solve() == 0 ? 1 : 2; } return 0; }

void rt_init(void) {
    sema = sceKernelCreateSema("route", 0, 0, 1, 0);
    SceUID t = sceKernelCreateThread("itineraire", worker, 0x30, 0x8000, PSP_THREAD_ATTR_USER, 0); sceKernelStartThread(t, 0, 0);
}
void rt_go(int x, int y, const char *name) {
    if (rt_state == RT_BUSY) rt_stop();                        // nouvelle destination pendant un calcul
    if (name != rt_dest) snprintf(rt_dest, sizeof rt_dest, "%s", name);
    rt_dx = x; rt_dy = y; offt = 0;
    if (!map_nnodes || !car_ok) { rt_state = RT_FAIL; return; }
    sx = car_x; sy = car_y; shdg = car_kmh > 8 ? (int)car_hdg : -1; ex = x; ey = y; ready = 0; cancel = 0; mode = cfg.route; rt_state = RT_BUSY; sceKernelSignalSema(sema, 1);
}
void rt_stop(void) {
    if (rt_state == RT_BUSY) { cancel = 1; while (!ready) sceKernelDelayThread(5000); if (ready == 1) { free(np); free(nm); free(nnode); np = 0; nm = 0; nnode = 0; } ready = 0; }
    free(rt_pts); free(rt_mv); free(rt_node); rt_pts = 0; rt_mv = 0; rt_node = 0; rt_n = rt_nmv = 0; rt_state = RT_NONE;
}

static float scan(int a, int b, int *bs, float *bd) {
    float best = 1e30f; if (a < 0) a = 0; if (b > rt_n - 1) b = rt_n - 1;
    for (int i = a; i < b; i++) {
        float ax = rt_pts[i].x, ay = rt_pts[i].y, bx = rt_pts[i + 1].x - rt_pts[i].x, by = rt_pts[i + 1].y - rt_pts[i].y, px = car_x - rt_pts[i].x, py = car_y - rt_pts[i].y;
        (void)ax; (void)ay; float t = (px * bx + py * by) / (bx * bx + by * by + .01f); t = t < 0 ? 0 : t > 1 ? 1 : t;
        float dx = px - bx * t, dy = py - by * t, d = dx * dx + dy * dy; if (d < best) { best = d; *bs = i; *bd = rt_pts[i].d + (rt_pts[i + 1].d - rt_pts[i].d) * t; }
    }
    return sqrtf(best) * (float)world_mpu(car_y);
}
void rt_update(void) {
    if (rt_state == RT_BUSY && ready) {
        if (ready == 1) { free(rt_pts); free(rt_mv); free(rt_node); rt_pts = np; rt_mv = nm; rt_node = nnode; rt_n = nn; rt_nmv = nnm; rt_total = ntot; rt_secs = nsec; rt_pris = npris; np = 0; nm = 0; nnode = 0; rt_done = 0; rt_seg = 0; rt_state = RT_OK; }
        else { free(rt_pts); free(rt_mv); free(rt_node); rt_pts = 0; rt_mv = 0; rt_node = 0; rt_n = rt_nmv = 0; rt_state = RT_FAIL; }
        ready = 0; offt = 0;
    }
    if (rt_state != RT_OK) return;
    if (cfg.gps != 2) {
        int s = rt_seg; float d = rt_done, off = scan(rt_seg - 3, rt_seg + 60, &s, &d);
        if (off > 45) off = scan(0, rt_n, &s, &d);
        if (off < 60) { rt_seg = s; rt_done = d; offt = 0; }
        else if (car_kmh > 5 && (offt += 1 / 10.0f) > 5) { rt_redo++; rt_go(rt_dx, rt_dy, rt_dest); return; }  // sorti du trajet : recalcul
    }
    if (rt_total - rt_done < 25) rt_state = RT_ARRIVED;
}
int rt_detour(float m) {                                           // les troncons du trajet apres le prochain carrefour, sur m metres (au moins un)
    if (rt_state != RT_OK || !rt_node) return 0; int n0 = rt_nev;
    for (int i = rt_seg + 1; i + 1 < rt_n && (i == rt_seg + 1 || rt_pts[i].d < rt_done + m); i++) {
        int a = rt_node[i], b = rt_node[i + 1]; if (a < 0 || b < 0 || evite(a, b)) continue;
        if (rt_nev == 128) { memmove(rt_ev, rt_ev[1], sizeof rt_ev - sizeof rt_ev[0]); rt_nev--; }    // les plus anciens s'en vont
        rt_ev[rt_nev][0] = a; rt_ev[rt_nev][1] = b; rt_nev++;
    }
    if (rt_nev == n0) return 0;
    rt_go(rt_dx, rt_dy, rt_dest); return 1;
}
void rt_oublie(void) { rt_nev = rt_pris = 0; }
int rt_next(float *dist) { for (int i = 0; i < rt_nmv; i++) { float d = rt_pts[rt_mv[i].pt].d - rt_done; if (d > -4) { *dist = d < 0 ? 0 : d; return i; } } return -1; }
