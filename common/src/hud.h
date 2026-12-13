#pragma once
// Éléments communs de l'interface : couleurs dégradées, icônes, barre d'état, pastilles de page, tuiles.
#include "gfx.h"
#include "theme.h"

namespace hud {
using namespace gfx;

// Dégradé cyan -> vert -> ambre, t de 0 à 1
static inline uint16_t gradColor(float t) {
  t = clamp01(t);
  if (t < 0.5f) return mix(col::OK, col::ACCENT, (uint8_t)(t * 2 * 255));
  return mix(col::AMBER, col::OK, (uint8_t)((t - 0.5f) * 2 * 255));
}

// --- icônes 10x10 (tracé d'une grille de 22 px réduite de moitié) ------------------------------
enum IconKind { IC_DIST, IC_TIME, IC_AVG, IC_MAX, IC_CLIMB, IC_ALT };

static void icon(const Surf &s, IconKind k, float x, float y, uint16_t c) {
  const float f = 10.0f / 22.0f, w = 1.15f;
  auto L = [&](float ax, float ay, float bx, float by) { line(s, x + ax * f, y + ay * f, x + bx * f, y + by * f, w, c); };
  switch (k) {
    case IC_DIST:
      circle(s, x + 5 * f, y + 17 * f, 2.5f * f + 0.6f, w, c);
      circle(s, x + 17 * f, y + 5 * f, 2.5f * f + 0.6f, w, c);
      L(7, 16, 9.94f, 14.44f); L(9.94f, 14.44f, 11, 11); L(11, 11, 12.06f, 7.56f); L(12.06f, 7.56f, 15, 6);
      break;
    case IC_TIME:
      circle(s, x + 11 * f, y + 11 * f, 8.5f * f, w, c);
      L(11, 6, 11, 11); L(11, 11, 15, 13);
      break;
    case IC_AVG:
      arc(s, x + 11 * f, y + 12 * f, 8.5f * f - w / 2, 8.5f * f + w / 2, -127, 127, [&](float) { return c; });
      L(11, 16, 15, 9);
      break;
    case IC_MAX:
      L(3, 17, 9, 10); L(9, 10, 13, 14); L(13, 14, 19, 5); L(14, 5, 19, 5); L(19, 5, 19, 10);
      break;
    case IC_CLIMB:
    case IC_ALT:
      L(2, 18, 9, 6); L(9, 6, 13, 12); L(13, 12, 16, 8); L(16, 8, 20, 18);
      if (k == IC_ALT) L(2, 18, 20, 18);
      break;
  }
}

// --- barre d'état (haut, 20 px) -------------------------------------------------------------
struct Status {
  int sats = 0;
  bool fix = false;
  int rec = 0;  // 0 : rien, 1 : départ détecté, 2 : trajet en cours
  char clock[8] = "--:--";
  int bars = -1;      // >= 0 : nombre de barres imposé (position du téléphone : d'après la précision)
  char info[18] = "";  // non vide : remplace « N sat » (ex. « tél. 6 m », « attente tél. »)
  int batt = -1;      // >= 0 : charge de la batterie en %, affichée à gauche de l'heure
  int unread = 0;     // notifications du téléphone non lues (pastille ; toucher la barre ouvre la liste)
  bool inCall = false;  // appel en cours (écran d'appel masqué)
  int phoneBatt = -1;   // batterie du téléphone (%), -1 : inconnue / pas de téléphone
  bool phoneChg = false;
  char navDist[13] = "";              // guidage en cours (hors page de guidage) : distance du prochain virage
  const uint8_t *navIcon = nullptr;   // et sa flèche (32 x 32, réduite en 16 x 16)
};

// Flèche de guidage 32 x 32 (1 bit par point, 4 octets par ligne) agrandie « scale » fois ; scale 0 : réduite de moitié (16 x 16).
static void navIcon(const Surf &s, const uint8_t *bits, int x, int y, int scale, uint16_t c) {
  if (scale <= 0) {  // réduction : un point allumé si l'un des 4 l'est
    for (int r = 0; r < 16; r++)
      for (int q = 0; q < 16; q++) {
        bool on = false;
        for (int k = 0; k < 4 && !on; k++) {
          int yy = r * 2 + (k >> 1), xx = q * 2 + (k & 1);
          on = bits[yy * 4 + (xx >> 3)] & (0x80 >> (xx & 7));
        }
        if (on) px(s, x + q, y + r, c);
      }
    return;
  }
  for (int yy = 0; yy < 32; yy++) {
    const uint8_t *row = bits + yy * 4;
    int xx = 0;
    while (xx < 32) {  // suites de points allumés -> un rectangle
      if (!(row[xx >> 3] & (0x80 >> (xx & 7)))) {
        xx++;
        continue;
      }
      int x0 = xx;
      while (xx < 32 && (row[xx >> 3] & (0x80 >> (xx & 7)))) xx++;
      rect(s, x + x0 * scale, y + yy * scale, (xx - x0) * scale, scale, c);
    }
  }
}


static void statusBar(const Surf &s, const Status &st, bool clear = true) {
  if (clear) rect(s, 0, 0, 320, 20, col::BG);
  int lit = st.bars >= 0 ? st.bars : (st.fix ? (st.sats + 2) / 3 : 0);
  if (lit > 4) lit = 4;
  for (int i = 0; i < 4; i++) {
    int h = 3 + 2 * i;
    rect(s, 5 + i * 5, 16 - h, 3, h, i < lit ? (st.fix ? col::OK : col::AMBER) : col::DOT);
  }
  char b[20];
  if (st.info[0]) snprintf(b, sizeof(b), "%s", st.info);
  else snprintf(b, sizeof(b), "%d sat", st.sats);
  int iw = text(s, FONT_S11, 28, 15, b, col::SEC);
  int nx = 28 + iw + 8;  // suite de la barre, à gauche
  if (st.inCall) {  // appel en cours : pastille verte
    roundRect(s, nx, 4, 40, 13, 6.5f, col::OK);
    text(withBg(s, col::OK), FONT_S9, nx + 20, 14, "APPEL", col::BG, AL_C);
    nx += 46;
  } else if (st.unread > 0) {  // notifications non lues : pastille avec le nombre
    char u[6];
    snprintf(u, sizeof(u), "%d", st.unread);
    int w = textWidth(FONT_S9, u) + 10;
    if (w < 15) w = 15;
    roundRect(s, nx, 4, w, 13, 6.5f, col::ACCENT);
    text(withBg(s, col::ACCENT), FONT_S9, nx + w / 2, 14, u, col::BG, AL_C);
    nx += w + 6;
  }
  if (st.navDist[0]) {  // guidage : petite flèche + distance du prochain virage
    if (st.navIcon) navIcon(s, st.navIcon, nx, 2, 0, col::ACCENT);
    else text(s, FONT_S11, nx + 8, 15, "›", col::ACCENT, AL_C);
    text(s, FONT_S11, nx + 19, 15, st.navDist, col::ACCENT);
  } else if (st.phoneBatt >= 0) {  // batterie du téléphone : petit téléphone + %
    uint16_t c = st.phoneChg ? col::OK : (st.phoneBatt <= 15 ? col::RED : col::TER);
    roundRect(s, nx, 4, 8, 13, 2, c);
    roundRect(s, nx + 1, 5, 6, 11, 1.5f, col::BG);
    int h = (st.phoneBatt * 9 + 50) / 100;
    if (h > 0) rect(s, nx + 2, 6 + 9 - h, 4, h, c);
    char p[6];
    snprintf(p, sizeof(p), "%d%%", st.phoneBatt);
    text(s, FONT_S11, nx + 12, 15, p, c);
  }
  int cw = text(s, FONT_S13, 316, 16, st.clock, col::TXT, AL_R);
  if (st.batt >= 0) {  // batterie : pourcentage + petite pile, à gauche de l'heure (et du REC)
    char p[8];
    snprintf(p, sizeof(p), "%d%%", st.batt);
    int bx = 316 - cw - 10 - (st.rec ? textWidth(FONT_S9, "REC", 1) + 18 : 0);
    uint16_t c = st.batt <= 15 ? col::RED : (st.batt <= 30 ? col::AMBER : col::SEC);
    int pw = text(s, FONT_S11, bx, 15, p, c, AL_R);
    int ix = bx - pw - 18;
    roundRect(s, ix, 6, 13, 8, 2, c);
    roundRect(s, ix + 1, 7, 11, 6, 1.5f, col::BG);
    rect(s, ix + 13, 8, 2, 4, c);
    int w = (st.batt * 9 + 50) / 100;
    if (w > 0) rect(s, ix + 2, 8, w, 4, c);
  }
  if (st.rec) {
    int rw = textWidth(FONT_S9, "REC", 1);
    int rx = 316 - cw - 10 - rw;
    if (st.rec == 2) {
      disc(s, rx - 7, 10.5f, 3.2f, col::RED);
      text(s, FONT_S9, rx, 14, "REC", col::RED, AL_L, 1);
    } else {
      circle(s, rx + rw / 2.0f, 10.5f, 3.0f, 1.2f, col::SEC);
    }
  }
}

// --- pastilles de page (bas, y = 231) -------------------------------------------------------
static void pageDots(const Surf &s, int page, int n, bool clear = true) {
  int total = 14 + (n - 1) * 4 + (n - 1) * 5;
  int x = 160 - total / 2;
  if (clear) rect(s, 0, 226, 320, 14, col::BG);
  for (int i = 0; i < n; i++) {
    if (i == page) {
      roundRect(s, x, 229, 14, 4, 2, col::ACCENT);
      x += 14 + 5;
    } else {
      roundRect(s, x, 229, 4, 4, 2, col::DOT);
      x += 4 + 5;
    }
  }
}

// --- tuile de mesure (65 x 54) -----------------------------------------------------------------
static const int TILE_W = 65, TILE_H = 54;

static void tileFrame(const Surf &s, int x, int y, IconKind k, const char *label, uint16_t iconColor) {
  card(s, x, y, TILE_W, TILE_H, 8, col::CARD, col::BORDER);
  Surf c = withBg(s, col::CARD);
  icon(c, k, x + 6, y + 5, iconColor);
  text(c, FONT_S9, x + 19, y + 14, label, col::SEC, AL_L, 1);
}

// Valeur d'une tuile (grande police si elle tient, sinon la petite) et unité en dessous
static void tileValue(const Surf &s, int x, int y, const char *value, const char *unit, uint16_t color = col::TXT) {
  Surf c = withBg(s, col::CARD);
  rect(c, x + 3, y + 17, TILE_W - 6, TILE_H - 20, col::CARD);
  const FontDef &f = textWidth(FONT_B21, value, -1) <= TILE_W - 8 ? FONT_B21 : FONT_B17;
  text(c, f, x + 5, y + 35, value, color, AL_L, -1);
  if (unit && unit[0]) text(c, FONT_M9, x + 5, y + 48, unit, col::SEC);
}

}  // namespace hud
