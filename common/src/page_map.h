#pragma once
// Page carte : éléments d'interface dessinés par-dessus les tuiles (trace, position, puces, boutons,
// échelle, carte du prochain virage). Aucune dépendance au matériel : utilisé aussi par le simulateur.
#include "hud.h"
using namespace gfx;

// Index de la page carte dans la liste des pages (pour les puces de pages). CYD : 2 (par défaut).
#ifndef MAP_PAGE_IDX
#define MAP_PAGE_IDX 2
#endif

static const int MAP_Y0 = 0, MAP_H = 240, BAND_H = 20;  // carte plein écran, composée en 12 bandes
static const int MAP_CX = 160, MAP_CY = 150;                  // la position est dans le tiers bas : on voit devant
static constexpr uint8_t MAP_ZOOMS[] = {8, 9, 10, 11, 12, 13, 14, 15, 16, 17};
static constexpr int MAP_NZ = sizeof(MAP_ZOOMS) / sizeof(MAP_ZOOMS[0]);
static constexpr int MAP_ZDEF = 8;  // index du zoom 16, celui de départ
static_assert(MAP_ZOOMS[MAP_ZDEF] == 16, "MAP_ZDEF : index du zoom 16");
static const uint16_t MAP_BG = RGB565(10, 15, 20);
static const uint16_t MAP_BG_LIGHT = RGB565(236, 238, 240);  // fond (tuile absente) du thème clair
static const uint16_t MAP_BLUE = RGB565(42, 107, 255);
static const uint16_t MAP_ROUTE_DARK = RGB565(6, 42, 61);

// Segments de trace visibles, en coordonnées écran
struct Seg {
  int16_t x0, y0, x1, y1;
};
static const int MAX_VIS = 500;
static Seg vis[MAX_VIS];
static int nVis = 0;

// Données de l'image en cours (calculées avant le dessin des bandes)
// Source du centre de la carte
enum MapSrc { CS_LIVE, CS_LAST, CS_HOME, CS_TRACK, CS_TILES };

// Mode Préparation : état affiché à la place de la carte du bas
struct MapPrepView {
  char line1[48] = "";  // « Wi-Fi MaBox », « Connexion à MaBox… », « OSM refuse (HTTP 429) »
  char line2[48] = "";  // « 37 tuiles gardées · 4 en file »
  bool ok = false;      // en ligne, téléchargement possible (sinon : ambre)
};

// Copie s dans b, coupée à w pixels avec « … » (caractères UTF-8 entiers)
static void fitText(char *b, size_t n, const char *s, const FontDef &f, int w) {
  snprintf(b, n, "%s", s);
  while (textWidth(f, b) > w) {
    size_t l = strlen(b);
    if (l >= 3 && strcmp(b + l - 3, "…") == 0) l -= 3;
    if (l == 0) break;
    do l--; while (l > 0 && (((uint8_t)b[l] & 0xC0) == 0x80 || l + 4 > n));  // place pour « … » (3 octets)
    snprintf(b + l, n - l, "…");
  }
}

struct MapView {
  int z;
  int spd;
  float heading;
  bool hasTrack, onTrack, hasTurn;
  float turnD, turnA, remain;
  bool destVisible, hasDest;
  int dsx, dsy;
  int posX, posY;           // position GPS à l'écran (peut sortir de l'écran quand on déplace la carte)
  bool homeVisible;
  int homeX, homeY;
  bool canIn, canOut, panned;
  char turnNum[8], turnUnit[3], remNum[8], remUnit[3], eta[8];
  int scalePx, scaleM;  // longueur de l'échelle
  char scaleTxt[10];
  hud::Status st;
  bool fix = false, markerOn = false, popOpen = false;
  bool light = false;       // tuiles du thème clair : couleurs de ce qui est dessiné directement sur la carte
  int src = 0, popX = 0, popY = 0;
  const char *srcName = "";
  const char *note = "";    // pas de fond de carte : explication (tuiles absentes)
  const MapPrepView *prep = nullptr;  // mode Préparation (sinon nullptr)
};

// Distance en deux morceaux (valeur, unité)
static void splitDist(char *num, size_t n, char *unit, float m) {
  if (m < 100) { snprintf(num, n, "%d", (int)(m / 5 + 0.5f) * 5); strcpy(unit, "m"); }
  else if (m < 1000) { snprintf(num, n, "%d", (int)(m / 10 + 0.5f) * 10); strcpy(unit, "m"); }
  else if (m < 10000) { snprintf(num, n, "%.1f", m / 1000.0f); strcpy(unit, "km"); }
  else { snprintf(num, n, "%d", (int)(m / 1000.0f + 0.5f)); strcpy(unit, "km"); }
}

static bool inBand(int by, int y0, int y1) { return y1 >= by && y0 < by + BAND_H; }

// Icône de virage centrée en (cx,cy) ; angle > 0 : droite, < 0 : gauche
static void drawTurnGlyph(const Surf &s, float cx, float cy, bool straight, float angle, uint16_t c) {
  const float k = 0.62f, w = 2.7f;
  float sg = angle >= 0 ? 1.0f : -1.0f;
  auto P = [&](float x, float y, float &ox, float &oy) { ox = cx + sg * (x - 17) * k; oy = cy + (y - 17) * k; };
  float ax[5], ay[5], hx[3], hy[3];
  int n;
  if (straight) {
    float pts[2][2] = {{17, 29}, {17, 8}}, hd[3][2] = {{10, 15}, {17, 8}, {24, 15}};
    n = 2;
    for (int i = 0; i < 2; i++) P(pts[i][0], pts[i][1], ax[i], ay[i]);
    for (int i = 0; i < 3; i++) P(hd[i][0], hd[i][1], hx[i], hy[i]);
  } else {
    float pts[5][2] = {{10, 29}, {10, 16}, {11.2f, 11.5f}, {15.5f, 10}, {25, 10}}, hd[3][2] = {{19, 3}, {26, 10}, {19, 17}};
    n = 5;
    for (int i = 0; i < 5; i++) P(pts[i][0], pts[i][1], ax[i], ay[i]);
    for (int i = 0; i < 3; i++) P(hd[i][0], hd[i][1], hx[i], hy[i]);
  }
  for (int i = 0; i + 1 < n; i++) line(s, ax[i], ay[i], ax[i + 1], ay[i + 1], w, c);
  line(s, hx[0], hy[0], hx[1], hy[1], w, c);
  line(s, hx[1], hy[1], hx[2], hy[2], w, c);
}

static const char *turnWord(float a, char *buf, size_t n) {
  float m = fabsf(a);
  const char *side = a >= 0 ? "droite" : "gauche";
  if (m < 25) snprintf(buf, n, "Tout droit");
  else if (m < 60) snprintf(buf, n, "Légèrement à %s", side);
  else if (m <= 125) snprintf(buf, n, "Tourner à %s", side);
  else snprintf(buf, n, "Virage serré à %s", side);
  return buf;
}

static void mapPlusMinus(const Surf &s, int x, int y, bool plus, bool enabled) {
  card(s, x, y, 31, 31, 9, col::CARD, col::BORDER);
  uint16_t c = enabled ? col::TXT : col::TER;
  line(s, x + 10, y + 15.5f, x + 21, y + 15.5f, 1.8f, c);
  if (plus) line(s, x + 15.5f, y + 10, x + 15.5f, y + 21, 1.8f, c);
}

// Fenêtre d'appui long sur la carte : « Destination ici » / « Domicile ici » / « Annuler »
static const int POP_W = 156, POP_H = 98, POP_ROW = 30;
static void popOrigin(int px, int py, int &x, int &y) {
  x = px - POP_W / 2;
  if (x < 8) x = 8;
  if (x > 320 - 8 - POP_W) x = 320 - 8 - POP_W;
  y = py - POP_H - 14;
  if (y < 26) y = py + 14;
  if (y + POP_H > 236) y = 236 - POP_H;
}
// 1 : destination ici, 2 : domicile ici, 0 : annuler ou toucher à côté
static int popHit(int px, int py, int x, int y) {
  int ox, oy;
  popOrigin(px, py, ox, oy);
  if (x < ox || x >= ox + POP_W || y < oy + 6 || y >= oy + POP_H) return 0;
  int r = (y - oy - 6) / POP_ROW;
  return r == 0 ? 1 : (r == 1 ? 2 : 0);
}

static void drawMapOverlay(TFT_eSprite &band, int by, const MapView &v, int zoomIdx, int nPages) {
  Surf S = onSprite(band, 0, by);

  // Couleurs des éléments posés directement sur les tuiles (thème clair : encre sombre, trace bleue cerclée de blanc)
  const uint16_t inkTxt = v.light ? RGB565(16, 26, 38) : col::TXT;
  const uint16_t inkSec = v.light ? RGB565(58, 70, 84) : col::SEC;
  const uint16_t routeCasing = v.light ? RGB565(255, 255, 255) : MAP_ROUTE_DARK;
  const uint16_t routeLine = v.light ? RGB565(20, 100, 255) : col::ACCENT;

  // Trace : contour puis trait
  for (int pass = 0; pass < 2; pass++) {
    uint16_t c = pass == 0 ? routeCasing : routeLine;
    float w = pass == 0 ? 9.0f : 4.6f;
    for (int k = 0; k < nVis; k++) {
      const Seg &sg = vis[k];
      int ya = sg.y0 < sg.y1 ? sg.y0 : sg.y1, yb = sg.y0 < sg.y1 ? sg.y1 : sg.y0;
      if (!inBand(by, ya - 6, yb + 6)) continue;
      line(S, sg.x0, sg.y0, sg.x1, sg.y1, w, c);
    }
  }

  // Domicile : pastille avec une petite maison
  if (v.homeVisible && inBand(by, v.homeY - 11, v.homeY + 11)) {
    disc(S, v.homeX, v.homeY, 10.0f, col::ACCENT);
    disc(S, v.homeX, v.homeY, 8.6f, col::CARD);
    float rx[3] = {v.homeX - 5.5f, v.homeX, v.homeX + 5.5f}, ry[3] = {v.homeY - 0.5f, v.homeY - 6.0f, v.homeY - 0.5f};
    polygon(S, rx, ry, 3, col::TXT);
    rect(S, v.homeX - 3, v.homeY - 1, 6, 5, col::TXT);
    rect(S, v.homeX - 1, v.homeY + 1, 2, 3, col::CARD);
  }

  // Destination
  if (v.destVisible && v.hasDest && inBand(by, v.dsy - 11, v.dsy + 11)) {
    disc(S, v.dsx, v.dsy, 9.5f, v.light ? inkTxt : col::TXT);
    disc(S, v.dsx, v.dsy, 7.5f, col::RED);
    disc(S, v.dsx, v.dsy, 2.2f, col::TXT);
  }

  // Position : halo, disque blanc cerclé de bleu, pointe orientée selon le cap (nord en haut)
  if (v.markerOn && inBand(by, v.posY - 16, v.posY + 16)) {
    disc(S, v.posX, v.posY, 13.0f, v.fix ? col::ACCENT : col::DOT, 46);
    disc(S, v.posX, v.posY, 7.5f, col::TXT);
    circle(S, v.posX, v.posY, 6.8f, 1.6f, v.fix ? MAP_BLUE : col::SEC);
    uint16_t pc = v.fix ? MAP_BLUE : col::SEC;
    float a = v.heading * 0.017453292f, ca = cosf(a), sa = sinf(a);
    auto R = [&](float px_, float py_, float &ox, float &oy) { ox = v.posX + px_ * ca - py_ * sa; oy = v.posY + px_ * sa + py_ * ca; };
    float xs[3], ys[3];
    R(0, -8, xs[0], ys[0]); R(4, 1, xs[1], ys[1]); R(0, -1, xs[2], ys[2]);
    polygon(S, xs, ys, 3, pc);
    R(0, -8, xs[0], ys[0]); R(-4, 1, xs[1], ys[1]); R(0, -1, xs[2], ys[2]);
    polygon(S, xs, ys, 3, pc);
  }

  // Voile en haut pour la lisibilité de la barre d'état
  if (by < 40) {
    for (int y = by; y < by + BAND_H && y < 40; y++) {
      uint8_t a = (uint8_t)(235 * (40 - y) / 40);
      for (int x = 0; x < 320; x++) {
        uint16_t c = band.readPixel(x, y - by);
        band.drawPixel(x, y - by, mix(col::BG, c, a));
      }
    }
    hud::statusBar(S, v.st, false);
  }

  // Vitesse
  if (inBand(by, 26, 59)) {
    char b[8];
    if (v.spd < 0) snprintf(b, sizeof(b), "--");
    else snprintf(b, sizeof(b), "%d", v.spd);
    int w1 = textWidth(FONT_B30, b, -1), w2 = textWidth(FONT_M10, "km/h");
    card(S, 5, 27, w1 + w2 + 26, 32, 9, col::CARD, col::BORDER);
    text(S, FONT_B30, 13, 51, b, col::TXT, AL_L, -1);
    text(S, FONT_M10, 13 + w1 + 4, 51, "km/h", col::SEC);
  }

  // Nord (boussole fixe : carte orientée nord en haut)
  if (inBand(by, 26, 59)) {
    const float cx = 299, cy = 43;
    disc(S, cx, cy, 16.0f, col::BORDER);
    disc(S, cx, cy, 15.0f, col::CARD);
    float nx[3] = {cx, cx + 4.5f, cx - 4.5f}, ny[3] = {cy - 11, cy + 1, cy + 1};
    polygon(S, nx, ny, 3, col::RED);
    float sx[3] = {cx, cx + 4.5f, cx - 4.5f}, sy[3] = {cy + 11, cy + 1, cy + 1};
    polygon(S, sx, sy, 3, RGB565(75, 85, 96));
    disc(S, cx, cy, 1.6f, col::BG);
  }

  // Bouton « recentrer » (visible seulement quand la carte a été déplacée)
  if (v.panned && inBand(by, 62, 96)) {
    card(S, 5, 64, 31, 31, 9, col::CARD, col::BORDER);
    circle(S, 20.5f, 79.5f, 6.0f, 1.6f, col::ACCENT);
    disc(S, 20.5f, 79.5f, 2.2f, col::ACCENT);
    for (int k = 0; k < 4; k++) {
      float dxk = k == 0 ? 1 : (k == 1 ? -1 : 0), dyk = k == 2 ? 1 : (k == 3 ? -1 : 0);
      line(S, 20.5f + dxk * 6.5f, 79.5f + dyk * 6.5f, 20.5f + dxk * 10.0f, 79.5f + dyk * 10.0f, 1.6f, col::ACCENT);
    }
  }

  // Boutons de zoom et niveau de zoom
  if (inBand(by, 76, 88)) {
    char zt[8];
    snprintf(zt, sizeof(zt), "z%d", v.z);
    text(S, FONT_S9, 299, 85, zt, inkSec, AL_C, 1);
  }
  if (inBand(by, 88, 156)) {
    mapPlusMinus(S, 284, 89, true, v.canIn);
    mapPlusMinus(S, 284, 125, false, v.canOut);
  }

  // Échelle et attribution (obligatoire)
  if (inBand(by, 160, 180)) {
    hline(S, 8, 176, v.scalePx, inkTxt);
    vline(S, 8, 170, 7, inkTxt);
    vline(S, 8 + v.scalePx - 1, 170, 7, inkTxt);
    text(S, FONT_S11, 8 + v.scalePx + 5, 177, v.scaleTxt, inkTxt);
    text(S, FONT_M9, 314, 177, "© OpenStreetMap", inkSec, AL_R);
  }

  // Pas de fond de carte : petite étiquette au milieu
  if (v.note && v.note[0] && inBand(by, 102, 122)) {
    char b[100];
    snprintf(b, sizeof(b), "%s", v.note);
    if (textWidth(FONT_S11, b) > 290) {  // coupe à la largeur, avec « … »
      size_t l = strlen(b);
      char t[100];
      do {
        do l--; while (l > 0 && ((uint8_t)b[l] & 0xC0) == 0x80);  // caractère UTF-8 entier
        snprintf(t, sizeof(t), "%.*s…", (int)l, b);
      } while (l > 0 && textWidth(FONT_S11, t) > 290);
      snprintf(b, sizeof(b), "%s", t);
    }
    int w = textWidth(FONT_S11, b) + 20;
    roundRect(S, 160 - w / 2, 103, w, 18, 9, col::CARD);
    text(withBg(S, col::CARD), FONT_S11, 160, 116, b, col::AMBER, AL_C);
  }

  // Mode Préparation : état du téléchargement et bouton Terminer à la place de la carte du bas
  if (v.prep && inBand(by, 182, 224)) {
    card(S, 5, 182, 310, 41, 11, col::CARD, col::ACCENT);
    const float icx = 25.5f, icy = 202.5f;
    uint16_t ic = v.prep->ok ? col::ACCENT : col::AMBER;
    disc(S, icx, icy, 14.5f, ic);
    line(S, icx, icy - 8, icx, icy + 4, 2.4f, col::BG);  // flèche vers le bas : téléchargement
    float ax[3] = {icx - 6, icx + 6, icx}, ay[3] = {icy, icy, icy + 7};
    polygon(S, ax, ay, 3, col::BG);
    hline(S, (int)icx - 7, (int)icy + 9, 15, col::BG);
    char b[48];
    fitText(b, sizeof(b), v.prep->line1, FONT_S13, 180);
    text(S, FONT_S13, 47, 200, b, v.prep->ok ? col::TXT : col::AMBER);
    fitText(b, sizeof(b), v.prep->line2, FONT_M10, 180);
    text(S, FONT_M10, 47, 216, b, col::SEC);
    roundRect(S, 233, 191, 74, 23, 8, col::SURF2);
    text(withBg(S, col::SURF2), FONT_S11, 270, 207, "Terminer", col::TXT, AL_C);
  }

  // Carte du bas : prochain virage, distance restante, arrivée
  if (!v.prep && inBand(by, 182, 224)) {
    card(S, 5, 182, 310, 41, 11, col::CARD, col::BORDER);
    const float icx = 25.5f, icy = 202.5f;
    if (!v.fix) {
      disc(S, icx, icy, 14.5f, col::DOT);
      circle(S, icx, icy, 6.0f, 1.6f, col::AMBER);
      disc(S, icx, icy, 2.0f, col::AMBER);
      text(S, FONT_B17, 47, 206, "GPS en recherche", col::AMBER);
      char g[48];
      snprintf(g, sizeof(g), "centrée sur %s", v.srcName);
      text(S, FONT_M10, 47, 218, g, col::SEC);
    } else if (!v.hasTrack) {
      disc(S, icx, icy, 14.5f, col::DOT);
      text(S, FONT_B17, 47, 208, "Pas de trace", col::SEC);
    } else if (!v.onTrack) {
      disc(S, icx, icy, 14.5f, col::AMBER);
      text(S, FONT_B21, icx, icy + 7, "!", col::BG, AL_C);
      text(S, FONT_B17, 47, 204, "Hors trace", col::AMBER);
      text(S, FONT_M10, 47, 217, "rejoindre l'itinéraire", col::SEC);
    } else {
      disc(S, icx, icy, 14.5f, col::ACCENT);
      drawTurnGlyph(S, icx, icy, !v.hasTurn, v.turnA, col::BG);
      char b[28];
      if (v.hasTurn) {
        int w = text(S, FONT_B30, 47, 207, v.turnNum, col::TXT, AL_L, -1);
        text(S, FONT_S11, 47 + w + 3, 207, v.turnUnit, col::SEC);
        text(S, FONT_S11, 47, 219, turnWord(v.turnA, b, sizeof(b)), col::ACCENT);
      } else {
        text(S, FONT_B17, 47, 206, "Tout droit", col::TXT);
        text(S, FONT_M10, 47, 218, "jusqu'au prochain virage", col::SEC);
      }
    }
    int wu = textWidth(FONT_S11, v.remUnit);
    text(S, FONT_S11, 311, 203, v.remUnit, col::SEC, AL_R);
    text(S, FONT_B21, 311 - wu - 3, 203, v.remNum, col::TXT, AL_R, -1);
    char b[20];
    snprintf(b, sizeof(b), "arrivée %s", v.eta);
    text(S, FONT_M10, 311, 217, b, col::SEC, AL_R);
  }

  if (v.popOpen) {
    int x0, y0;
    popOrigin(v.popX, v.popY, x0, y0);
    card(S, x0, y0, POP_W, POP_H, 10, col::CARD, col::ACCENT);
    Surf c = withBg(S, col::CARD);
    text(c, FONT_S13, x0 + POP_W / 2, y0 + 26, "Destination ici", col::ACCENT, AL_C);
    hline(S, x0 + 12, y0 + 36, POP_W - 24, col::BORDER);
    text(c, FONT_S13, x0 + POP_W / 2, y0 + 56, "Domicile ici", col::TXT, AL_C);
    hline(S, x0 + 12, y0 + 66, POP_W - 24, col::BORDER);
    text(c, FONT_S13, x0 + POP_W / 2, y0 + 86, "Annuler", col::SEC, AL_C);
  }
  if (by >= 220) hud::pageDots(S, MAP_PAGE_IDX, nPages, false);
}

