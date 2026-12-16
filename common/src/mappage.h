#pragma once
// Page carte : tuiles OSM (SD), trace GPX, position, bandeau "prochain virage".
//
// La carte est composée par bandes horizontales de 18 lignes dans un petit sprite
// (320x18, ~11 Ko) : on y lit les lignes de tuiles sur la SD, on dessine la trace et les
// éléments d'interface par-dessus, puis on envoie la bande à l'écran. Pas de scintillement
// et pas besoin d'un tampon plein écran (trop gros pour la mémoire de l'ESP32).
//
// Ce fichier est inclus par main.cpp, après la définition de tft, fix, compass, col::, destLat/destLon,
// sdOk (carte SD montée), mapLight, currentKmh() et pollGps().
#include "sdfs.h"
#include <SPI.h>
#include "tiles.h"
#include "track.h"
#include "page_map.h"
#include "tileprep.h"

TFT_eSprite band(&tft);
TileCache tiles;
Track track;

static int mapZoomIdx = MAP_ZDEF;
static bool mapShownLight = false;  // les tuiles affichées sont-elles celles du thème clair ?
static int tcState = 0;             // centre des tuiles : 0 pas encore calculé, 1 trouvé, 2 absent
static bool zoomAvail[MAP_NZ] = {false, false, false, false, false, false, false, true, true, true};  // sans SD : 15 à 17
static_assert(MAP_NZ == 10, "zoomAvail : une valeur par zoom de MAP_ZOOMS");
static float panX = 0, panY = 0;  // décalage de la vue par rapport à la position (pixels au zoom courant)
static uint32_t lastPanMs = 0;
static int projZ = -1;
static bool mapForce = true;
static bool noFixShown = false;
static int32_t lastOx = 0, lastOy = 0;
static int lastZ = 0;
static uint32_t lastMapMs = 0;
static char lastKey[192];
static float lastHeading = 0;

// Mode Préparation (cartes avec Wi-Fi, voir tiledl.h) : tous les zooms permis, pas de retour automatique sur la
// position, centre sur la destination, et après chaque image les tuiles visibles absentes de la SD sont
// passées à mapPrepHook. L'état affiché en bas de la carte vient de mapPrepView.
static bool mapPrep = false;
static void (*mapPrepHook)(const prep::TileXY *t, int n) = nullptr;
static MapPrepView mapPrepView;

static void mapMessage(const char *msg, uint16_t color) {
  tft.fillRect(0, 20, 320, 206, col::BG);
  Surf s = onScreen(tft, col::BG);
  text(s, FONT_B17, 160, 125, msg, color, AL_C);
  hud::pageDots(s, MAP_PAGE_IDX, NB_PAGES);
}

static float navHeading(float kmh) {
  if (kmh >= COURSE_MIN_KMH && fix.courseValid)
    lastHeading = fix.course;
  else if (compass.ok() && compass.calibrated())
    lastHeading = compass.heading(COMPASS_OFFSET_DEG, COMPASS_INVERT);
  return lastHeading;
}

static void mapSetZoom(int n) {
  float k = powf(2.0f, (float)(MAP_ZOOMS[n] - MAP_ZOOMS[mapZoomIdx]));
  panX *= k;
  panY *= k;
  mapZoomIdx = n;
  mapForce = true;
}

static int mapNextZoom(int d) {
  for (int n = mapZoomIdx + d; n >= 0 && n < MAP_NZ; n += d)
    if (zoomAvail[n]) return n;
  return -1;
}

static void mapCycleZoom() {
  int n = mapNextZoom(+1);
  if (n < 0) {  // retour au plus petit zoom disponible
    n = 0;
    while (n < MAP_NZ - 1 && !zoomAvail[n]) n++;
  }
  mapSetZoom(n);
}

static void mapZoomStep(int d) {
  int n = mapNextZoom(d);
  if (n >= 0) mapSetZoom(n);
}

static void mapDrag(int dx, int dy) {
  panX -= dx;
  panY -= dy;
  lastPanMs = millis();
}

static bool mapPanned() { return fabsf(panX) > 0.5f || fabsf(panY) > 0.5f; }

static void mapRecenter() {
  panX = panY = 0;
  mapForce = true;
}

static bool tilesNone = false;  // aucun dossier de tuiles utilisable sur la SD
static char tilesRoot[64] = "";  // sans tuiles : début du contenu de la racine (diagnostic affiché sur la carte)

// Dossier présent ? (ouverture + isDirectory : plus sûr que exists() selon les versions et les bus)
static bool sdIsDir(const char *path) {
  File f = SDFS.open(path);
  bool ok = f && f.isDirectory();
  if (f) f.close();
  return ok;
}

// Diagnostic : noms à la racine de la SD, lus directement (readdir, sans ouvrir chaque entrée), et résultat de
// stat() sur /tiles_dark ; journal série complet, résumé dans tilesRoot.
static void sdListRoot() {
  tilesRoot[0] = 0;
  DIR *r = opendir(SDFS_MOUNT);
  if (!r) {
    snprintf(tilesRoot, sizeof(tilesRoot), "racine illisible (errno %d)", errno);
    Serial.printf("[carte] racine de la SD illisible, errno %d\n", errno);
    return;
  }
  int n = 0;
  Serial.print("[carte] racine de la SD :");
  while (struct dirent *e = readdir(r)) {
    const bool dir = e->d_type == DT_DIR;
    Serial.printf(" %s%s", e->d_name, dir ? "/" : "");
    size_t l = strlen(tilesRoot);
    if (l + strlen(e->d_name) + 4 < sizeof(tilesRoot))
      snprintf(tilesRoot + l, sizeof(tilesRoot) - l, "%s%s%s", n ? ", " : "", e->d_name, dir ? "/" : "");
    n++;
  }
  closedir(r);
  struct stat st;
  int rc = stat(SDFS_MOUNT "/tiles_dark", &st);
  Serial.printf(" (%d) ; stat tiles_dark : %d errno %d\n", n, rc, rc ? errno : 0);
  size_t l = strlen(tilesRoot);
  snprintf(tilesRoot + l, sizeof(tilesRoot) - l, n ? " (%d)" : "racine vide", n);
}

// Choisit le dossier de tuiles : celui du thème demandé, sinon l'autre thème, sinon l'ancien /tiles ;
// accepte aussi un dossier « sd » copié tel quel à la racine (/sd/tiles_dark…). Puis regarde quels zooms il contient.
static void mapUseTheme(bool light) {
  if (!sdOk) return;
  const char *cand[5] = {light ? "/tiles_light" : "/tiles_dark", light ? "/tiles_dark" : "/tiles_light",
                         light ? "/sd/tiles_light" : "/sd/tiles_dark", light ? "/sd/tiles_dark" : "/sd/tiles_light",
                         "/tiles"};
  const char *d = "/tiles";
  tiles.closeAll();  // libère les fichiers ouverts (le nombre de fichiers ouverts est limité)
  for (const char *c : cand)
    if (sdIsDir(c)) {
      d = c;
      break;
    }
  if (mapPrep && strcmp(d, "/tiles") == 0) d = cand[0];  // préparation sans tuiles : dossier du thème, créé au besoin
  if (strcmp(d, tiles.dir()) != 0) {
    tiles.setDir(d);
    tcState = 0;
  }
  mapShownLight = strstr(d, "light") != nullptr;
  int found = 0;
  for (int i = 0; i < MAP_NZ; i++) {
    char z[28];
    snprintf(z, sizeof(z), "%s/%d", d, MAP_ZOOMS[i]);
    zoomAvail[i] = sdIsDir(z);
    found += zoomAvail[i];
  }
  tilesNone = found == 0 && !mapPrep;
  if (mapPrep) {  // préparation : on télécharge le zoom choisi, quel qu'il soit
    for (int i = 0; i < MAP_NZ; i++) zoomAvail[i] = true;
  } else if (tilesNone) {  // rien à afficher : on laisse tout de même changer d'échelle (trace, destination)
    for (int i = 0; i < MAP_NZ; i++) zoomAvail[i] = true;
    sdListRoot();
  }
  Serial.printf("[carte] tuiles : %s, %d zoom(s)\n", d, found);
  if (!zoomAvail[mapZoomIdx]) {
    int best = -1;
    for (int i = 0; i < MAP_NZ; i++)
      if (zoomAvail[i] && (best < 0 || abs(i - MAP_ZDEF) < abs(best - MAP_ZDEF))) best = i;
    if (best >= 0) mapZoomIdx = best;
  }
  mapForce = true;
}

static void mapEnter() {
  mapForce = true;
  noFixShown = false;
  lastKey[0] = 0;
  lastMapMs = 0;
  panX = panY = 0;
  mapUseTheme(mapLight);
}

static const char *baseOf(const char *p) {
  const char *b = strrchr(p, '/');
  return b ? b + 1 : p;
}

// Centre géographique des tuiles présentes au zoom 16 (calculé une seule fois)
static bool tilesCenter(double &lat, double &lon) {
  static double clat = 0, clon = 0;
  if (tcState == 0) {
    tcState = 2;
    if (!sdOk) return false;
    char dir16[24];
    snprintf(dir16, sizeof(dir16), "%s/16", tiles.dir());
    File d = SDFS.open(dir16);
    if (!d) return false;
    int minX = 1 << 30, maxX = -1, minY = 1 << 30, maxY = -1;
    File e = d.openNextFile();
    while (e) {
      if (e.isDirectory()) {
        int x = atoi(baseOf(e.name()));
        File f = e.openNextFile();
        while (f) {
          int y = atoi(baseOf(f.name()));
          if (x < minX) minX = x;
          if (x > maxX) maxX = x;
          if (y < minY) minY = y;
          if (y > maxY) maxY = y;
          f.close();
          f = e.openNextFile();
        }
      }
      e.close();
      e = d.openNextFile();
    }
    d.close();
    if (maxX < 0) return false;
    const double n = 65536.0;  // 2^16
    double cx = (minX + maxX + 1) / 2.0, cy = (minY + maxY + 1) / 2.0;
    clon = cx / n * 360.0 - 180.0;
    clat = atan(sinh(M_PI * (1.0 - 2.0 * cy / n))) * 180.0 / M_PI;
    tcState = 1;
  }
  if (tcState != 1) return false;
  lat = clat;
  lon = clon;
  return true;
}

// Centre de la carte sans fix : dernière position (RAM), domicile, milieu de la trace, tuiles
static bool mapCenter(double &lat, double &lon, int &src) {
  if (lastFixOk) {
    lat = lastFixLat;
    lon = lastFixLon;
    src = CS_LAST;
    return true;
  }
  if (cfg.homeOk) {
    lat = cfg.homeLat;
    lon = cfg.homeLon;
    src = CS_HOME;
    return true;
  }
  if (track.valid()) {
    lat = track.midLat();
    lon = track.midLon();
    src = CS_TRACK;
    return true;
  }
  if (tilesCenter(lat, lon)) {
    src = CS_TILES;
    return true;
  }
  return false;
}

static const char *mapSrcName(int s) {
  switch (s) {
    case CS_LAST: return "la dernière position connue";
    case CS_HOME: return "le domicile";
    case CS_TRACK: return "le milieu de la trace";
    case CS_TILES: return "les tuiles de la SD";
    default: return "position";
  }
}

// Coordonnées géographiques d'un point de l'écran (pour l'appui long)
static void mapScreenToLatLon(int x, int y, double &lat, double &lon) {
  double n = 256.0 * (double)(1UL << lastZ);
  double wx = lastOx + x, wy = lastOy + (y - MAP_Y0);
  lon = wx / n * 360.0 - 180.0;
  lat = atan(sinh(M_PI * (1.0 - 2.0 * wy / n))) * 180.0 / M_PI;
}

static void renderMapPage(uint32_t now) {
  if (!sdOk) {
    if (mapForce) {
      mapMessage("Carte SD absente", col::AMBER);
      mapForce = false;
    }
    return;
  }
  bool haveFix = fix.valid;
  double clat = 0, clon = 0;
  int src = CS_LIVE;
  if (mapPrep && destValid) {  // préparation : la carte part de la destination
    clat = destLat;
    clon = destLon;
    src = haveFix ? CS_LIVE : CS_LAST;
    noFixShown = false;
  } else if (haveFix) {
    clat = fix.lat;
    clon = fix.lon;
    noFixShown = false;
  } else if (!mapCenter(clat, clon, src)) {
    if (!noFixShown) {
      mapMessage(mapPrep ? "Choisis d'abord un domicile ou une destination" : "Aucune position connue", col::AMBER);
      noFixShown = true;
      mapForce = true;
    }
    return;
  }
  if (now - lastMapMs < 300) return;
  if (mapPanned() && !mapPrep && now - lastPanMs > 20000) mapRecenter();  // retour automatique sur le centre

  const int z = MAP_ZOOMS[mapZoomIdx];
  double wxd, wyd;
  worldPx(clat, clon, z, wxd, wyd);
  int32_t ox = (int32_t)floor(wxd + panX) - MAP_CX;
  int32_t oy = (int32_t)floor(wyd + panY) - MAP_CY;

  float kmh = currentKmh();
  MapView v;
  memset(&v, 0, sizeof(v));
  v.fix = haveFix;
  v.light = mapShownLight;
  v.src = src;
  v.markerOn = haveFix || src == CS_LAST;
  v.srcName = mapSrcName(src);
  v.z = z;
  v.spd = haveFix ? (int)(kmh + 0.5f) : -1;
  v.heading = navHeading(kmh);
  v.hasDest = destValid;
  v.posX = (int)(wxd - ox);
  v.posY = (int)(wyd - oy) + MAP_Y0;
  v.canIn = mapNextZoom(+1) >= 0;
  v.canOut = mapNextZoom(-1) >= 0;
  v.panned = mapPanned();
  {  // pas de fond de carte : on dit pourquoi
    static char note[96];
    int32_t ctx = (int32_t)floor(wxd) >> 8, cty = (int32_t)floor(wyd) >> 8;
    if (mapPrep) note[0] = 0;  // l'état du téléchargement est en bas
    else if (tilesNone) snprintf(note, sizeof(note), "Aucune tuile · SD : %s", tilesRoot);
    else if (!tiles.has(z, (int)ctx, (int)cty)) snprintf(note, sizeof(note), "Pas de tuile ici (zoom %d)", z);
    else note[0] = 0;
    v.note = note;
  }
  v.prep = mapPrep ? &mapPrepView : nullptr;
  v.popOpen = mapPopOpen;
  v.popX = mapPopX;
  v.popY = mapPopY;
  v.hasTrack = track.valid();
  bool haveRemain = false;
  if (haveFix) {
    if (v.hasTrack) {
      float off = track.follow(clat, clon);
      v.onTrack = off < 60.0f;
      v.remain = track.remainingM();
      if (v.onTrack) v.hasTurn = track.nextTurn(v.turnD, v.turnA);
      haveRemain = true;
    } else if (destValid) {
      v.remain = (float)distanceM(clat, clon, destLat, destLon);
      haveRemain = true;
    }
  }
  splitDist(v.turnNum, sizeof(v.turnNum), v.turnUnit, v.turnD);
  if (haveRemain) {
    splitDist(v.remNum, sizeof(v.remNum), v.remUnit, v.remain);
  } else {
    strcpy(v.remNum, "--");
    v.remUnit[0] = 0;
  }
  v.st = currentStatus();
  {  // heure d'arrivée estimée
    int mins = (int)(v.remain / 1000.0f / etaSpeedKmh() * 60.0f + 0.5f);
    if (haveRemain && fix.timeValid) {
      int t = ((fix.hour + cfg.tz + 24) % 24) * 60 + fix.minute + mins;
      snprintf(v.eta, sizeof(v.eta), "%02d:%02d", (t / 60) % 24, t % 60);
    } else {
      strcpy(v.eta, "--:--");
    }
  }
  {  // échelle : plus grande longueur « ronde » qui tient dans 72 px
    float mpp = 156543.034f * cosf((float)clat * 0.017453292f) / (float)(1 << z);
    static const int NICE[] = {10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000};
    v.scaleM = NICE[0];
    for (int n : NICE) if (n / mpp <= 72.0f) v.scaleM = n;
    v.scalePx = (int)(v.scaleM / mpp + 0.5f);
    if (v.scaleM >= 1000) snprintf(v.scaleTxt, sizeof(v.scaleTxt), "%d km", v.scaleM / 1000);
    else snprintf(v.scaleTxt, sizeof(v.scaleTxt), "%d m", v.scaleM);
  }

  // Faut-il redessiner ?
  char key[192];
  snprintf(key, sizeof(key), "%d|%d|%d|%d|%d|%s%s|%s%s|%s|%s|%d%d%d|%d|%d|%d|%d|%d%d%d", v.spd, z,
           (int)(v.heading / 8), v.onTrack, v.hasTurn, v.turnNum, v.turnUnit, v.remNum, v.remUnit, v.eta,
           v.st.clock, v.st.sats, v.st.fix, v.st.rec, (int)v.turnA / 10, (int)panX, (int)panY, v.homeVisible,
           haveFix, src, (int)v.popOpen);
  size_t kl = strlen(key);
  snprintf(key + kl, sizeof(key) - kl, "|%s", v.note);
  if (v.prep) {
    kl = strlen(key);
    snprintf(key + kl, sizeof(key) - kl, "|%s|%s", v.prep->line1, v.prep->line2);
  }
  // (le changement de thème force le redessin : voir mapUseTheme)
  bool moved = labs((long)(ox - lastOx)) >= 2 || labs((long)(oy - lastOy)) >= 2;
  if (!mapForce && !moved && strcmp(key, lastKey) == 0) return;
  strncpy(lastKey, key, sizeof(lastKey) - 1);
  lastKey[sizeof(lastKey) - 1] = 0;
  lastOx = ox;
  lastOy = oy;
  lastZ = z;
  lastMapMs = now;
  mapForce = false;

  // Trace projetée au zoom courant, segments visibles seulement
  if (v.hasTrack && projZ != z) {
    track.project(z);
    projZ = z;
  }
  nVis = 0;
  if (v.hasTrack) {
    for (int i = 0; i + 1 < track.count() && nVis < MAX_VIS; i++) {
      int32_t x0 = track.wx(i) - ox, y0 = track.wy(i) - oy + MAP_Y0;
      int32_t x1 = track.wx(i + 1) - ox, y1 = track.wy(i + 1) - oy + MAP_Y0;
      if ((x0 < -8 && x1 < -8) || (x0 > 328 && x1 > 328) || (y0 < MAP_Y0 - 8 && y1 < MAP_Y0 - 8) ||
          (y0 > 248 && y1 > 248))
        continue;
      if (labs(x0) > 20000 || labs(x1) > 20000 || labs(y0) > 20000 || labs(y1) > 20000) continue;
      vis[nVis++] = {(int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1};
    }
  }
  double dx, dy;
  worldPx(destLat, destLon, z, dx, dy);
  int32_t dsx = (int32_t)dx - ox, dsy = (int32_t)dy - oy + MAP_Y0;
  if (cfg.homeOk) {  // domicile
    double hx, hy;
    worldPx(cfg.homeLat, cfg.homeLon, z, hx, hy);
    v.homeX = (int)((int32_t)hx - ox);
    v.homeY = (int)((int32_t)hy - oy) + MAP_Y0;
    v.homeVisible = v.homeX > -12 && v.homeX < 332 && v.homeY > -12 && v.homeY < 252;
  }
  v.destVisible = dsx > -12 && dsx < 332 && dsy > MAP_Y0 - 12 && dsy < 252;
  v.dsx = (int)dsx;
  v.dsy = (int)dsy;

  // Composition par bandes
  uint8_t *buf = (uint8_t *)band.getPointer();
  for (int b = 0; b < MAP_H / BAND_H; b++) {
    const int by = MAP_Y0 + b * BAND_H;
    band.fillSprite(v.light ? MAP_BG_LIGHT : MAP_BG);
    for (int r = 0; r < BAND_H; r++) {
      int32_t wyp = oy + b * BAND_H + r;
      int32_t ty = wyp >> 8;
      int ry = (int)(wyp & 255);
      for (int32_t tx = ox >> 8; tx <= (ox + 319) >> 8; tx++) {
        int32_t px0 = tx * 256 > ox ? tx * 256 : ox;
        int32_t px1 = (tx + 1) * 256 < ox + 320 ? (tx + 1) * 256 : ox + 320;
        tiles.readRow(z, (int)tx, (int)ty, ry, (int)(px0 - tx * 256), (int)(px1 - px0),
                      buf + 2 * (r * 320 + (px0 - ox)));
      }
    }
    drawMapOverlay(band, by, v, mapZoomIdx, NB_PAGES);
    band.pushSprite(0, by);
    pollGps();  // le GPS continue d'envoyer pendant le dessin
  }

  if (mapPrep && mapPrepHook) {  // tuiles affichées qui manquent : à télécharger, les plus centrales d'abord
    prep::TileXY vt[16], miss[16];
    int n = prep::visible(z, ox, oy - MAP_Y0, 320, MAP_H, MAP_CX, MAP_CY - MAP_Y0, vt, 16), m = 0;
    for (int i = 0; i < n; i++)
      if (!tiles.has(vt[i].z, (int)vt[i].x, (int)vt[i].y)) miss[m++] = vt[i];
    mapPrepHook(miss, m);
  }
}
