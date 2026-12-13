#pragma once
#include <psptypes.h>
#include <string.h>

// ---------- fichiers resistants a la mise en veille ----------
typedef struct { int fd; char path[512]; int pos, size; } MFile;
int  mf_open(MFile *f, const char *path);
int  mf_read(MFile *f, void *buf, int n);     // rouvre le fichier apres une veille
int  mf_seek(MFile *f, int pos);
void mf_close(MFile *f);

int  file_put(const char *name, const void *b, int n);   // ecrit dans le dossier de l'appli, jamais a moitie ; l'ancien devient name.bak
char *file_get(const char *name, int *len);              // le fichier, ou sa copie de secours s'il manque
char *file_get_ok(const char *name, int *len, unsigned int m1, unsigned int m2);   // idem, s'il commence par l'une des deux marques

// ---------- rapport de problemes : rapport.txt dans le dossier de l'appli ----------
void rapport(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   // depuis n'importe quel fil
void rapport_ecris(void);                                // boucle principale
int  rapport_lis(char l[][100], int max);                 // dernieres lignes, la plus recente d'abord
void rapport_efface(void);
extern int rapport_n;                                    // soucis notes depuis le demarrage

// ---------- reglages ----------
typedef struct { int x, y; char name[48]; } Place;
typedef struct {
    int theme, car, night;       // night : 0 jour, 1 nuit, 2 auto, 3 aube, 4 couchant
    int scan, eq, shuffle, repeat, autoplay;
    int gps;                     // 0 arret, 1 PSP-290, 2 demo
    int scene;                   // decor de l'ecran K7
    int mode7, alert, beep, zoom, units;
    char last[512]; int lastpos;
    char map[64];
    int nfav; struct { int x, y; char name[28]; } fav[8];
    float odo;                   // km entiers, le reste en metres dans odom
    // ajouts : toujours a la fin, l'ancien fichier de reglages reste lisible
    int odom, loud, autooff;     // volume route, arret quand le courant de la voiture est coupe
    int conso, tank, fuelm;      // 1/10 L aux 100 km, litres, metres depuis le plein
    float best;                  // record du 0 a 100
    int going; Place dest;       // guidage a reprendre au prochain demarrage
    int nrec; Place rec[6];      // dernieres destinations
    int voix, route;             // guidage parle ; 0 rapide, 1 court, 2 sans autoroute, 3 sans peage
    int nstep; Place step[4];    // etapes avant la destination
    int fondu, band[5];          // secondes ; egaliseur perso en dB
    int hsv[3];                  // peinture perso
    int meteo, facade;           // 0 sec, 1 reflets, 2 pluie, 3 neige, 4 brouillard ; habillage de l'autoradio
    char queue[256];             // file d'attente en cours, voir lib_queue
    int zones, pause, trace;     // alerte de zone, rappel apres deux heures, parcours enregistre
    int paroles, ecran;          // 0 non, 1 bandeau, 2 plein ecran ; ecran de veille : 0 non, 1..3 = 2, 5, 10 minutes
    int gros;                    // gros affichage : 0 non, 1 en roulant, 2 toujours
    char prenom[24];             // message d'accueil
    int eco;                     // mode eco : 0 non, 1 batterie faible, 2 toujours
    int depart, dernier;         // ecran au demarrage : 0 K7, 1 carte, 2 bord, 3 le dernier ; dernier ecran vu (0 K7, 1 disques, 2 carte, 3 bord)
    int aide, jours, jour;       // aide des touches : 0 non, 1 les 5 premiers jours, 2 toujours ; jours d'utilisation, dernier jour compte
    int voixvol;                 // volume de la voix : 0 tres bas a 4 tres fort, 2 normal
    int hdelta;                  // secondes a ajouter a l'horloge de la PSP, d'apres le GPS
    int sat;                     // vue satellite (si la carte a ses photos)
} Config;
extern Config cfg;
extern char app_dir[256];
void cfg_load(void);
void cfg_save(void);
void cfg_usine(void);                          // reglages d'usine : garde lieux, compteurs, musique et trajet
void heure(ScePspDateTime *t);                 // heure locale de la PSP, corrigee par le GPS
int  heure_gps(int an, int mois, int jour, int h, int m, int s);   // heure UTC du GPS : corrige l'horloge ; minutes d'ecart d'avant
int  libre_ko(void);                           // place libre sur la carte memoire, -1 si inconnue
int  demarrage(void);                          // demarrages qui ont tourne court juste avant celui-ci ; le compte repart
void demarrage_ok(void);                       // l'appli tourne bien : remet le compte a zero
extern void (*cfg_filtre)(Config *c);          // retouche la copie enregistree (demo en cours)

// ---------- bibliotheque ----------
#define MAXT 5000
#define MAXD 500
#define MAXL 40
typedef struct { char *path; short dir; unsigned char fav, note; volatile unsigned char tagged; unsigned int h, h2, h1; int size, plays, vu; char *ti, *ar, *al; } Track;   // ti, ar, al : titre, artiste, album ; vu : minute de la derniere ecoute
typedef struct { char *path; int first, count; } Dir;
extern Track *tracks; extern int ntracks;
extern Dir *dirs; extern int ndirs;
extern char *lists[MAXL]; extern int nlists;                // listes M3U
extern volatile int lib_done;                              // tous les titres sont lus
void lib_scan(void);
void lib_label(int t, char *out, int n);
int  lib_list(int i, int *out);                            // pistes d'une liste
int  lib_favs(int *out);
void lib_fav(int t);                                       // ajoute ou retire
int  lib_find(const char *q, int *out, int max);
void lib_queue(const char *q, int t);
int  lib_top(int *out);                                    // les plus ecoutes, 50 au plus
int  lib_mix_new(void);                                    // compose un mix : favoris, jamais ecoutes, oublies
int  lib_mix(int *out);                                    // le mix en cours
#define OUBLI (30 * 1440)                                  // un mois sans l'entendre
void lib_note(int t, int n);                               // 0 a 5 etoiles
int  lib_best(int *out);                                   // 4 et 5 etoiles, les mieux notees d'abord
void lib_play(int t);                                      // une ecoute de plus
void rep_note(void);                                       // retient ou en est la file d'attente en cours
int  rep_get(const char *q, int t, int *ms);               // piste ou reprendre, -1 si aucune ; t : une piste du dossier pour "D"
void lib_save(void);                                       // ecoutes et reprises
char *slurp(const char *path, int *len);                   // fichier entier, termine par un zero

// ---------- paroles ----------
extern int lrc_n; void lrc_load(const char *path); int lrc_at(int ms); const char *lrc_txt(int i); int lrc_ms(int i);
void fold(const char *in, char *out, int n);               // Latin-1 vers capitales sans accent
const char *lib_name(const char *path, char *out, int n); // nom lisible en Latin-1
void to_latin1(const char *in, char *out, int n);          // UTF-8 (ou Latin-1) vers Latin-1

// ---------- audio ----------
typedef struct {
    char title[96], artist[96], album[96], fmt[8];
    int ms, rate, kbps, ch;
    int artoff, artlen; char path[512];      // pochette dans le fichier (ID3 APIC)
} TrackInfo;
extern TrackInfo now;
extern volatile int au_gen;                    // change quand les infos de `now` changent
extern volatile int au_paused, au_index;       // piste courante (-1 = rien)
extern short au_vis[1024];                     // 512 derniers echantillons stereo
void au_init(void);
void au_play(int track, int ms);
void au_next(int dir);                         // +1 / -1
void au_seek(int ms);
int  au_pos(void);
void au_toggle(void);
int  au_suite(int t);                          // ajoute a "a suivre" ; 0 si deja la ou plein
int  au_nsuite(int *out);                      // morceaux a suivre
void au_suite_vide(void);
void au_queue_dir(int dir);                    // -1 = toute la bibliotheque
void au_queue_list(const int *t, int n);
int  au_qpos(int *n);                          // rang dans la file d'attente
int  id3_read(MFile *f, TrackInfo *t, int *end);
enum { V_500, V_200, V_GAUCHE, V_DROITE, V_LGAUCHE, V_LDROITE, V_FGAUCHE, V_FDROITE, V_DEMI, V_RP1, V_BIENTOT = V_RP1 + 6, V_ARRIVE, V_ETAPE, V_RECALCUL, V_DEPART, V_PLEIN, V_PAUSE, V_ZONE, V_PUISG, V_PUISD, NVOIX };
int  au_say(int a, int b);                     // phrase en un ou deux morceaux (b = -1) ; 0 si la voix est coupee ou absente
extern volatile int au_speaking;
void au_reshuffle(void);
void au_sfx(int kind);                         // sons du lancement : 1 bande, 2 clac, 3 phares, 4 jingle, 5 moteur ; 0 = silence
void au_beep(int kind);                        // 1 info, 2 vitesse, 3 a gauche (descend), 4 a droite (monte)
void au_shutdown(void);
extern const char *eq_names[7];
void au_set_eq(int p);                         // 6 = perso, lu dans cfg.band
int  au_band(int p, int k);                    // gain d'un reglage, en dB

// ---------- pochette ----------
#define COVER 48
extern unsigned char cover_px[COVER * COVER]; extern volatile int cover_ok;
void cover_init(void);
void cover_tick(void);                         // demande la pochette quand la piste change

// ---------- GPS ----------
enum { GPS_OFF, GPS_INIT, GPS_NODEV, GPS_SEARCH, GPS_FIX, GPS_ERROR };
typedef struct { unsigned char id, elev, snr, used; unsigned short az; } Sat;
typedef struct {
    int state, err; const char *errwhere;
    double lat, lon; float speed, course, alt, hdop;
    int hh, mm, ss, nsat, nused; Sat sat[32];
    int an, mois, jour;                        // date UTC du GPS
    unsigned int stamp;                        // change a chaque nouvelle position
} Gps;
extern Gps gps;
enum { NETAPE = 7 }; extern const char *const gps_etape[NETAPE];
typedef struct { int code[NETAPE]; volatile int fait, essais, usb, etat, lect, satmax, snrmax; int t_fix; } Diag;   // ce que repond la PSP a chaque etape
extern Diag diag; int etape_ok(int i);
extern int diag_on; enum { DG_CHARGE, DG_ERREUR, DG_ABSENT, DG_CIEL, DG_FAIBLE, DG_OK };
int  gps_mode(void);                           // cfg.gps, ou le vrai module pendant un diagnostic
void diag_open(void); void diag_close(void); void diag_tick(void); int diag_phase(void); int diag_s(void); const char *diag_avis(int l);
void gps_start(void);
void gps_stop(void);
void gps_tick(float dt);                       // interpolation + mode demo (boucle principale)
extern int   car_x, car_y;                     // position lissee, unites monde
extern float car_hdg, car_kmh, trip_km, max_kmh, trip_s;   // trip_s : temps passe a rouler
extern int   car_ok;

// ---------- journal des trajets ----------
#define MAXTRIP 100
typedef struct { int t0, t1, m, s; short max, pad; char a[28], b[28]; } Trip;   // minutes depuis 2000, metres, secondes
extern Trip trips[MAXTRIP]; extern int ntrips;             // le plus recent en tete
int  jr_now(void);
void jr_date(int t, int *y, int *m, int *d);
void jr_load(void);
void jr_tick(float dt, const char *rue);
void jr_save(int csv);

// ---------- carte ----------
typedef struct { int x, y; unsigned int name; } Search;
typedef struct { unsigned int to; unsigned short t, len; unsigned int name; } Edge; // t 1/10 s, len dm ; name : nom (24 bits), classe (4), peage (1), rond-point (bit 31)
#define E_CLS(e) ((e).name >> 24 & 15)
#define E_PEAGE(e) ((e).name >> 28 & 1)
enum { MF_PEAGE = 1, MF_SORTIE = 2, MF_LIEUX = 4, MF_BATI = 8 }; extern int map_feat;   // ce que sait la carte (outil recent)
typedef struct { int x, y; } Node;
typedef struct { unsigned int via, from, to; } Ban;                // virage interdit ; tries
extern Ban *map_bans; extern int map_nbans;
typedef struct { int x, y, r, auto_; } Zone;                      // zone de danger : centre decale, rayon en metres, 1 = autoroute
extern Zone *map_zones; extern int map_nzones;
extern int map_ok, map_cx, map_cy, map_nnodes, map_nedges, map_nsearch;
extern Node *map_nodes; extern unsigned int *map_first; extern Edge *map_edges; extern Search *map_search;
extern char *map_names;
int  map_open(const char *path);
void map_list_next(int dir);                   // carte suivante du dossier maps/
typedef struct { int cx, cy; float hdg, mpp; int tilt, x0, y0, x1, y1, carx, cary; } View;
void map_draw(const View *v, int t);
void map_line(const View *v, int x0, int y0, int x1, int y1, float wm, int wmin, int c); // trait en unites monde
int  map_point(const View *v, int x, int y, int *sx, int *sy);
int  map_street(int x, int y, char *name, int n, int *limit); // rue la plus proche
double world_mpu(int y);                       // metres par unite monde
void ll_to_world(double lat, double lon, int *x, int *y);
void world_to_ll(int x, int y, double *lat, double *lon);
float dist_m(int x0, int y0, int x1, int y1);
// vue satellite (sat.c) : photos IGN du fichier .sat de la carte
extern int sat_ok, sat_zmin, sat_zmax;         // photos presentes ; niveaux 9 (flou) a 16 (1,6 m par point)
void sat_open(const char *carte);              // cherche le .sat a cote du .pmp
void sat_vide(void);                           // oublie les photos decodees (memoire rendue)
void sat_debut(void); void sat_fin(void);      // autour du dessin d'une image : prend la photo decodee, demande la suivante
const unsigned char *sat_tuile(int z, int x, int y);   // photo en memoire (256 x 256 cases de palette), sinon 0
int  sat_existe(int z, int x, int y);
void sat_veut(int z, int x, int y, int prio);  // photo a lire ; la plus petite prio passe d'abord
int  sat_teinte(int r, int g, int b);          // case de palette d'une couleur (essais)

// ---------- trace du trajet ----------
void tr_tick(float dt); void tr_flush(void); void tr_drop(int t0); int tr_load(int t0, Node **out);
extern float route_s; extern int zone_ici;                // secondes au volant sans vraie pause ; dans une zone de danger

// ---------- itineraire ----------
enum { MV_STRAIGHT, MV_SLIGHT, MV_TURN, MV_SHARP, MV_UTURN, MV_ROUND, MV_ARRIVE };
typedef struct { int pt; short type, left, exit, cls; const char *name; } Maneuver;   // arrivee : exit = 1 si le cote est connu ; cls : classe de la route prise
typedef struct { int x, y; float d; float kmh; unsigned char cls, peage, pad[2]; } RPoint;
enum { RT_NONE, RT_BUSY, RT_OK, RT_FAIL, RT_ARRIVED };
extern volatile int rt_state;
extern RPoint *rt_pts; extern int rt_n; extern Maneuver *rt_mv; extern int rt_nmv;
extern volatile int rt_redo;                   // on est sorti du trajet : +1 a chaque recalcul
extern float rt_done; extern float rt_total, rt_secs; extern int rt_seg;
extern char rt_dest[48]; extern int rt_dx, rt_dy;
extern int ui_apercu;                          // trajet calcule mais pas encore parti : la demo attend
void rt_init(void);
void rt_go(int x, int y, const char *name);
void rt_stop(void);
void rt_update(void);
int  rt_detour(float m);                       // evite la route devant sur m metres et recalcule ; 0 si rien a eviter
void rt_oublie(void);                          // nouvelle destination : plus rien a eviter
extern unsigned int rt_ev[128][2]; extern int rt_nev, rt_pris;   // troncons evites ; combien le trajet en prend encore
int  rt_next(float *dist);                     // prochaine manoeuvre, -1 si aucune
