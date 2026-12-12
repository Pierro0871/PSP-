// Scenario filme : `FILM="ffmpeg ..." ./banc 6 cine`. Les lignes TITRE et COUPE datent les sequences pour le montage.
void gfx_set_look(int, int, int);
static void titre(const char *s) { printf("TITRE %.3f %s\n", frames / 60.0, s); fflush(stdout); }
static void coupez(void) { printf("COUPE %.3f\n", frames / 60.0); fflush(stdout); }
static int piste(const char *n) { for (int i = 0; i < ntracks; i++) if (strstr(tracks[i].path, n)) return i; return 0; }
static void rouler(float v, float s) { float v0 = gkmh; for (int i = 1; i <= s * 10; i++) { gkmh = v0 + (v - v0) * i / (s * 10); attend(.1f); } }
static void essai6(void) {
    cfg.ecran = 0; cfg.alert = 0; cfg.zones = 0; cfg.autooff = 0; cfg.night = 0; cfg.scene = 0; cfg.fondu = 0; cfg.scan = 0; gkmh = 0;
    titre("Démarrage"); attend(8.3f); int a = piste("Route 90/01"), b = piste("Ville de nuit/01"); lib_queue("D", a); titre("Autoradio"); attend(3.5f);
    appui(PSP_CTRL_SELECT); attend(2); titre("La nuit tombe : les phares se lèvent"); cfg.night = 1; attend(5); cfg.night = 0; attend(1.5f);
    titre("Pluie, neige, brouillard"); cfg.meteo = 2; attend(2.6f); cfg.meteo = 3; attend(2.8f); cfg.night = 1; attend(2.6f); cfg.night = 0; cfg.meteo = 4; attend(3.2f); cfg.meteo = 0;
    titre("Lumière selon l'heure : aube, couchant"); cfg.night = 3; attend(2.6f); cfg.night = 4; attend(2.6f); cfg.night = 0; attend(1);
    titre("Plateau tournant"); cfg.meteo = 1; cfg.scene = 3; attend(5); cfg.meteo = 0;
    titre("Changement de disque : la cassette se retourne"); cfg.scene = 2; attend(1.8f); lib_queue("D", b); au_play(b, 0); attend(4);
    titre("Chaque disque reprend où on l'avait laissé"); appui(R1); attend(1); for (int i = 0; i < 4 + nlists + tracks[a].dir; i++) { appui(DOWN); attend(.15f); } attend(.5f); appui(X); attend(1.8f); appui(X); attend(1);
    titre("Paroles synchronisées"); cfg.scene = 1; au_seek(8000); attend(6); cfg.paroles = 2; attend(6); cfg.paroles = 1; au_seek(60000);
    titre("Intérieur : les aiguilles suivent la vitesse"); cfg.scene = 4; glat = 51.5079; glon = -0.1281; attend(1); rouler(95, 5); gcap = 25; rouler(60, 1.5f); cfg.night = 1; attend(3); cfg.night = 0; rouler(0, 2); attend(.5f);
    coupez(); heure++; cfg.beep = 0; glat = 51.5079; glon = -0.1281; attend(3); Node *d = &map_nodes[map_nnodes / 5]; strcpy(cfg.dest.name, "Marylebone"); cfg.dest.x = d->x; cfg.dest.y = d->y; rt_go(d->x, d->y, "Marylebone"); attend(.2f); jusqua(RT_OK, 15); suit = 1; gkmh = 60; jusqua(RT_ARRIVED, 400); suit = 0; gkmh = 0; attend(9); rt_stop();
    cfg.scene = 1; appui(L1); appui(L1); appui(L1); appui(L1); cfg.beep = 1; heure++; glat = 51.5079; glon = -0.1281; attend(2.5f); d = &map_nodes[map_nnodes / 3]; cfg.dest.x = d->x; cfg.dest.y = d->y; strcpy(cfg.dest.name, "Destination"); rt_go(d->x, d->y, "Destination"); attend(.2f); jusqua(RT_OK, 15); appui(R1);
    titre("Guidage : rue, manœuvre suivante, voix"); suit = 1; gkmh = 48; attend(24); gkmh = 0; suit = 0; rt_stop(); cfg.going = 0;
    coupez(); Zone *z = &map_zones[map_nzones / 2]; int pr = 0; for (int i = 0; i < map_nnodes; i++) if (dist_m(z->x, z->y, map_nodes[i].x, map_nodes[i].y) < dist_m(z->x, z->y, map_nodes[pr].x, map_nodes[pr].y)) pr = i; poser(map_nodes[pr].x, map_nodes[pr].y); attend(2.5f); cfg.beep = 0; rt_go(d->x, d->y, "Destination"); attend(.2f); jusqua(RT_OK, 15); suit = 1; gkmh = 42; attend(3); cfg.beep = 1; cfg.zones = 1; titre("Zone de danger, sans position exacte"); attend(5); cfg.zones = 0;
    titre("Rappel de pause après deux heures"); route_s = 7199.5f; attend(5); gkmh = 0; suit = 0; rt_stop();
    titre("Journal, puis trace du trajet"); appui(R1); attend(1); appui(TRI); attend(.6f); appui(TRI); attend(1.5f); appui(DOWN); attend(.5f); appui(X); attend(5); appui(O); appui(L1); appui(L1); 
    titre("Trois façades, couleurs au choix"); cfg.scene = 0; cfg.facade = 1; attend(2.2f); cfg.facade = 2; attend(2.2f); for (int i = 1; i < 6; i++) { cfg.car = i; gfx_set_look(cfg.theme, cfg.car, 0); attend(.8f); } cfg.car = 0; gfx_set_look(cfg.theme, 0, 0); cfg.facade = 0;
    coupez(); cfg.ecran = 1; attend(121); titre("Écran de veille"); attend(6); coupez();
}
