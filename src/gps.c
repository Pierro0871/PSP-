// Recepteur Sony PSP-290 (USB) + mode demonstration.
#include <pspkernel.h>
#include <pspusb.h>
#include <pspusbacc.h>
#include <pspusbgps.h>
#include <psputility.h>
#include <math.h>
#include <stdlib.h>
#include "app.h"

Gps gps;
int car_x, car_y, car_ok; float car_hdg, car_kmh, trip_km, max_kmh, trip_s;
static int sn = -1, sp = -1, se = -1; static float sd;       // etat de la demonstration
static volatile int run; static SceUID th = -1;

static int fail(const char *w, int e) { gps.errwhere = w; gps.err = e; gps.state = GPS_ERROR; rapport("GPS : echec a l'etape %s (code %08X)", w, e); return -1; }

const char *const gps_etape[NETAPE] = {"MODULE USBACC", "MODULE USBGPS", "PILOTE BUS", "PILOTE ACC", "PILOTE GPS", "OUVERTURE GPS", "ACTIVATION USB"}; Diag diag;
int gps_mode(void) { return diag_on ? 1 : cfg.gps; }
int etape_ok(int i) { return diag.code[i] >= 0 || (i < 2 && diag.code[i] == (int)0x80111102); }                       // deja charge : tres bien
static int etape(int i, int r) { diag.code[i] = r; diag.fait = i + 1; return etape_ok(i) ? 0 : fail(gps_etape[i], r); }
static int bring_up(void) {
    gps.state = GPS_INIT; diag.fait = 0; diag.essais++;
    if (etape(0, sceUtilityLoadUsbModule(PSP_USB_MODULE_ACC)) || etape(1, sceUtilityLoadUsbModule(PSP_USB_MODULE_GPS)) || etape(2, sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, 0))
        || etape(3, sceUsbStart("USBAccBaseDriver", 0, 0)) || etape(4, sceUsbStart(PSP_USBGPS_DRIVERNAME, 0, 0)) || etape(5, sceUsbGpsOpen())) return -1;
    sceUsbGpsSetInitDataLocation(PSP_USBGPS_INIT_DATA_LOCATION_MS0);   // redemarrage a chaud plus rapide
    return etape(6, sceUsbActivate(PSP_USBGPS_PID));
}
static void bring_down(int save) {
    if (save) sceUsbGpsSaveInitData();
    sceUsbGpsClose(); sceUsbDeactivate(PSP_USBGPS_PID);
    sceUsbStop(PSP_USBGPS_DRIVERNAME, 0, 0); sceUsbStop("USBAccBaseDriver", 0, 0); sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, 0);
    sceUtilityUnloadUsbModule(PSP_USB_MODULE_GPS); sceUtilityUnloadUsbModule(PSP_USB_MODULE_ACC);
}

static int gps_thread(SceSize a, void *arg) {
    static SceUsbGpsPositionData p; static SceUsbGpsSatelliteData s; int last = -1, hadfix = 0, ok = bring_up() == 0;
    while (run) {
        if (!ok) { for (int i = 0; i < 50 && run; i++) sceKernelDelayThread(100000);   // nouvel essai toutes les 5 s
            if (run) { bring_down(0); ok = bring_up() == 0; } continue; }
        u32 st = 0; int us = sceUsbGetState();
        if (us & PSP_USB_ACTIVATED) sceUsbGpsGetState(&st);
        diag.usb = us; diag.etat = st;
        if (st != PSP_USBGPS_STATE_WORKING) gps.state = st == PSP_USBGPS_STATE_BUSY ? GPS_INIT : GPS_NODEV;
        else {
            memset(&p, 0, sizeof p); memset(&s, 0, sizeof s);
            int r = sceUsbGpsGetData(&p, &s); diag.lect = r;
            if (r >= 0) {
                int n = s.num_sv_view > 32 ? 32 : s.num_sv_view, used = 0;
                for (int i = 0; i < n; i++) { gps.sat[i].id = s.sv_view[i].id; gps.sat[i].elev = s.sv_view[i].elev; gps.sat[i].az = s.sv_view[i].azimuth;
                    gps.sat[i].snr = s.sv_view[i].snr; gps.sat[i].used = s.sv_view[i].used; used += s.sv_view[i].used != 0; if (s.sv_view[i].snr > diag.snrmax) diag.snrmax = s.sv_view[i].snr; }
                gps.nsat = n; gps.nused = used; if (n > diag.satmax) diag.satmax = n; gps.hdop = p.hdop;
                int sec = p.datetime.hour * 3600 + p.datetime.minute * 60 + p.datetime.second;
                gps.hh = p.datetime.hour; gps.mm = p.datetime.minute; gps.ss = p.datetime.second; gps.an = p.datetime.year; gps.mois = p.datetime.month; gps.jour = p.datetime.day;
                if (p.quality && p.mode && (p.latitude != 0 || p.longitude != 0)) {
                    hadfix = 1; gps.lat = p.latitude; gps.lon = p.longitude; gps.speed = p.speed; gps.course = p.course; gps.alt = p.altitude;
                    if (sec != last) { last = sec; __sync_synchronize(); gps.stamp++; }
                    gps.state = GPS_FIX;
                } else gps.state = GPS_SEARCH;
            }
        }
        sceKernelDelayThread(200000);
    }
    bring_down(hadfix);
    return 0;
}

void gps_start(void) {
    if (th >= 0) gps_stop();
    memset(&gps, 0, sizeof gps); memset(&diag, 0, sizeof diag); car_ok = 0; sn = se = -1;
    if (gps_mode() == 2) { gps.state = GPS_FIX; gps.nsat = gps.nused = 8; for (int i = 0; i < 8; i++) { gps.sat[i].id = i * 3 + 2; gps.sat[i].snr = 30 + i * 37 % 17; gps.sat[i].used = 1; } }
    if (gps_mode() != 1) return;
    run = 1;
    th = sceKernelCreateThread("gps", gps_thread, 0x1c, 0x4000, PSP_THREAD_ATTR_USER, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);
}
void gps_stop(void) {
    if (th < 0) return;
    run = 0; SceUInt to = 3000000; sceKernelWaitThreadEnd(th, &to); sceKernelTerminateDeleteThread(th); th = -1; gps.state = GPS_OFF;
}

static float angdiff(float a, float b) { float d = fmodf(a - b, 360); return d > 180 ? d - 360 : d < -180 ? d + 360 : d; }
static float bearing(int x0, int y0, int x1, int y1) { float a = atan2f(x1 - x0, y0 - y1) * 57.29578f; return a < 0 ? a + 360 : a; }

// ---------- demonstration : suit l'itineraire, sinon se promene sur le reseau ----------
static void sim(float dt) {
    static float v; float tgt = 50;
    if (ui_apercu) v = 0;                                        // apercu du trajet : la voiture attend le depart
    else if (rt_state == RT_OK && rt_n > 1) {
        int i = rt_seg < rt_n - 2 ? rt_seg : rt_n - 2; tgt = rt_pts[i + 1].kmh;
        float dist; int m = rt_next(&dist); if (m >= 0 && dist < 60 && rt_mv[m].type != MV_STRAIGHT && tgt > 28) tgt = 28;
        v += (tgt - v) * dt * .8f; float d = rt_done + v / 3.6f * dt; if (d < .01f) d = .01f;
        while (i < rt_n - 2 && rt_pts[i + 1].d < d) i++;
        float l = rt_pts[i + 1].d - rt_pts[i].d, f = l > 0 ? (d - rt_pts[i].d) / l : 1; if (f > 1) f = 1; if (f < 0) f = 0;
        car_x = rt_pts[i].x + (rt_pts[i + 1].x - rt_pts[i].x) * f; car_y = rt_pts[i].y + (rt_pts[i + 1].y - rt_pts[i].y) * f;
        rt_done = d; rt_seg = i; gps.course = bearing(rt_pts[i].x, rt_pts[i].y, rt_pts[i + 1].x, rt_pts[i + 1].y); sn = -1;
    } else if (map_nnodes && rt_state != RT_ARRIVED) {
        if (sn < 0 || sn >= map_nnodes) {
            float bd = 1e18f; sn = 0; int x = car_ok ? car_x : map_cx, y = car_ok ? car_y : map_cy;
            for (int i = 0; i < map_nnodes; i++) { float dx = map_nodes[i].x - x, dy = map_nodes[i].y - y, d = dx * dx + dy * dy;
                if (d < bd && map_first[i + 1] > map_first[i]) { bd = d; sn = i; } }
            sp = -1; se = -1; sd = 0;
        }
        for (int guard = 0; guard < 20; guard++) {
            if (se < 0) {                                        // choisit la rue la plus droite
                float best = 999; int hd = gps.course;
                for (unsigned int e = map_first[sn]; e < map_first[sn + 1]; e++) {
                    Node *a = &map_nodes[sn], *b = &map_nodes[map_edges[e].to];
                    float q = fabsf(angdiff(bearing(a->x, a->y, b->x, b->y), hd)) + ((int)map_edges[e].to == sp ? 400 : 0) + rand() % 70;
                    if (q < best) { best = q; se = e; }
                }
                if (se < 0) { sn = -1; return; }
            }
            float l = map_edges[se].len / 10.0f; tgt = map_edges[se].t ? l / map_edges[se].t * 36 : 50; if (guard == 0) { v += (tgt - v) * dt * .8f; sd += v / 3.6f * dt; }
            if (sd < l) break;
            sd -= l; sp = sn; sn = map_edges[se].to; se = -1;
        }
        if (se >= 0) { Node *a = &map_nodes[sn], *b = &map_nodes[map_edges[se].to]; float f = sd / (map_edges[se].len / 10.0f + .01f); if (f > 1) f = 1;
            car_x = a->x + (b->x - a->x) * f; car_y = a->y + (b->y - a->y) * f; gps.course = bearing(a->x, a->y, b->x, b->y); }
    } else v = 0;
    gps.speed = v; car_ok = 1; gps.alt = 42; gps.hdop = .9f; world_to_ll(car_x, car_y, &gps.lat, &gps.lon);
}

void gps_tick(float dt) {
    static unsigned int seen; static int tx, ty; static float age;
    if (gps_mode() == 2) sim(dt);
    else if (gps.state == GPS_FIX) {
        if (gps.stamp != seen) { seen = gps.stamp; ll_to_world(gps.lat, gps.lon, &tx, &ty); age = 0; }
        age += dt; float q = age > 1.6f ? 1.6f : age, v = gps.speed > 3 ? gps.speed / 3.6f * q / world_mpu(ty) : 0, h = gps.course / 57.29578f;
        int px = tx + sinf(h) * v, py = ty - cosf(h) * v;
        if (!car_ok || dist_m(car_x, car_y, px, py) > 250) { car_x = px; car_y = py; car_hdg = gps.course; car_ok = 1; }
        else { float k = dt * 4; if (k > 1) k = 1; car_x += (px - car_x) * k; car_y += (py - car_y) * k; }
    }
    float kmh = gps.state == GPS_FIX && gps.speed > 2 ? gps.speed : 0, k = dt * 3; if (k > 1) k = 1;
    car_kmh += (kmh - car_kmh) * k; if (car_kmh < .5f) car_kmh = 0;
    if (kmh > 3) { car_hdg += angdiff(gps.course, car_hdg) * k; car_hdg = fmodf(car_hdg + 720, 360); }
    if (gps.state == GPS_FIX) {                                  // en metres : un float de km n'avance plus apres quelques milliers de km
        static float acc; acc += kmh * dt / 3.6f; if (kmh > 3) trip_s += dt;
        if (kmh > max_kmh) max_kmh = kmh;
        if (acc >= 20) {
            int m = acc; acc -= m; trip_km += m / 1000.0f;
            if (cfg.gps == 1) { cfg.fuelm += m; cfg.odom += m; while (cfg.odom >= 1000) { cfg.odom -= 1000; cfg.odo += 1; } }
        }
    }
}
