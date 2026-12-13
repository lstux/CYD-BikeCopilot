// Guidage (protocole v1.3) : la page Direction devient la page de guidage tant que le téléphone guide
// (Google Maps) : grande flèche reçue du téléphone, distance, consigne, ligne d'arrivée. Dessin pur.
#pragma once
#include "gfx.h"
#include "theme.h"
#include "phone.h"
#include "phoneui.h"
#include "hud.h"

namespace pg_nav {
using namespace gfx;

// Flèche « tout droit » quand l'icône n'est pas (encore) arrivée
static void genericArrow(const Surf &s, int cx, int top, int size, uint16_t c) {
  const float h = size, w = size * 0.7f;
  float xs[3] = {(float)cx, cx + w / 2, cx - w / 2};
  float ys[3] = {(float)top, top + h * 0.45f, top + h * 0.45f};
  polygon(s, xs, ys, 3, c);
  rect(s, cx - (int)(w / 5), top + (int)(h * 0.45f) - 1, 2 * (int)(w / 5), (int)(h * 0.55f) + 1, c);
}

// « 1,2 km » -> nombre « 1.2 » et unité « km »
static void splitDist(const char *d, char *num, size_t nmax, char *unit, size_t umax) {
  size_t i = 0, o = 0;
  while (d[i] == ' ') i++;
  while (d[i] && (isdigit((uint8_t)d[i]) || d[i] == ',' || d[i] == '.') && o + 1 < nmax) num[o++] = d[i] == ',' ? '.' : d[i], i++;
  num[o] = 0;
  while (d[i] == ' ' || (uint8_t)d[i] == 0xC2 /* espace insécable */ || (uint8_t)d[i] == 0xA0) i++;
  snprintf(unit, umax, "%s", d + i);
}

static const int CX = 8, CY = 26, CW = 304, CH = 196;  // carte de guidage
static const int IX = 22, IY = 42, ISCALE = 3;          // flèche 96 x 96

static void drawFrame(const Surf &s) {
  card(s, CX, CY, CW, CH, 12, col::CARD, col::BORDER);
  text(withBg(s, col::CARD), FONT_S9, 300, 42, "GUIDAGE", col::SEC, AL_R, 1);
}

// Contenu (efface et redessine l'intérieur de la carte)
static void drawContent(const Surf &s, const BleNav &n, const uint8_t *icon) {
  Surf c = withBg(s, col::CARD);
  rect(s, IX, IY, 96, 96, col::CARD);
  if (icon) hud::navIcon(s, icon, IX, IY, ISCALE, col::ACCENT);
  else genericArrow(s, IX + 48, IY + 8, 80, col::TER);

  // distance : gros chiffres si possible
  rect(s, 128, 50, 178, 86, col::CARD);
  char num[12], unit[12];
  splitDist(n.dist, num, sizeof(num), unit, sizeof(unit));
  bool digitsOnly = num[0] && strspn(num, "0123456789") == strlen(num);
  if (num[0]) {
    const FontDef &f = digitsOnly && textWidth(FONT_B56, num) <= 130 ? FONT_B56 : FONT_B30;
    int w = text(c, f, 130, 118, num, col::TXT);
    text(c, FONT_B17, 130 + w + 6, 118, unit, col::SEC);
  } else if (n.dist[0]) {
    text(c, FONT_B17, 130, 110, n.dist, col::TXT);
  }

  // consigne sur deux lignes, ligne d'arrivée
  rect(s, 16, 146, 288, 70, col::CARD);
  char l1[80], l2[80];
  pg_phone::twoLines(FONT_B17, n.instr, 280, l1, l2, sizeof(l1));
  text(c, FONT_B17, 20, 164, l1, col::TXT);
  text(c, FONT_B17, 20, 186, l2, col::TXT);
  char info[48];
  pg_phone::fit(FONT_S11, n.info, 280, info, sizeof(info));
  text(c, FONT_S11, 20, 208, info, col::SEC);
}

}  // namespace pg_nav

