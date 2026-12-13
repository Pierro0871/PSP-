// Le strict necessaire du SDK PSP pour faire tourner l'appli sous Linux (voir ../host.c)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef int SceUID; typedef unsigned int SceSize, SceUInt, u32; typedef uint64_t SceUInt64, u64;
#define PSP_MODULE_INFO(a, b, c, d) extern int stub_unused
#define PSP_MAIN_THREAD_ATTR(a) extern int stub_unused
#define PSP_MAIN_THREAD_STACK_SIZE_KB(a) extern int stub_unused
#define PSP_HEAP_SIZE_KB(a) extern int stub_unused
enum { PSP_MODULE_USER, PSP_THREAD_ATTR_USER, PSP_POWER_CB_RESUME_COMPLETE = 0x40000 };
typedef int (*Cb)(int, int, void *);
int sceKernelCreateCallback(const char *n, Cb f, void *a); int sceKernelRegisterExitCallback(int c); int sceKernelSleepThreadCB(void);
int sceKernelCreateThread(const char *n, int (*f)(SceSize, void *), int prio, int stack, int attr, void *o); int sceKernelStartThread(int t, int n, void *a);
int sceKernelWaitThreadEnd(int t, SceUInt *to); int sceKernelTerminateDeleteThread(int t); int sceKernelDelayThread(int us); void sceKernelExitGame(void);
int sceKernelCreateSema(const char *n, int attr, int init, int max, void *o); int sceKernelWaitSema(int s, int n, SceUInt *to); int sceKernelSignalSema(int s, int n);
unsigned int sceKernelGetSystemTimeLow(void); static inline int sceKernelDevkitVersion(void) { return 0x06060110; } static inline void sceKernelDcacheWritebackAll(void) {}
// manette
enum { PSP_CTRL_SELECT = 1, PSP_CTRL_START = 8, PSP_CTRL_UP = 0x10, PSP_CTRL_RIGHT = 0x20, PSP_CTRL_DOWN = 0x40, PSP_CTRL_LEFT = 0x80, PSP_CTRL_LTRIGGER = 0x100, PSP_CTRL_RTRIGGER = 0x200,
       PSP_CTRL_TRIANGLE = 0x1000, PSP_CTRL_CIRCLE = 0x2000, PSP_CTRL_CROSS = 0x4000, PSP_CTRL_SQUARE = 0x8000, PSP_CTRL_MODE_ANALOG = 1 };
typedef struct { unsigned int TimeStamp, Buttons; unsigned char Lx, Ly; } SceCtrlData;
int sceCtrlPeekBufferPositive(SceCtrlData *p, int n); static inline void sceCtrlSetSamplingCycle(int a) {} static inline void sceCtrlSetSamplingMode(int a) {}
// alimentation
int scePowerIsPowerOnline(void); int scePowerRequestSuspend(void); int scePowerRegisterCallback(int s, int c); static inline int scePowerIsBatteryExist(void) { return 1; }
int scePowerGetBatteryLifePercent(void); static inline int scePowerSetClockFrequency(int a, int b, int c) { return 0; } static inline int scePowerTick(int a) { return 0; }
// son
enum { PSP_AUDIO_NEXT_CHANNEL = -1, PSP_AUDIO_FORMAT_STEREO = 0, PSP_AUDIO_VOLUME_MAX = 0x8000 };
static inline int sceAudioChReserve(int a, int b, int c) { return 0; } static inline int sceAudioChRelease(int c) { return 0; } int sceAudioOutputPannedBlocking(int c, int l, int r, void *b);
// horloge
typedef struct { unsigned short year, month, day, hour, minute, second; unsigned int microsecond; } ScePspDateTime;
int sceRtcGetCurrentClockLocalTime(ScePspDateTime *d);
enum { PSP_SYSTEMPARAM_ID_INT_TIMEZONE = 6, PSP_SYSTEMPARAM_ID_INT_DAYLIGHTSAVINGS = 7 }; int sceUtilityGetSystemParamInt(int id, int *v);
int sceIoDevctl(const char *dev, unsigned int cmd, void *in, int inlen, void *out, int outlen); static inline int sceRtcGetCurrentTick(SceUInt64 *t) { *t = 12345; return 0; }
// fichiers
enum { PSP_O_RDONLY = 1, PSP_O_WRONLY = 2, PSP_O_CREAT = 0x200, PSP_O_TRUNC = 0x400, PSP_SEEK_SET = 0, PSP_SEEK_END = 2 };
typedef struct { struct { int st_mode; int st_size; } d_stat; char d_name[256]; } SceIoDirent;
#define FIO_S_ISDIR(m) ((m) & 1)
int sceIoOpen(const char *p, int f, int m); int sceIoRead(int f, void *b, int n); int sceIoWrite(int f, const void *b, int n); int sceIoLseek32(int f, int o, int w); int sceIoClose(int f);
int sceIoMkdir(const char *p, int m); int sceIoRemove(const char *p); int sceIoRename(const char *a, const char *b); int sceIoDopen(const char *p); int sceIoDread(int d, SceIoDirent *e); int sceIoDclose(int d);
// USB et GPS
enum { PSP_USB_MODULE_ACC = 1, PSP_USB_MODULE_GPS, PSP_USB_ACTIVATED = 0x200, PSP_USBGPS_PID = 0x1c9, PSP_USBGPS_INIT_DATA_LOCATION_MS0 = 0, PSP_USBGPS_STATE_BUSY = 1, PSP_USBGPS_STATE_WORKING = 2 };
#define PSP_USBBUS_DRIVERNAME "bus"
#define PSP_USBGPS_DRIVERNAME "gps"
typedef struct { ScePspDateTime datetime; int quality, mode; double latitude, longitude; float speed, course, altitude, hdop; } SceUsbGpsPositionData;
typedef struct { int num_sv_view; struct { unsigned char id, elev; short azimuth; unsigned char snr, used; } sv_view[32]; } SceUsbGpsSatelliteData;
static inline int sceUtilityLoadUsbModule(int m) { return 0; } static inline int sceUtilityUnloadUsbModule(int m) { return 0; } extern volatile int usb_err, usb_etat; static inline int sceUsbStart(const char *n, int a, void *b) { return strcmp(n, "gps") ? 0 : usb_err; }
static inline int sceUsbStop(const char *n, int a, void *b) { return 0; } static inline int sceUsbActivate(int p) { return 0; } static inline int sceUsbDeactivate(int p) { return 0; } static inline int sceUsbGetState(void) { return PSP_USB_ACTIVATED; }
static inline int sceUsbGpsOpen(void) { return 0; } static inline int sceUsbGpsClose(void) { return 0; } static inline int sceUsbGpsSaveInitData(void) { return 0; } static inline int sceUsbGpsSetInitDataLocation(int l) { return 0; }
static inline int sceUsbGpsGetState(u32 *s) { *s = usb_etat; return 0; } int sceUsbGpsGetData(SceUsbGpsPositionData *p, SceUsbGpsSatelliteData *s);
// ecran : on ne garde que l'image 240x136 et sa palette
enum { GU_DIRECT, GU_PSM_8888, GU_PSM_T8, GU_SCISSOR_TEST, GU_DEPTH_TEST, GU_CULL_FACE, GU_COLOR_BUFFER_BIT, GU_TRUE, GU_BLEND, GU_TEXTURE_2D, GU_TFX_REPLACE, GU_TCC_RGB, GU_NEAREST, GU_SPRITES, GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA,
       GU_TEXTURE_32BITF = 0, GU_VERTEX_16BIT = 0, GU_TRANSFORM_2D = 0, GU_COLOR_8888 = 0 };
#define sceGuInit() (void)0
#define sceGuStart(a, b) (void)(b)
#define sceGuDrawBuffer(a, b, c) (void)0
#define sceGuDispBuffer(a, b, c, d) (void)0
#define sceGuOffset(a, b) (void)0
#define sceGuViewport(a, b, c, d) (void)0
#define sceGuScissor(a, b, c, d) (void)0
#define sceGuEnable(a) (void)0
#define sceGuDisable(a) (void)0
#define sceGuClearColor(a) (void)0
#define sceGuClear(a) (void)0
#define sceGuFinish() (void)0
#define sceGuSync(a, b) (void)0
#define sceGuDisplay(a) (void)0
#define sceGuClutMode(a, b, c, d) (void)0
#define sceGuTexMode(a, b, c, d) (void)0
#define sceGuTexFunc(a, b) (void)0
#define sceGuTexFilter(a, b) (void)0
#define sceGuTexFlush() (void)0
#define sceGuBlendFunc(a, b, c, d, e) (void)0
#define sceGuDrawArray(a, b, c, d, e) (void)(e)
#define sceDisplayWaitVblankStart() (void)0
void sceGuClutLoad(int n, const void *p); void sceGuTexImage(int l, int w, int h, int s, const void *p); void *sceGuGetMemory(int n); void sceGuSwapBuffers(void);
