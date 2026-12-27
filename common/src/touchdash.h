// Tableau de bord vélo à écran tactile 320x240, commun aux cartes CYD (ESP32-2432S028) et ONX2432G028.
// Pages : 0 compteur (jauge + tuiles), 1 direction (boussole + destination), 2 carte, 3 trajets, 4 réglages,
// 5 système (version, Wi-Fi, mise à jour depuis le site ; seulement avec -DBOARD_HAS_OTA et UPDATE_URL).
// Glissé gauche / droite : page suivante / précédente. Bouton BOOT : appui court = page suivante,
// appui long (> 1 s) = remise à zéro du trajet (zoom sur la carte), très long (> 4 s) = étalonner le tactile.
//
// Position : GPS série de la carte (optionnel, configuré tout seul s'il s'agit d'un u-blox) et/ou téléphone
// en Bluetooth LE (appli BLE-Companion). Le choix (Auto / GPS / Tél.) est dans les Réglages, voir possrc.h.
//
// Ce fichier est le main.cpp commun : le main.cpp de chaque carte définit d'abord ce qui lui est propre,
// puis l'inclut. Il doit fournir (en plus de son config.h, avec les broches et réglages) :
//   GPS_SERIAL, GPS_RX_PIN, GPS_TX_PIN (-1 si non câblée), GPS_BAUD, GPS_RATE_HZ, BLE_NAME_PREFIX, BLE_BOARD_ID
//   static void boardBegin();               avant l'écran : bus I2C, reset de l'écran…
//   static bool boardSdBegin();             monte la carte SD (SDFS), true si présente
//   static void boardTouchBegin();          prépare le contrôleur tactile
//   static bool boardTouchRead(int&, int&); lecture brute du tactile (false sans appui)
//   static int boardBatteryPercent();       charge de la batterie en %, -1 sans batterie
//
// Pour éviter le scintillement, la jauge et la boussole sont dessinées dans un sprite
// (mémoire tampon) puis envoyées d'un bloc à l'écran. Les textes autour ne sont
// redessinés que quand leur valeur change.
#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include "config.h"
#include "gpsfix.h"
#include "gpsport.h"
#include "phonefix.h"
#include "possrc.h"
#include "blelink.h"
#include "geo.h"
#include "compass.h"
#include "ui.h"
#include "page_gauge.h"
#include "page_compass.h"
#include "touch.h"
#include "settings.h"
#include "trips.h"
#include "places.h"
#include "routes.h"
#include "destlist.h"
#include "phone.h"
#include "phoneui.h"
#include "navui.h"
#include "mediaui.h"

#ifndef TFT_ROTATION
#define TFT_ROTATION 1
#endif
#ifndef SPEED_ACC_MAX_M
#define SPEED_ACC_MAX_M 25.0  // téléphone : précision suffisante pour déclarer « en mouvement » (mètres)
#endif

TFT_eSPI tft;
TFT_eSprite spr(&tft);
TinyGPSPlus gps;    // décodeur NMEA du GPS série
GpsPort gpsPort;    // recherche de vitesse et configuration du GPS
Fix gpsFix;         // position du GPS de la carte
Fix phoneFix;       // position du téléphone (BLE)
PhoneTracker phoneTr;
PosSelector posSel;
Fix fix;            // position retenue (possrc.h), lue par tout le reste du code
static int battPct = -1;
Touch touch;
Settings cfg;
TripLogger logger;
static bool modalReset = false;  // fenêtre « Remettre à zéro ? » affichée
Compass compass;

// --- État du trajet ---
struct Trip {
  double distM = 0;
  uint32_t movingMs = 0;
  float maxKmh = 0;
  bool hasLast = false;
  double lastLat = 0, lastLon = 0;
  uint32_t lastTickMs = 0;
  float climbM = 0, altRef = 0, altFilt = 0;
  bool hasAlt = false;
  void reset() { *this = Trip(); }
} trip;

int page = 0;
bool pageDirty = true;
bool sprOk = false;
#ifdef BOARD_HAS_OTA
static const int NB_PAGES = 6;  // 0 compteur, 1 direction, 2 carte, 3 trajets, 4 réglages, 5 système
#else
static const int NB_PAGES = 5;  // 0 compteur, 1 direction, 2 carte, 3 trajets, 4 réglages
#endif
static int prevPage = 0;

// Destination : dernier point de la trace GPX si elle existe, sinon celle de config.h
double destLat = 0, destLon = 0;
bool destValid = false;  // destination connue (voir updateDestination)
// Dernière position avec fix (RAM seulement) : centre de la carte quand le GPS ne répond plus
bool lastFixOk = false;
double lastFixLat = 0, lastFixLon = 0;
// Menu « Destination » (page Direction) et fenêtre d'appui long (page Carte)
bool destMenuOpen = false;
bool mapPopOpen = false;
int mapPopX = 0, mapPopY = 0;
double mapPopLat = 0, mapPopLon = 0;

static float currentKmh();
static void pollGps() {
  uint32_t now = millis();
  gpsPort.poll(gps, now);
  fixFromGps(gps, gpsFix);
  PhoneSample ps;
  if (bleLinkGetSample(ps)) phoneApply(phoneFix, phoneTr, ps, now);
  posSel.update(cfg.posMode, gpsFix, phoneFix, phoneTr.accValid, phoneTr.acc, now, fix);
}

// Le Bluetooth ne démarre que si le téléphone peut servir (Auto ou Tél.) : sans lui, plus de mémoire libre.
static void startPhoneLinkIfNeeded() {
  // position, destination, lieux et traces GPX (protocole v1.1)
  // + notifications, appels, favoris (protocole v1.2)
  static const uint8_t accepted[] = {BLE_MSG_GPS_FIX, BLE_MSG_DEST, BLE_MSG_PLACE, BLE_MSG_FILE_BEGIN, BLE_MSG_FILE_DATA,
                                     BLE_MSG_FILE_END, BLE_MSG_NOTIFY, BLE_MSG_CALL, BLE_MSG_CONTACT,
                                     BLE_MSG_NAV, BLE_MSG_NAV_ICON, BLE_MSG_PHONE_STATUS, BLE_MSG_MEDIA,
                                     BLE_MSG_WEATHER
#ifdef BOARD_HAS_OTA
                                     , BLE_MSG_WIFI  // réseau Wi-Fi (cartes avec mise à jour / transfert)
#endif
  };
  if (cfg.posMode != PM_GPS) {
    bleLinkBegin(BLE_NAME_PREFIX, BLE_BOARD_ID, accepted, sizeof(accepted));
    bleLinkSetRequired(cfg.blePairReq);
  }
}

// Barres et texte de la barre d'état selon la source retenue
static void sourceStatus(hud::Status &st) {
  BleLinkInfo bi;
  bleLinkGetInfo(bi);
  if (posSel.active == PS_PHONE && fix.valid) {
    int a = phoneTr.accValid ? (int)(phoneTr.acc + 0.5f) : -1;
    st.bars = a < 0 ? 2 : (a <= 8 ? 4 : (a <= 15 ? 3 : (a <= 30 ? 2 : 1)));
    if (a >= 0) snprintf(st.info, sizeof(st.info), "tél. %d m", a);
    else snprintf(st.info, sizeof(st.info), "tél.");
  } else if (!fix.valid && cfg.posMode == PM_PHONE) {
    st.bars = 0;
    snprintf(st.info, sizeof(st.info), "%s", bi.connected ? "tél. sans pos." : "attente tél.");
  } else if (!fix.valid && gpsPort.state() != GpsPort::FOUND) {
    st.bars = 0;
    snprintf(st.info, sizeof(st.info), "%s", bi.connected ? "tél. sans pos." : (cfg.posMode == PM_GPS ? "pas de GPS" : "pas de GPS/tél."));
  }
}


static void localTime(char *out, size_t n) {
  if (!fix.timeValid) {
    snprintf(out, n, "--:--");
    return;
  }
  int h = (fix.hour + cfg.tz + 24) % 24;
  snprintf(out, n, "%02d:%02d", h, fix.minute);
}

static gfx::Surf scr() { return gfx::onScreen(tft, col::BG); }

static hud::Status currentStatus() {
  hud::Status st;
  st.sats = fix.sats;
  st.fix = fix.valid;
  TripLogger::State ls = logger.state();
  st.rec = ls == TripLogger::ACTIVE ? 2 : (ls == TripLogger::PENDING ? 1 : 0);
  localTime(st.clock, sizeof(st.clock));
  sourceStatus(st);
  st.unread = phone::unread;
  st.inCall = phone::callState == BLE_CALL_ACTIVE;
  st.phoneBatt = phone::battery;
  st.phoneChg = phone::charging;
  if (phone::navActive && page != 1) {  // la page de guidage montre déjà tout
    snprintf(st.navDist, sizeof(st.navDist), "%s", phone::nav.dist[0] ? phone::nav.dist : "guidage");
    st.navIcon = phone::haveIcon() ? phone::iconBits : nullptr;
  }
  st.batt = battPct;
  return st;
}

// Vitesse retenue pour l'heure d'arrivée estimée : moyenne du trajet, sinon vitesse actuelle, sinon 15 km/h
static float etaSpeedKmh() {
  float v = 15.0f;
  if (trip.movingMs > 60000) v = (float)(trip.distM / 1000.0) / (trip.movingMs / 3600000.0f);
  else if (currentKmh() > 8) v = currentKmh();
  return v < 5.0f ? 5.0f : v;
}

bool sdOk = false;  // carte SD montée (boardSdBegin)
#include "maptheme.h"
#include "mappage.h"
#include "routecheck.h"

static void setDestPoint(double la, double lo) {
  destLat = la;
  destLon = lo;
  destValid = true;
}

// Destination : choix explicite (cfg.destMode) si disponible, sinon automatique (trace, puis domicile)
static void updateDestination() {
  bool home = cfg.homeOk, trk = track.valid(), pt = cfg.pointOk;
  int m = cfg.destMode;
  if (m == DM_POINT && pt) setDestPoint(cfg.pointLat, cfg.pointLon);
  else if (m == DM_HOME && home) setDestPoint(cfg.homeLat, cfg.homeLon);
  else if (m == DM_TRACK && trk) setDestPoint(track.destLat(), track.destLon());
  else if (trk) setDestPoint(track.destLat(), track.destLon());
  else if (home) setDestPoint(cfg.homeLat, cfg.homeLon);
  else destValid = false;
}

static void chooseDest(int mode, double la = 0, double lo = 0, const char *name = "") {
  cfg.destMode = mode;
  if (mode == DM_POINT) {
    cfg.pointOk = true;
    cfg.pointLat = la;
    cfg.pointLon = lo;
    snprintf(cfg.pointName, sizeof(cfg.pointName), "%s", name ? name : "");
  }
  cfg.save();
  updateDestination();
  rc::request();  // tuiles à destination et sur la route : bilan dans un instant
}

static void setHome(double la, double lo) {
  cfg.homeOk = true;
  cfg.homeLat = la;
  cfg.homeLon = lo;
  cfg.save();
  updateDestination();
}
#include "histpage.h"
#include "histtouch.h"
// Orientation de l'écran. Certaines dalles ne suivent pas l'orientation standard de TFT_eSPI : la carte
// donne alors la liste des valeurs du registre MADCTL à essayer (DISP_MADCTL_LIST dans config.h). Le bouton
// « Changer » de la page Système passe à la suivante (image en miroir, tête en bas…) ; le choix est mémorisé.
// L'étalonnage du tactile dépend de l'orientation : il est refait quand elle change.
#ifdef DISP_MADCTL_LIST
static const uint8_t DISP_ORIENTS[] = DISP_MADCTL_LIST;
static const int DISP_N = sizeof(DISP_ORIENTS);
#else
static const int DISP_N = 1;
#endif
#ifndef DISP_MADCTL_DEFAULT
#define DISP_MADCTL_DEFAULT 0
#endif
static int dispIdx = DISP_MADCTL_DEFAULT;
static int dispOrient() {
#ifdef DISP_MADCTL_LIST
  return DISP_ORIENTS[dispIdx % DISP_N];
#else
  return 0x100 + TFT_ROTATION;  // orientation standard de TFT_eSPI
#endif
}
static void dispApply() {
#ifdef DISP_MADCTL_LIST
  tft.writecommand(0x36);
  tft.writedata((uint8_t)dispOrient());
  Serial.printf("Écran : MADCTL 0x%02X (%d/%d)\n", dispOrient(), dispIdx + 1, DISP_N);
#endif
}
static void dispSave() {
  Preferences p;
  p.begin("disp", false);
  p.putInt("oi", dispIdx);
  p.end();
}

#include "settingspage.h"
#ifdef BOARD_HAS_OTA
#include "espos.h"
#include "prepmode.h"
#include "syspage.h"
#endif

// Texte de la ligne « Position » des réglages
static void updatePosNote() {
  BleLinkInfo bi;
  bleLinkGetInfo(bi);
  const char *src = posSel.active == PS_PHONE ? "tél." : "GPS";
  if (fix.valid) {
    if (posSel.active == PS_PHONE) snprintf(posNote, sizeof(posNote), "tél. connecté");
    else snprintf(posNote, sizeof(posNote), "GPS %d sat", fix.sats);
  } else if (gpsPort.state() == GpsPort::FOUND && cfg.posMode != PM_PHONE) {
    snprintf(posNote, sizeof(posNote), "GPS sans fix%s", bi.connected ? ", tél." : "");
  } else if (bi.connected) {
    snprintf(posNote, sizeof(posNote), "tél. connecté");
  } else if (bi.started) {
    snprintf(posNote, sizeof(posNote), cfg.posMode == PM_PHONE ? "attente tél." : "pas de GPS ni tél.");
  } else {
    snprintf(posNote, sizeof(posNote), "pas de %s", src);
  }
}

// --- Liste « Destination » (page Direction) ---------------------------------------------------
static pg_dest::List destList;

static const char *routeLabel(const char *path) {  // « /routes/Loire.gpx » -> « Loire »
  static char b[40];
  const char *base = strrchr(path, '/');
  snprintf(b, sizeof(b), "%s", base ? base + 1 : path);
  size_t l = strlen(b);
  if (l > 4 && strcasecmp(b + l - 4, ".gpx") == 0) b[l - 4] = 0;
  return b;
}

// Nom de la destination actuelle, pour l'en-tête de la liste
static const char *destCurrentName() {
  switch (cfg.destMode) {
    case DM_HOME: return "domicile";
    case DM_TRACK: return routeLabel(cfg.routePath);
    case DM_POINT: return cfg.pointName[0] ? cfg.pointName : "point choisi";
    default: return "automatique";
  }
}

static void buildDestList() {
  using namespace pg_dest;
  List &l = destList;
  l.n = 0;
  if (sdOk) histN = indexLoad(hist, HIST_MAX);
  l.add(K_AUTO, "Automatique").active = cfg.destMode == DM_AUTO;
  Entry &h = l.add(K_HOME, "Domicile", cfg.homeOk ? "" : "non défini");
  h.enabled = cfg.homeOk;
  h.active = cfg.destMode == DM_HOME;
  l.add(K_LASTTRIP, "Fin du dernier trajet").enabled = histN > 0;
  bool pointInPlaces = false;
  if (places::n) {
    l.add(K_SECTION, "LIEUX DU TÉLÉPHONE");
    for (int i = 0; i < places::n; i++) {
      const Place &pl = places::list[i];
      Entry &e = l.add(K_PLACE, pl.name, "", i);
      e.active = cfg.destMode == DM_POINT && fabs(cfg.pointLat - pl.lat) < 1e-6 && fabs(cfg.pointLon - pl.lon) < 1e-6;
      pointInPlaces |= e.active;
    }
  }
  if (cfg.destMode == DM_POINT && cfg.pointOk && !pointInPlaces) {  // point reçu ou choisi sur la carte
    Entry &e = l.add(K_POINT, cfg.pointName[0] ? cfg.pointName : "Point choisi", "point");
    e.active = true;
  }
  bool legacy = sdOk && SDFS.exists(GPX_PATH);
  if (routes::n || legacy) {
    l.add(K_SECTION, "TRACES GPX");
    if (legacy) l.add(K_ROUTE, routeLabel(GPX_PATH), "SD", -1).active = cfg.destMode == DM_TRACK && strcmp(cfg.routePath, GPX_PATH) == 0;
    for (int i = 0; i < routes::n; i++) {
      char pth[64];
      routes::path(routes::names[i], pth, sizeof(pth));
      l.add(K_ROUTE, routes::names[i], "", i).active = cfg.destMode == DM_TRACK && strcmp(cfg.routePath, pth) == 0;
    }
  }
  // la ligne active visible dès l'ouverture
  l.top = 0;
  l.acc = 0;
  for (int i = 0; i < l.n; i++)
    if (l.e[i].active && i >= VISIBLE) l.top = (i - VISIBLE + 1 < l.n - VISIBLE) ? i - VISIBLE + 1 : l.n - VISIBLE;
}

static void openDestMenu() {
  buildDestList();
  pg_dest::draw(scr(), destList, destCurrentName());
  destMenuOpen = true;
}

// Suit une trace GPX : elle devient la trace de la carte et sa fin la destination
static bool selectRoute(const char *path) {
  if (!sdOk || !track.load(path)) return false;
  snprintf(cfg.routePath, sizeof(cfg.routePath), "%s", path);
  chooseDest(DM_TRACK);
  mapForce = true;
  Serial.printf("Trace suivie : %s (%d points)\n", path, track.count());
  return true;
}

static void applyDestEntry(const pg_dest::Entry &e) {
  using namespace pg_dest;
  switch (e.kind) {
    case K_AUTO: chooseDest(DM_AUTO); break;
    case K_HOME: if (cfg.homeOk) chooseDest(DM_HOME); break;
    case K_LASTTRIP:
      if (histN > 0) {  // fin du dernier trajet enregistré
        char p[64];
        double la, lo;
        tripPath(hist[histN - 1].name, p, sizeof(p));
        if (tripLastPoint(p, la, lo)) chooseDest(DM_POINT, la, lo, "fin du dernier trajet");
      }
      break;
    case K_PLACE: {
      const Place &pl = places::list[e.index];
      chooseDest(DM_POINT, pl.lat, pl.lon, pl.name);
      break;
    }
    case K_POINT: chooseDest(DM_POINT, cfg.pointLat, cfg.pointLon, cfg.pointName); break;
    case K_ROUTE: {
      char pth[64];
      if (e.index < 0) snprintf(pth, sizeof(pth), "%s", GPX_PATH);
      else routes::path(routes::names[e.index], pth, sizeof(pth));
      selectRoute(pth);
      break;
    }
  }
}

// --- Téléphone (protocole v1.2) : bandeau de notification, écran d'appel, liste « Téléphone » ---------
static bool bannerOpen = false, callOpen = false, phoneMenuOpen = false, mediaOpen = false, pairOpen = false;
static bool pairHidden = false;  // écran d'appairage masqué (le code reste valable)
static int armedAction = -1;     // action de la liste Téléphone touchée une fois (2 appuis)
static uint32_t bannerUntil = 0;
static pg_dest::List phoneList;
static int armedContact = -1;  // favori touché une fois : un second appui dans les 4 s appelle
static uint32_t armedUntil = 0;

static void sendCallAction(uint8_t action, uint8_t index = 0) {
  uint8_t m[4];
  bleLinkNotify(m, bleBuildCallAction(m, action, index));
}

static void showBanner(const phone::Notif &n) {
  if (callOpen || destMenuOpen || phoneMenuOpen || mediaOpen || pairOpen || modalReset || mapPopOpen) return;  // pastille seulement
  pg_phone::drawBanner(scr(), n);
  bannerOpen = true;
  bannerUntil = millis() + 7000;
}

static void openCallScreen() {
  bannerOpen = phoneMenuOpen = destMenuOpen = mediaOpen = false;
  callOpen = true;
  pg_phone::drawCall(scr(), phone::callState, phone::callName, (millis() - phone::callSince) / 1000);
}

static void buildPhoneList() {
  using namespace pg_dest;
  List &l = phoneList;
  l.n = 0;
  l.top = l.acc = 0;
  {  // Bluetooth : chiffrement, appairage obligatoire, oubli des téléphones
    BleLinkInfo bi;
    bleLinkGetInfo(bi);
    l.add(K_SECTION, "BLUETOOTH");
    l.add(K_INFO, !bi.connected ? "Aucun téléphone connecté" : (bi.encrypted ? "Liaison chiffrée (appairé)" : "Liaison non chiffrée"));
    l.add(K_ACTION, "Appairage obligatoire", cfg.blePairReq ? "oui" : "non", 1);
    Entry &f = l.add(K_ACTION, "Oublier les téléphones appairés", armedAction == 2 ? "toucher encore" : "2 appuis", 2);
    f.active = armedAction == 2;
  }
  l.add(K_SECTION, "MUSIQUE");
  if (phone::media.state == BLE_MEDIA_NONE) l.add(K_MEDIA, "Musique", "rien en cours");
  else l.add(K_MEDIA, phone::media.title[0] ? phone::media.title : "Musique",
             phone::media.state == BLE_MEDIA_PLAYING ? "lecture" : "pause");
  l.add(K_SECTION, "FAVORIS · 2 APPUIS POUR APPELER");
  if (phone::contactN == 0) l.add(K_INFO, "Aucun favori (appli BLE-Companion)");
  for (int i = 0; i < phone::contactN; i++) {
    Entry &e = l.add(K_CONTACT, phone::contacts[i].name, i == armedContact ? "appeler ?" : phone::contacts[i].number, i);
    e.active = i == armedContact;
  }
  l.add(K_SECTION, "DERNIÈRES NOTIFICATIONS");
  if (phone::notifN == 0) l.add(K_INFO, "Aucune notification");
  for (int i = 0; i < phone::notifN; i++) {
    const phone::Notif &n = phone::notifs[i];
    char lab[80], tag[14];
    snprintf(lab, sizeof(lab), "%s%s%s", n.title, n.title[0] && n.text[0] ? " : " : "", n.text);
    uint32_t m = (millis() - n.at) / 60000;
    if (m < 1) snprintf(tag, sizeof(tag), "maintenant");
    else if (m < 60) snprintf(tag, sizeof(tag), "%lu min", (unsigned long)m);
    else snprintf(tag, sizeof(tag), "%lu h", (unsigned long)(m / 60));
    l.add(K_NOTIF, lab, tag, i);
  }
}

static void openMedia() {
  bannerOpen = phoneMenuOpen = destMenuOpen = false;
  mediaOpen = true;
  pg_media::draw(scr(), phone::media);
}

static void openPhoneMenu() {
  bannerOpen = destMenuOpen = mediaOpen = false;
  phone::unread = 0;
  armedContact = -1;
  buildPhoneList();
  BleLinkInfo bi;
  bleLinkGetInfo(bi);
  pg_dest::draw(scr(), phoneList, bi.connected ? "téléphone connecté" : "téléphone non connecté", "TÉLÉPHONE");
  phoneMenuOpen = true;
}

// À chaque tour : fin du bandeau, durée de l'appel, favori « armé » expiré
// --- Guidage (v1.3) : la page Direction (1) devient la page de guidage tant que le téléphone guide ---
static bool overlayOpen() {
  return modalReset || destMenuOpen || bannerOpen || callOpen || phoneMenuOpen || mediaOpen || pairOpen || mapPopOpen;
}

static void navRedraw() {  // contenu seulement (le cadre est dessiné par enterPage)
  if (page != 1 || !phone::navActive || overlayOpen()) return;
  pg_nav::drawContent(scr(), phone::nav, phone::haveIcon() ? phone::iconBits : nullptr);
}

static void gotoPage(int p);

static void navSet(const BleNav &n) {
  bool was = phone::navActive;
  phone::nav = n;
  phone::navActive = n.active;
  phone::navAt = millis();
  if (!was && n.active) {  // début du guidage : on passe sur la page de guidage depuis le compteur
    if (page == 0 && !overlayOpen()) gotoPage(1);
    else if (page == 1) pageDirty = true;
  } else if (was && !n.active) {
    if (page == 1) pageDirty = true;
  } else {
    navRedraw();
  }
}

// Météo à destination : demandée au téléphone quand la destination change (plus de 1 km) ou toutes les 20 min
static void weatherTick(uint32_t now) {
  static uint32_t connectedAt = 0, lastReq = 0;
  static double reqLat = 0, reqLon = 0;
  BleLinkInfo bi;
  bleLinkGetInfo(bi);
  if (!bi.connected) {
    connectedAt = 0;
    lastReq = 0;
    return;
  }
  if (!connectedAt) connectedAt = now | 1;
  if (now - connectedAt < 6000 || !destValid) return;  // laisser le téléphone s'abonner aux réponses
  bool moved = !lastReq || distanceM(reqLat, reqLon, destLat, destLon) > 1000;
  if (!moved && now - lastReq < 20UL * 60 * 1000) return;
  uint8_t m[10];
  bleLinkNotify(m, bleBuildWeatherReq(m, destLat, destLon));
  if (moved) phone::wxAt[BLE_WX_DEST] = 0;  // l'ancienne météo de destination ne vaut plus
  lastReq = now | 1;
  reqLat = destLat;
  reqLon = destLon;
}

static void phoneTick(uint32_t now) {
  {  // appairage : code affiché tant qu'il est en cours, puis résultat en bandeau
    BleLinkInfo bi;
    bleLinkGetInfo(bi);
    if (bi.passkey && !pairOpen && !pairHidden && !callOpen) {
      bannerOpen = phoneMenuOpen = destMenuOpen = mediaOpen = false;
      pairOpen = true;
      pg_phone::drawPair(scr(), bi.passkey);
    } else if (!bi.passkey && (pairOpen || pairHidden)) {
      pairHidden = false;
      if (pairOpen) {
        pairOpen = false;
        pageDirty = true;
      }
    }
    static uint8_t pending = 0;  // résultat à montrer une fois la page redessinée
    if (uint8_t r = bleLinkTakePairResult()) pending = r;
    if (pending && !pageDirty && !overlayOpen()) {
      uint8_t r = pending;
      pending = 0;
      phone::Notif n;
      n.kind = BLE_NOTIF_OTHER;
      snprintf(n.app, sizeof(n.app), "Bluetooth");
      snprintf(n.title, sizeof(n.title), r == 1 ? "Téléphone appairé" : "Appairage échoué");
      snprintf(n.text, sizeof(n.text), r == 1 ? "La liaison est chiffrée." : "Code faux ou refusé : réessaie depuis le téléphone.");
      showBanner(n);
    }
  }
  if (phone::navActive) {  // téléphone perdu : plus de guidage
    BleLinkInfo bi;
    bleLinkGetInfo(bi);
    if (!bi.connected) {
      BleNav off;
      navSet(off);
    }
  }
  if (bannerOpen && (int32_t)(now - bannerUntil) > 0) {
    bannerOpen = false;
    pageDirty = true;
  }
  static uint32_t lastSec = 0;
  if (callOpen && phone::callState == BLE_CALL_ACTIVE && now - lastSec >= 1000) {
    lastSec = now;
    pg_phone::drawCallTimer(scr(), (now - phone::callSince) / 1000);
  }
  if ((armedContact >= 0 || armedAction >= 0) && (int32_t)(now - armedUntil) > 0) {
    armedContact = -1;
    armedAction = -1;
    if (phoneMenuOpen) {
      int top = phoneList.top;
      buildPhoneList();
      phoneList.top = top;
      pg_dest::drawRows(scr(), phoneList);
    }
  }
}

// Toucher pendant un affichage « téléphone » ; true si l'évènement est consommé
static bool phoneTouch(TouchEvent e, int x, int y) {
  if (pairOpen) {
    if (e == TE_TAP) {
      pairOpen = false;
      pairHidden = true;
      pageDirty = true;
    }
    return true;
  }
  if (mediaOpen && !callOpen) {
    if (e == TE_TAP) {
      int h = pg_media::hit(x, y);
      static const uint8_t act[] = {0, BLE_MEDIA_PREV, BLE_MEDIA_PLAYPAUSE, BLE_MEDIA_NEXT};
      if (h >= 1 && h <= 3) {
        uint8_t m[3];
        bleLinkNotify(m, bleBuildMediaAction(m, act[h]));  // l'écran se redessine quand le téléphone répond (MEDIA)
      } else if (h == 4) {
        mediaOpen = false;
        pageDirty = true;
      }
    }
    return true;
  }
  if (callOpen) {
    if (e == TE_TAP) {
      int h = pg_phone::callHit(x, y);
      if (h == 1) sendCallAction(BLE_ACT_REJECT);  // refuser ou raccrocher ; l'écran se ferme sur l'état « rien »
      else if (h == 2 && phone::callState == BLE_CALL_RINGING) sendCallAction(BLE_ACT_ANSWER);
      else if (h == 2) {  // Masquer : retour au tableau de bord, pastille APPEL dans la barre d'état
        callOpen = false;
        pageDirty = true;
      }
    }
    return true;
  }
  if (bannerOpen) {
    if (e == TE_TAP) {
      bannerOpen = false;
      if (pg_phone::bannerHit(x, y)) openPhoneMenu();
      else pageDirty = true;
    }
    return e == TE_TAP;
  }
  if (phoneMenuOpen) {
    if (e == TE_DRAG) {
      if (pg_dest::drag(phoneList, touch.dy)) pg_dest::drawRows(scr(), phoneList);
    } else if (e == TE_TAP) {
      int r = pg_dest::hit(phoneList, x, y);
      if (r == -1) {
        phoneMenuOpen = false;
        pageDirty = true;
      } else if (r >= 0 && phoneList.e[r].kind == pg_dest::K_MEDIA) {
        openMedia();
      } else if (r >= 0 && phoneList.e[r].kind == pg_dest::K_ACTION) {
        int a = phoneList.e[r].index, top = phoneList.top;
        if (a == 1) {  // appairage obligatoire : oui / non
          cfg.blePairReq = !cfg.blePairReq;
          cfg.save();
          bleLinkSetRequired(cfg.blePairReq);
          armedAction = -1;
        } else if (a == 2 && armedAction == 2) {
          bleLinkForgetBonds();
          armedAction = -1;
        } else {
          armedAction = a;
          armedUntil = millis() + 4000;
        }
        buildPhoneList();
        phoneList.top = top;
        pg_dest::drawRows(scr(), phoneList);
      } else if (r >= 0 && phoneList.e[r].kind == pg_dest::K_CONTACT) {
        int i = phoneList.e[r].index;
        if (armedContact == i) {  // second appui : on appelle
          sendCallAction(BLE_ACT_DIAL, (uint8_t)i);
          armedContact = -1;
          phoneMenuOpen = false;
          pageDirty = true;
        } else {
          armedContact = i;
          armedUntil = millis() + 4000;
          int top = phoneList.top;
          buildPhoneList();
          phoneList.top = top;
          pg_dest::drawRows(scr(), phoneList);
        }
      }
    }
    return true;
  }
  // barre d'état touchée : appel masqué -> écran d'appel ; sinon liste « Téléphone »
  if (e == TE_TAP && y < 20 && !destMenuOpen && !modalReset && !mapPopOpen) {
    if (phone::callState != BLE_CALL_IDLE) openCallScreen();
    else openPhoneMenu();
    return true;
  }
  return false;
}

// --- Messages du téléphone (protocole v1.1) : destination, lieux, traces GPX ---
static void gotoPage(int p);

static void handlePhoneMessages() {
  BleMsg m;
  int guard = 0;
  while (guard++ < 8 && bleLinkPollMsg(m)) {  // quelques messages par tour : l'écran reste fluide
    if (m.len < 2 || m.data[1] > m.len - 2) continue;
    const uint8_t *p = m.data + 2;
    size_t n = m.data[1];
    switch (m.data[0]) {
      case BLE_MSG_DEST: {
        BleDest d;
        if (!bleParseDest(p, n, d)) break;
        chooseDest(DM_POINT, d.lat, d.lon, d.name[0] ? d.name : "point du téléphone");
        Serial.printf("[ble] destination : %s\n", cfg.pointName);
        gotoPage(1);  // page Direction : on voit tout de suite la distance et le cap
        break;
      }
      case BLE_MSG_PLACE: {
        BlePlace pl;
        if (bleParsePlace(p, n, pl) && places::receive(pl) && destMenuOpen) openDestMenu();
        break;
      }
      case BLE_MSG_FILE_BEGIN: {
        BleFileBegin b;
        if (!bleParseFileBegin(p, n, b)) break;
        int st = routes::begin(b, sdOk);
        if (st >= 0) {
          uint8_t ack[4];
          bleLinkNotify(ack, bleBuildFileAck(ack, b.id, (uint8_t)st));
        }
        break;
      }
      case BLE_MSG_FILE_DATA: {
        uint8_t id;
        uint32_t off;
        const uint8_t *d;
        size_t dn;
        if (bleParseFileData(p, n, id, off, d, dn)) routes::data(id, off, d, dn);
        break;
      }
      case BLE_MSG_NOTIFY: {
        BleNotify nt;
        if (!bleParseNotify(p, n, nt)) break;
        const phone::Notif &x = phone::addNotif(nt, millis());
        Serial.printf("[ble] notification : %s / %s\n", x.app, x.title);
        showBanner(x);
        if (phoneMenuOpen) openPhoneMenu();
        break;
      }
      case BLE_MSG_CALL: {
        BleCall c;
        if (!bleParseCall(p, n, c)) break;
        uint8_t before = phone::callState;
        phone::setCall(c, millis());
        if (c.state == BLE_CALL_IDLE) {
          if (callOpen) {
            callOpen = false;
            pageDirty = true;
          }
        } else if (c.state != before || callOpen) {
          openCallScreen();  // sonnerie, appel décroché (ici ou sur le téléphone)
        }
        break;
      }
      case BLE_MSG_NAV: {
        BleNav nv;
        if (bleParseNav(p, n, nv)) navSet(nv);
        break;
      }
      case BLE_MSG_NAV_ICON: {
        uint16_t id;
        if (bleParseNavIcon(p, n, id, phone::iconBits)) {
          phone::iconId = id;
          navRedraw();
        }
        break;
      }
      case BLE_MSG_MEDIA: {
        BleMedia md;
        if (!bleParseMedia(p, n, md)) break;
        phone::media = md;
        if (mediaOpen && !callOpen) pg_media::draw(scr(), md);
        else if (phoneMenuOpen) openPhoneMenu();
        break;
      }
      case BLE_MSG_WEATHER: {
        BleWeather w;
        if (!bleParseWeather(p, n, w)) break;
        phone::wx[w.where] = w;
        phone::wxAt[w.where] = millis() | 1;
        Serial.printf("[ble] météo %s : %.1f °C, code %u, vent %u km/h de %u°\n", w.where ? "dest." : "ici", w.tempC, w.code,
                      w.windKmh, w.windFrom);
        break;
      }
      case BLE_MSG_PHONE_STATUS: {
        BlePhoneStatus ps;
        if (bleParsePhoneStatus(p, n, ps)) {
          phone::battery = ps.battery == 255 ? -1 : ps.battery;
          phone::charging = ps.charging;
        }
        break;
      }
      case BLE_MSG_CONTACT: {
        BleContact k;
        if (bleParseContact(p, n, k) && phone::receiveContact(k) && phoneMenuOpen) openPhoneMenu();
        break;
      }
#ifdef BOARD_HAS_OTA
      case BLE_MSG_WIFI: {  // réseau Wi-Fi envoyé par l'appli (mises à jour, transfert)
        BleWifi w;
        if (!bleParseWifi(p, n, w)) break;
        uint8_t ack[3];
        if (!m.enc) {  // mot de passe : seulement sur une liaison chiffrée (téléphone appairé)
          bleLinkNotify(ack, bleBuildWifiAck(ack, BLE_WIFI_ACK_NEED_PAIRING));
          Serial.println("[ble] réseau Wi-Fi refusé : liaison non chiffrée");
          break;
        }
        wnet::store(w.ssid, w.pass);
        bleLinkNotify(ack, bleBuildWifiAck(ack, BLE_WIFI_ACK_OK));
        Serial.printf("[ble] réseau Wi-Fi reçu : %s\n", w.ssid);
        if (page == 5) sys::draw();
        break;
      }
#endif
      case BLE_MSG_FILE_END: {
        if (n < 1) break;
        char name[BLE_NAME_MAX + 1];
        int st = routes::end(p[0], name, sizeof(name));
        uint8_t ack[4];
        bleLinkNotify(ack, bleBuildFileAck(ack, p[0], (uint8_t)st));
        if (st == BLE_FILE_OK) {  // nouvelle trace : suivie tout de suite, affichée sur la carte
          char pth[64];
          routes::path(name, pth, sizeof(pth));
          if (selectRoute(pth)) gotoPage(2);
        }
        break;
      }
    }
  }
}

// --- Vitesse filtrée (anti-dérive GPS à l'arrêt) ---
static float speedKmh = 0;
static bool speedMoving = false;
static uint32_t speedAboveSince = 0, speedLastMs = 0;

static void updateSpeed(uint32_t now) {
  float raw = fix.speedValid ? fix.kmh : 0;
  if (!speedMoving) {
    bool good = fix.valid && posSel.qualityOk(fix, SPEED_MIN_SATS, SPEED_HDOP_MAX, SPEED_ACC_MAX_M);
    if (good && raw >= SPEED_START_KMH) {
      if (speedAboveSince == 0) speedAboveSince = now;
      if (now - speedAboveSince >= SPEED_START_MS) {
        speedMoving = true;
        speedKmh = raw;
      }
    } else {
      speedAboveSince = 0;
    }
    if (!speedMoving) speedKmh = 0;
  } else if (raw < SPEED_STOP_KMH) {
    speedMoving = false;
    speedAboveSince = 0;
    speedKmh = 0;
  } else {
    float alpha = 1.0f - expf(-(float)(now - speedLastMs) / SPEED_TAU_MS);
    speedKmh += alpha * (raw - speedKmh);
  }
  speedLastMs = now;
}

// --- Échelle adaptative de la jauge ---
static int gaugeMax = GAUGE_MIN_MAX;  // ajusté dans setup() d'après les réglages
static uint32_t belowSince = 0;
static float needleKmh = 0;

static void updateGaugeScale(float kmh, uint32_t now) {
  if (gaugeMax < cfg.gaugeMin) gaugeMax = cfg.gaugeMin;
  if (kmh > gaugeMax) {
    // Montée immédiate au palier juste au-dessus
    int m = ((int)ceilf(kmh / GAUGE_STEP)) * GAUGE_STEP;
    gaugeMax = m < cfg.gaugeMin ? cfg.gaugeMin : m;
    belowSince = 0;
    return;
  }
  // Descente d'un cran seulement après un moment nettement sous le palier inférieur
  if (gaugeMax > cfg.gaugeMin && kmh < (gaugeMax - GAUGE_STEP) * GAUGE_DOWN_RATIO) {
    if (belowSince == 0) {
      belowSince = now;
    } else if (now - belowSince >= GAUGE_DOWN_MS) {
      gaugeMax -= GAUGE_STEP;
      belowSince = now;
    }
  } else {
    belowSince = 0;
  }
}

// --- Sprite : 16 bits, sinon 8 bits si la mémoire manque ---
static bool makeSprite(int w, int h) {
  band.deleteSprite();
  spr.deleteSprite();
  spr.setAttribute(PSRAM_ENABLE, false);  // RAM interne : plus rapide que la PSRAM (cartes qui en ont)
  spr.setColorDepth(16);
  if (spr.createSprite(w, h) != nullptr) return true;
  spr.setColorDepth(8);
  return spr.createSprite(w, h) != nullptr;
}

// --- Barre d'état ---
static void drawStatusBar(bool force = false) {
  static char cache[96];
  hud::Status st = currentStatus();
  char key[96];
  snprintf(key, sizeof(key), "%d|%d|%d|%s|%d|%s|%d|%d|%d|%d|%d|%s|%u", st.sats, st.fix, st.rec, st.clock, st.bars, st.info,
           st.batt, st.unread, st.inCall, st.phoneBatt, st.phoneChg, st.navDist, st.navIcon ? phone::iconId : 0u);
  if (!force && strcmp(key, cache) == 0) return;
  strcpy(cache, key);
  hud::statusBar(scr(), st);
}

// =====================================================================
// Page 0 : compteur (jauge + tuiles)
// =====================================================================
static bool glowOn = true;        // halo de l'arc : désactivé si l'image prend trop de temps
static bool frameForce = true;    // forcer le prochain dessin (changement de page)
static uint32_t slowFrames = 0;

static void drawDial(int maxKmh, float needle, int shownKmh) {
  static float lastNeedle = -1, lastSeen = -1;
  static int lastMax = -1, lastShown = -1;
  if (!frameForce && fabsf(needle - lastNeedle) < 0.12f && maxKmh == lastMax && shownKmh == lastShown &&
      fabsf(trip.maxKmh - lastSeen) < 0.05f)
    return;
  lastNeedle = needle; lastMax = maxKmh; lastShown = shownKmh; lastSeen = trip.maxKmh;
  frameForce = false;

  uint32_t t0 = millis();
  gfx::Surf s = gfx::onSprite(spr, pg_gauge::SX, pg_gauge::SY);
  pg_gauge::draw(s, maxKmh, needle, shownKmh, trip.maxKmh, glowOn);
  spr.pushSprite(pg_gauge::SX, pg_gauge::SY);
  uint32_t dt = millis() - t0;
  if (dt > 55) {
    if (++slowFrames >= 8 && glowOn) {
      glowOn = false;
      Serial.println("Jauge lente : halo desactive");
    }
  } else if (slowFrames > 0) {
    slowFrames--;
  }
  static uint32_t lastPrint = 0;
  if (millis() - lastPrint > 3000) {
    lastPrint = millis();
    Serial.printf("jauge : %lu ms/image (halo %s)\n", (unsigned long)dt, glowOn ? "oui" : "non");
  }
}

// Tuiles : valeur redessinée seulement si le texte change
static char statCache[6][24];

static void drawStat(int slot, const char *value, const char *unit, uint16_t color = col::TXT) {
  char key[24];
  snprintf(key, sizeof(key), "%s|%s", value, unit);
  if (strcmp(key, statCache[slot]) == 0) return;
  strncpy(statCache[slot], key, sizeof(statCache[slot]) - 1);
  pg_gauge::drawTileValue(scr(), slot, value, unit, color);
}

static void drawStats() {
  char v[16];
  snprintf(v, sizeof(v), "%.1f", trip.distM / 1000.0);
  drawStat(0, v, "km");

  uint32_t sec = trip.movingMs / 1000;
  if (sec >= 3600)
    snprintf(v, sizeof(v), "%luh%02lu", (unsigned long)(sec / 3600), (unsigned long)((sec / 60) % 60));
  else
    snprintf(v, sizeof(v), "%02lu:%02lu", (unsigned long)(sec / 60), (unsigned long)(sec % 60));
  drawStat(1, v, sec >= 3600 ? "" : "min");

  snprintf(v, sizeof(v), "%d", (int)(trip.climbM + 0.5f));
  drawStat(2, v, "m");

  float avg = trip.movingMs > 0 ? (trip.distM / 1000.0) / (trip.movingMs / 3600000.0) : 0;
  snprintf(v, sizeof(v), "%.1f", avg);
  drawStat(3, v, "km/h");

  snprintf(v, sizeof(v), "%.1f", trip.maxKmh);
  drawStat(4, v, "km/h", trip.maxKmh > 0 ? col::TXT : col::SEC);

  if (fix.altValid) snprintf(v, sizeof(v), "%d", (int)(fix.alt + 0.5));
  else snprintf(v, sizeof(v), "--");
  drawStat(5, v, "m");
}

// =====================================================================
// Page 1 : direction
// =====================================================================
struct DirState {
  bool fix = false, haveDest = false;
  float heading = 0, bearing = 0, rel = 0;  // rel : -180..180, > 0 = à droite
  double distM = 0;
  const char *src = "boussole";
};

static DirState dirState() {
  DirState d;
  float kmh = currentKmh();
  d.fix = fix.valid;
  if (kmh >= COURSE_MIN_KMH && fix.courseValid) {
    d.heading = fix.course;
    d.src = "cap GPS";
  } else if (compass.ok() && compass.calibrated()) {
    d.heading = compass.heading(COMPASS_OFFSET_DEG, COMPASS_INVERT);
  }
  d.haveDest = d.fix && destValid;
  if (d.haveDest) {
    d.distM = distanceM(fix.lat, fix.lon, destLat, destLon);
    d.bearing = (float)bearingDeg(fix.lat, fix.lon, destLat, destLon);
    d.rel = pg_compass::norm360(d.bearing - d.heading + 180.0f) - 180.0f;
  }
  return d;
}

static void distStrings(const DirState &d, char *num, size_t n, const char *&unit) {
  if (!d.haveDest) { snprintf(num, n, "--"); unit = ""; }
  else if (d.distM < 1000) { snprintf(num, n, "%d", (int)d.distM); unit = "m"; }
  else if (d.distM < 10000) { snprintf(num, n, "%.1f", d.distM / 1000.0); unit = "km"; }
  else { snprintf(num, n, "%d", (int)(d.distM / 1000.0 + 0.5)); unit = "km"; }
}

// Direction d'où vient le vent, ici (< 0 : pas de météo récente)
static float windFromNow() {
  return phone::wxFresh(BLE_WX_HERE, millis()) ? (float)phone::wx[BLE_WX_HERE].windFrom : -1.0f;
}

static void drawCompass() {
  static float lastH = -999, lastB = -999, lastW = -999;
  static char lastNum[12];
  DirState d = dirState();
  char num[12];
  const char *unit;
  distStrings(d, num, sizeof(num), unit);
  float w = windFromNow();
  if (!frameForce && fabsf(d.heading - lastH) < 0.4f && fabsf(d.bearing - lastB) < 0.4f && strcmp(num, lastNum) == 0 &&
      w == lastW)
    return;
  lastH = d.heading; lastB = d.bearing; lastW = w; strcpy(lastNum, num);
  frameForce = false;
  gfx::Surf s = gfx::onSprite(spr, pg_compass::SX, pg_compass::SY);
  pg_compass::draw(s, d.heading, d.bearing, d.haveDest, num, unit, w);
  spr.pushSprite(pg_compass::SX, pg_compass::SY);
}

static char destCache[4][40];
static bool wxShowDest = false;  // tuile MÉTÉO : ici ou à destination (toucher la tuile)

// Tuiles MÉTÉO et VENT (seconde rangée de la page Direction)
static void drawWeatherTiles(const DirState &d) {
  const uint32_t now = millis();
  const bool destOk = phone::wxFresh(BLE_WX_DEST, now) && d.haveDest;
  const int wi = wxShowDest && destOk ? BLE_WX_DEST : BLE_WX_HERE;
  char v[12], s1[24], s2[24], key[40];
  if (phone::wxFresh(wi, now)) {
    const BleWeather &w = phone::wx[wi];
    snprintf(v, sizeof(v), "%d°", (int)lroundf(w.tempC));
    snprintf(s1, sizeof(s1), "%s", bleWeatherLabel(w.code));
    if (w.rainInH == 0) snprintf(s2, sizeof(s2), "il pleut");
    else if (w.rainInH <= 6) snprintf(s2, sizeof(s2), "pluie ~%d h", w.rainInH);
    else snprintf(s2, sizeof(s2), "sec 6 h");
  } else {
    snprintf(v, sizeof(v), "--");
    snprintf(s1, sizeof(s1), "via tél.");
    s2[0] = 0;
  }
  snprintf(key, sizeof(key), "%d%s|%s|%s", wi, v, s1, s2);
  if (strcmp(key, destCache[2]) != 0) {
    strcpy(destCache[2], key);
    pg_compass::tileLabel(scr(), 4, wi == BLE_WX_DEST ? "À DEST." : (destOk ? "MÉTÉO ›" : "MÉTÉO"), pg_compass::TILE2_Y);
    pg_compass::tileUpdate(scr(), 4, v, col::TXT, s1, s2, pg_compass::TILE2_Y);
  }
  // vent ici, par rapport au cap
  if (phone::wxFresh(BLE_WX_HERE, now)) {
    const BleWeather &w = phone::wx[BLE_WX_HERE];
    snprintf(v, sizeof(v), "%d", w.windKmh);
    float rel = pg_compass::norm360(w.windFrom - d.heading + 180.0f) - 180.0f;  // > 0 : vient de droite
    snprintf(s1, sizeof(s1), "%s", w.windKmh < 4 ? "calme" : fabsf(rel) <= 45 ? "de face" : fabsf(rel) >= 135 ? "dans le dos"
                                                         : rel > 0 ? "de droite" : "de gauche");
    snprintf(s2, sizeof(s2), "km/h · raf.%d", w.gustKmh);
  } else {
    snprintf(v, sizeof(v), "--");
    snprintf(s1, sizeof(s1), "via tél.");
    s2[0] = 0;
  }
  snprintf(key, sizeof(key), "%s|%s|%s", v, s1, s2);
  if (strcmp(key, destCache[3]) != 0) {
    strcpy(destCache[3], key);
    pg_compass::tileUpdate(scr(), 251, v, col::AMBER, s1, s2, pg_compass::TILE2_Y);
  }
}

static void drawDirectionTiles() {
  DirState d = dirState();
  char v[12], s1[24], s2[24], key[40];
  snprintf(v, sizeof(v), "%d°", (int)(d.heading + 0.5f) % 360);
  snprintf(key, sizeof(key), "%s|%s|%s", v, pg_compass::cardinalName(d.heading), d.src);
  if (strcmp(key, destCache[0]) != 0) {
    strcpy(destCache[0], key);
    pg_compass::tileUpdate(scr(), 4, v, col::TXT, pg_compass::cardinalName(d.heading), d.src);
  }
  if (d.haveDest) {
    snprintf(v, sizeof(v), "%d°", (int)(d.bearing + 0.5f) % 360);
    snprintf(s2, sizeof(s2), "%s %d°", d.rel >= 0 ? "droite" : "gauche", (int)(fabsf(d.rel) + 0.5f));
    strcpy(s1, pg_compass::cardinal16(d.bearing));
  } else {
    snprintf(v, sizeof(v), "--");
    s1[0] = '\0';
    snprintf(s2, sizeof(s2), d.fix ? "aucune dest." : "attente GPS");
  }
  snprintf(key, sizeof(key), "%s|%s|%s", v, s1, s2);
  if (strcmp(key, destCache[1]) != 0) {
    strcpy(destCache[1], key);
    pg_compass::tileUpdate(scr(), 251, v, d.haveDest ? col::ACCENT : col::SEC, s1, s2);
  }
  drawWeatherTiles(d);
}

// =====================================================================
// Trajet
// =====================================================================
static void updateTrip() {
  static uint32_t lastSeq = 0;
  if (!fix.valid || fix.seq == lastSeq) return;  // un seul traitement par nouvelle position
  lastSeq = fix.seq;
  uint32_t now = millis();
  float kmh = speedKmh;
  double lat = fix.lat, lon = fix.lon;

  if (trip.hasLast) {
    uint32_t dt = now - trip.lastTickMs;
    if (speedMoving) {
      double d = distanceM(trip.lastLat, trip.lastLon, lat, lon);
      if (d >= MIN_STEP_M) {
        trip.distM += d;
        trip.lastLat = lat;
        trip.lastLon = lon;
      }
      trip.movingMs += dt;
      if (kmh > trip.maxKmh) trip.maxKmh = kmh;
      if (fix.altValid) {  // dénivelé positif : lissage + hystérésis de 3 m
        float alt = fix.alt;
        if (!trip.hasAlt) { trip.hasAlt = true; trip.altFilt = trip.altRef = alt; }
        trip.altFilt += (alt - trip.altFilt) * 0.2f;
        if (trip.altFilt - trip.altRef >= 3.0f) { trip.climbM += trip.altFilt - trip.altRef; trip.altRef = trip.altFilt; }
        else if (trip.altFilt < trip.altRef) trip.altRef = trip.altFilt;
      }
    }
  } else {
    trip.lastLat = lat;
    trip.lastLon = lon;
    trip.hasLast = true;
  }
  trip.lastTickMs = now;
}

// =====================================================================
// Bouton BOOT
// =====================================================================
static void resetAll() {
  trip.reset();
  compass.resetCalibration();
  gaugeMax = cfg.gaugeMin;
  memset(statCache, 0, sizeof(statCache));
}

// --- Calibration du tactile : trois croix à toucher ---
static void drawCross(int x, int y, uint16_t c) {
  tft.drawLine(x - 12, y, x + 12, y, c);
  tft.drawLine(x, y - 12, x, y + 12, c);
  tft.drawCircle(x, y, 6, c);
}

static bool waitPress(int &rx, int &ry) {
  int a, b;
  while (!touch.readRaw(a, b)) {
    pollGps();
    delay(10);
  }
  long sx = 0, sy = 0;
  int n = 0;
  uint32_t t = millis();
  while (millis() - t < 350) {
    if (touch.readRaw(a, b)) {
      sx += a;
      sy += b;
      n++;
    }
    pollGps();
    delay(5);
  }
  while (touch.readRaw(a, b)) {
    pollGps();
    delay(10);
  }
  delay(150);
  if (n == 0) return false;
  rx = sx / n;
  ry = sy / n;
  return true;
}

static void enterPage();

static void touchCalibrate() {
  const int M = 20;
  const int px[3] = {M, 320 - M, 320 - M};
  const int py[3] = {M, M, 240 - M};
  int rx[3], ry[3];
  tft.fillScreen(col::BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextPadding(0);
  tft.setTextColor(col::WHITE, col::BG);
  tft.drawString("Calibration tactile", 160, 100, 4);
  tft.setTextColor(col::DIM, col::BG);
  tft.drawString("Touchez les croix", 160, 135, 2);
  for (int i = 0; i < 3; i++) {
    drawCross(px[i], py[i], col::ORANGE);
    while (!waitPress(rx[i], ry[i])) {
    }
    drawCross(px[i], py[i], col::BG);
  }
  touch.calibrate(rx[0], ry[0], rx[1], ry[1], rx[2], ry[2], M);
  {
    Preferences p;  // orientation de l'écran au moment de l'étalonnage
    p.begin("disp", false);
    p.putInt("cal", dispOrient());
    p.end();
  }
  Serial.printf("Tactile calibré : (%d,%d) (%d,%d) (%d,%d)\n", rx[0], ry[0], rx[1], ry[1], rx[2], ry[2]);
  pageDirty = true;
}

static void drawResetModal() {
  tft.fillRoundRect(30, 70, 260, 110, 10, col::TRACK);
  tft.drawRoundRect(30, 70, 260, 110, 10, col::TICK_MAJOR);
  tft.setTextDatum(MC_DATUM);
  tft.setTextPadding(0);
  tft.setTextColor(col::WHITE, col::TRACK);
  tft.drawString("Remettre a zero ?", 160, 95, 4);
  tft.fillRoundRect(45, 125, 110, 40, 6, col::BG);
  tft.setTextColor(col::WHITE, col::BG);
  tft.drawString("Annuler", 100, 145, 2);
  tft.fillRoundRect(165, 125, 110, 40, 6, col::ORANGE);
  tft.setTextColor(col::BG, col::ORANGE);
  tft.drawString("Remettre", 220, 145, 2);
}

static void handleTouch() {
  touch.dragMode = modalReset ? DRAG_NONE : (page == 2 ? DRAG_XY : (page == 3 ? (histSel >= 0 ? DRAG_XY : DRAG_Y) : DRAG_NONE));
  TouchEvent e = touch.poll(millis());
  if (e == TE_NONE) return;
  if (phoneTouch(e, touch.x, touch.y)) return;
  if (e == TE_DRAG) {
    if (destMenuOpen) {
      if (pg_dest::drag(destList, touch.dy)) pg_dest::drawRows(scr(), destList);
      return;
    }
    if (page == 2) {
      mapPopOpen = false;
      mapDrag(touch.dx, touch.dy);
    }
    else if (page == 3) {
      if (histSel >= 0) histCursorAt(touch.curX());
      else histDrag(touch.dy);
    }
    return;
  }
  if (destMenuOpen) {  // liste Destination : une ligne la valide, « Fermer » la ferme, glisser fait défiler
    if (e == TE_TAP) {
      int r = pg_dest::hit(destList, touch.x, touch.y);
      if (r != -2) {
        destMenuOpen = false;
        pageDirty = true;
        if (r >= 0) applyDestEntry(destList.e[r]);
      }
    }
    return;
  }
  if (mapPopOpen) {  // fenêtre d'appui long sur la carte
    if (e == TE_TAP) {
      int a = popHit(mapPopX, mapPopY, touch.x, touch.y);
      mapPopOpen = false;
      mapForce = true;
      if (a == 1) chooseDest(DM_POINT, mapPopLat, mapPopLon);
      else if (a == 2) setHome(mapPopLat, mapPopLon);
    }
    return;
  }
  if (page == 1 && !phone::navActive && e == TE_TAP && touch.x <= 70 && touch.y >= 146 && touch.y <= 206) {
    wxShowDest = !wxShowDest;  // tuile MÉTÉO : ici <-> destination
    destCache[2][0] = 0;
    drawDirectionTiles();
    return;
  }
  if (page == 1 && !phone::navActive && e == TE_TAP && touch.x >= 251 && touch.y >= 80 && touch.y <= 140) {  // case DEST
    openDestMenu();
    return;
  }
  if (modalReset) {
    if (e == TE_TAP && touch.y >= 120 && touch.y <= 170) {
      if (touch.x >= 165 && touch.x <= 275) {
        resetAll();
        modalReset = false;
        pageDirty = true;
      } else if (touch.x >= 45 && touch.x < 165) {
        modalReset = false;
        pageDirty = true;
      }
    }
    return;
  }
  // Détail d'un trajet : un glissé ramène à la liste au lieu de changer de page
  if (page == 3 && histSel >= 0 && (e == TE_SWIPE_L || e == TE_SWIPE_R)) {
    histBack();
    return;
  }
  if (e == TE_TAP && page == 3) {
    histTap(touch.x, touch.y);
    return;
  }
#ifdef BOARD_HAS_OTA
  if (e == TE_TAP && page == 5) {
    int a = sys::tap(touch.x, touch.y);
#ifdef ESPOS_APP
    if (a == sys::A_QUIT) {  // le trajet en cours est enregistré avant de partir
      logger.finish();
      espos::quit();
    }
#endif
    if (a == sys::A_FLIP) {  // orientation suivante : nouvel étalonnage
      dispIdx = (dispIdx + 1) % DISP_N;
      dispSave();
      dispApply();
      touchCalibrate();
      enterPage();
    }
    return;
  }
#endif
  if (e == TE_TAP && page == 4) {
    SettingsAction a = settingsTap(touch.x, touch.y);
    if (a == SA_CALIB_TOUCH) touchCalibrate();
    if (a == SA_POS_MODE) {
      startPhoneLinkIfNeeded();
      updatePosNote();
      drawSettingsRow(5);
    }
    if (a == SA_RESET_COMPASS) {
      compass.resetCalibration();
      settingsSetNote(6, "tournez la carte sur elle-même");
      drawSettingsRow(5);
    }
    return;
  }
  switch (e) {
    case TE_SWIPE_L:
      page = (page + 1) % NB_PAGES;
      pageDirty = true;
      break;
    case TE_SWIPE_R:
      page = (page + NB_PAGES - 1) % NB_PAGES;
      pageDirty = true;
      break;
    case TE_TAP:
#ifdef BOARD_HAS_OTA
      if (page == 2 && mapPrep && touch.x >= 228 && touch.y >= 184 && touch.y <= 222) {  // Terminer la préparation
        prepm::finish();
        break;
      }
#endif
      if (page == 2) {
        if (touch.x >= 268 && touch.y >= 80 && touch.y <= 166) mapZoomStep(touch.y < 122 ? +1 : -1);
        else if (mapPanned() && touch.x < 46 && touch.y >= 58 && touch.y <= 102) mapRecenter();
      }
      break;
    case TE_LONG:
      if (page <= 1) {
        modalReset = true;
        drawResetModal();
      } else if (page == 2) {  // appui long sur la carte : destination ou domicile ici
        mapPopOpen = true;
        mapPopX = touch.x;
        mapPopY = touch.y;
        mapScreenToLatLon(touch.x, touch.y, mapPopLat, mapPopLon);
        mapForce = true;
      }
      break;
    default:
      break;
  }
}

static void updateLogger(uint32_t now) {
  LogSample s;
  bool fixOk = fix.valid && fix.dateValid && fix.timeValid;
  if (fixOk) {
    s.epoch = epochFromDate(fix.year, fix.month, fix.day, fix.hour, fix.minute, fix.second);
    s.lat = fix.lat;
    s.lon = fix.lon;
    s.alt = fix.altValid ? fix.alt : 0;
    s.kmh = speedKmh;
    s.sats = fix.sats;
    s.hdop = fix.hdopValid ? fix.hdop : 0;
  }
  logger.update(now, cfg.logOn && sdOk, speedMoving, fixOk, s, cfg.tz);
}

static void handleButton() {
  static bool down = false;
  static uint32_t downMs = 0;
  bool pressed = digitalRead(BUTTON_PIN) == LOW;
  if (pressed && !down) {
    down = true;
    downMs = millis();
  } else if (!pressed && down) {
    down = false;
    uint32_t held = millis() - downMs;
    if (held > 4000) {
      touchCalibrate();  // appui très long : recalibrer le tactile
    } else if (held > 1000) {
      if (page == 2) {
        mapCycleZoom();  // sur la carte : appui long = changer de zoom
      } else {
        resetAll();
      }
    } else if (held > 30) {
      page = (page + 1) % NB_PAGES;
      pageDirty = true;
    }
  }
}

// =====================================================================
// Pages
// =====================================================================
static void enterPage() {
#ifdef BOARD_HAS_OTA
  if (prevPage == 5 && page != 5) sys::leave();  // Wi-Fi coupé en quittant la page Système
#endif
  prevPage = page;
  modalReset = false;
  destMenuOpen = false;
  mapPopOpen = false;
  bannerOpen = false;
  phoneMenuOpen = false;
  mediaOpen = false;
  tft.fillScreen(col::BG);
  frameForce = true;
  if (page == 0) {
    sprOk = makeSprite(pg_gauge::SW, pg_gauge::SH);
  } else if (page == 1) {
    sprOk = makeSprite(pg_compass::SW, pg_compass::SH);
  } else if (page == 2) {
    spr.deleteSprite();
    band.deleteSprite();
    band.setColorDepth(16);
    band.setAttribute(PSRAM_ENABLE, false);
    sprOk = band.createSprite(320, BAND_H) != nullptr;
    mapEnter();
  } else {  // trajets, réglages : dessin direct, pas de sprite
    spr.deleteSprite();
    band.deleteSprite();
    sprOk = false;
  }
  memset(statCache, 0, sizeof(statCache));
  memset(destCache, 0, sizeof(destCache));

  drawStatusBar(true);
  if (page == 0) pg_gauge::drawTileFrames(scr());
  if (page == 1 && phone::navActive) {  // page de guidage
    pg_nav::drawFrame(scr());
    pg_nav::drawContent(scr(), phone::nav, phone::haveIcon() ? phone::iconBits : nullptr);
  } else if (page == 1) {
    pg_compass::tile(scr(), 4, "CAP", "", col::TXT, "", "");
    pg_compass::tile(scr(), 251, "DEST.", "", col::ACCENT, "", "");
    pg_compass::tile(scr(), 4, "MÉTÉO", "", col::TXT, "", "", pg_compass::TILE2_Y);
    pg_compass::tile(scr(), 251, "VENT", "", col::AMBER, "", "", pg_compass::TILE2_Y);
  }
  if (page <= 1) hud::pageDots(scr(), page, NB_PAGES);
  if (page == 3) histEnter();
  if (page == 4) settingsEnter();
#ifdef BOARD_HAS_OTA
  if (page == 5) {
    sys::enter();
    hud::pageDots(scr(), 5, NB_PAGES);
  }
#endif
  if (!sprOk && page < 3) {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(col::ORANGE, col::BG);
    tft.drawString("Memoire insuffisante", 160, 120, 4);
  }
  pageDirty = false;
  if (callOpen) openCallScreen();  // appel en cours : l'écran d'appel reste par-dessus
  else if (pairOpen) {             // appairage en cours : le code reste affiché
    BleLinkInfo bi;
    bleLinkGetInfo(bi);
    if (bi.passkey) pg_phone::drawPair(scr(), bi.passkey);
    else pairOpen = false;
  }
}

static void gotoPage(int p) {
  destMenuOpen = false;
  mapPopOpen = false;
  modalReset = false;
  page = p;
  enterPage();
}

static float currentKmh() {
  return speedKmh;
}

static void renderFrame(uint32_t now) {
  if (!sprOk) return;
  float kmh = currentKmh();

  if (page == 2) {
    renderMapPage(now);
  } else if (page == 0) {
    updateGaugeScale(kmh, now);
    needleKmh += (kmh - needleKmh) * 0.3f;  // lissage de l'aiguille
    if (fabsf(kmh - needleKmh) < 0.05f) needleKmh = kmh;
    drawDial(gaugeMax, needleKmh, (int)(kmh + 0.5f));
  } else if (!phone::navActive) {  // page de guidage : redessinée à chaque message NAV seulement
    drawCompass();
  }
}

static void renderSlow() {
  static uint32_t lastBatt = 0;
  if (lastBatt == 0 || millis() - lastBatt > 10000) {
    lastBatt = millis() | 1;
    battPct = boardBatteryPercent();
  }
  updatePosNote();
  if (page != 2 || !sdOk) drawStatusBar();
  if (page == 0) drawStats();
  else if (page == 1 && !phone::navActive) drawDirectionTiles();
  else if (page == 4) settingsRefresh();
}

void setup() {
  Serial.begin(115200);
#ifdef ESPOS_APP
  espos::begin();  // avant tout le reste : même après un plantage, la carte revient à EspOS
#endif
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  cfg.load();
#ifdef BOARD_HAS_OTA
  fwup::begin();
  Serial.printf("BikeCopilot %s\n", BC_FW_VERSION);
#endif
  gaugeMax = cfg.gaugeMin;

  boardBegin();  // bus I2C, reset de l'écran… (propre à la carte)
  tft.init();
  tft.setRotation(TFT_ROTATION);  // paysage 320x240
  int calOrient;
  {
    Preferences p;
    p.begin("disp", true);
    dispIdx = p.getInt("oi", DISP_MADCTL_DEFAULT);
    if (dispIdx < 0 || dispIdx >= DISP_N) dispIdx = DISP_MADCTL_DEFAULT;
    calOrient = p.getInt("cal", -1);
    p.end();
  }
  dispApply();  // orientation forcée / retournée pour les dalles qui en ont besoin
  tft.fillScreen(col::BG);

  gpsPort.begin(GPS_SERIAL, GPS_RX_PIN, GPS_TX_PIN, GPS_BAUD, GPS_RATE_HZ);

  sdOk = boardSdBegin();
  Serial.printf("Carte SD : %s\n", sdOk ? "OK" : "absente");
  places::load();
  phone::loadContacts();
  if (sdOk) routes::scan();
  if (sdOk && (track.load(cfg.routePath) || track.load(GPX_PATH))) {
    Serial.printf("Trace GPX : %d points, %.1f km\n", track.count(), track.totalM() / 1000.0f);
  }
  updateDestination();
  if (sdOk) {
    logger.begin();
    tripsRebuildIndex();
  }
  bool c = compass.begin();
  Serial.printf("Boussole : %s\n", compass.name());

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(col::WHITE, col::BG);
  tft.drawString(c ? "Boussole OK" : "Boussole absente", 10, 10, 2);
  tft.drawString(sdOk ? "Carte SD OK" : "Carte SD absente", 10, 30, 2);
  delay(800);

  startPhoneLinkIfNeeded();
  boardTouchBegin();
  touch.begin(boardTouchRead, 320, 240);
  // Étalonnage absent, ou fait avec une autre orientation de l'écran : à refaire
  if (!touch.calibrated() || (calOrient >= 0 && calOrient != dispOrient())) touchCalibrate();
}

void loop() {
  static uint32_t lastFrame = 0, lastSlow = 0, lastCompass = 0;

  pollGps();
  if (fix.valid) {  // mémorise la dernière position connue
    lastFixOk = true;
    lastFixLat = fix.lat;
    lastFixLon = fix.lon;
  }
  updateSpeed(millis());
  updateTrip();
  updateLogger(millis());
  if (compass.ok() && millis() - lastCompass >= 20) {  // 50 Hz max
    lastCompass = millis();
    compass.update();
  }
  handleButton();
  handlePhoneMessages();
  phoneTick(millis());
  weatherTick(millis());
  {
    phone::Notif tn;
    if (rc::tick(millis(), tn)) showBanner(tn);
  }
#ifdef BOARD_HAS_OTA
  fwup::tick(millis());
  if (page == 5) sys::loop();
  prepm::loop(millis());
#endif
  handleTouch();

  uint32_t now = millis();
  if (mapThemeUpdate(now)) {  // thème de la carte changé (réglage ou luminosité) : autres tuiles
    Serial.printf("Thème de la carte : %s (lum. %d)\n", mapLight ? "clair" : "sombre", ldrRaw);
    mapUseTheme(mapLight);
  }
  if (pageDirty) {
    enterPage();
    renderSlow();
  }
  // fenêtre ouverte (confirmation, liste, bandeau, appel) : on ne redessine pas dessous
  if (modalReset || destMenuOpen || bannerOpen || callOpen || phoneMenuOpen || mediaOpen || pairOpen) return;
  if (now - lastFrame >= 40) {  // ~25 images/s
    lastFrame = now;
    renderFrame(now);
  }
  if (now - lastSlow >= 500) {
    lastSlow = now;
    renderSlow();
  }
}
