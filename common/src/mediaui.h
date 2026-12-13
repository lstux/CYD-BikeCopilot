// Écran « Musique » (protocole v1.4) : titre, artiste, appli, et trois boutons précédent / lecture-pause / suivant.
// Le son reste sur le téléphone ; la carte est une télécommande. Dessin pur.
#pragma once
#include "gfx.h"
#include "theme.h"
#include "phone.h"
#include "phoneui.h"

namespace pg_media {
using namespace gfx;

static const int BTN_Y = 140, BTN_H = 52, CLOSE_Y = 196;
static const int BX[3] = {16, 116, 216}, BW = 88;  // précédent, lecture/pause, suivant

static void glyph(const Surf &s, int i, bool playing, uint16_t c) {
  const float cx = BX[i] + BW / 2.0f, cy = BTN_Y + BTN_H / 2.0f;
  if (i == 1) {
    if (playing) {  // pause : deux barres
      rect(s, (int)cx - 9, (int)cy - 11, 6, 22, c);
      rect(s, (int)cx + 3, (int)cy - 11, 6, 22, c);
    } else {  // lecture : triangle
      float xs[3] = {cx - 8, cx + 12, cx - 8}, ys[3] = {cy - 12, cy, cy + 12};
      polygon(s, xs, ys, 3, c);
    }
    return;
  }
  const float d = i == 2 ? 1 : -1;  // suivant : vers la droite
  for (int k = 0; k < 2; k++) {
    float bx = cx + d * (k * 10 - 8);
    float xs[3] = {bx, bx + d * 11, bx}, ys[3] = {cy - 9, cy, cy + 9};
    polygon(s, xs, ys, 3, c);
  }
  rect(s, (int)(cx + d * 13) - (d > 0 ? 0 : 3), (int)cy - 9, 3, 18, c);
}

static void draw(const Surf &s, const BleMedia &m) {
  rect(s, 0, 20, 320, 208, col::BG);
  char b[64];
  const bool on = m.state != BLE_MEDIA_NONE;
  snprintf(b, sizeof(b), "MUSIQUE%s%s", on && m.app[0] ? " · " : "", on ? m.app : "");
  text(s, FONT_S9, 160, 44, b, col::SEC, AL_C, 1);
  if (!on) {
    text(s, FONT_B17, 160, 92, "Rien en cours", col::TER, AL_C);
    text(s, FONT_M9, 160, 114, "lance la lecture sur le téléphone", col::TER, AL_C);
  } else {
    char l1[64], l2[64];
    pg_phone::twoLines(FONT_B17, m.title[0] ? m.title : "Sans titre", 296, l1, l2, sizeof(l1));
    text(s, FONT_B17, 160, l2[0] ? 76 : 86, l1, col::TXT, AL_C);
    if (l2[0]) text(s, FONT_B17, 160, 98, l2, col::TXT, AL_C);
    pg_phone::fit(FONT_S11, m.artist, 296, b, sizeof(b));
    text(s, FONT_S11, 160, 122, b, col::SEC, AL_C);
  }
  for (int i = 0; i < 3; i++) {
    uint16_t bg = i == 1 ? (on ? col::ACCENT : col::SURF2) : col::SURF2;
    roundRect(s, BX[i], BTN_Y, BW, BTN_H, 14, bg);
    glyph(withBg(s, bg), i, m.state == BLE_MEDIA_PLAYING, i == 1 && on ? col::BG : col::TXT);
  }
  roundRect(s, 110, CLOSE_Y, 100, 26, 8, col::SURF2);
  text(withBg(s, col::SURF2), FONT_S11, 160, CLOSE_Y + 17, "Fermer", col::TXT, AL_C);
}

// 0 rien, 1 précédent, 2 lecture/pause, 3 suivant, 4 fermer
static int hit(int x, int y) {
  if (y >= BTN_Y - 6 && y <= BTN_Y + BTN_H + 4) {
    for (int i = 0; i < 3; i++)
      if (x >= BX[i] - 4 && x <= BX[i] + BW + 4) return i == 0 ? 1 : (i == 1 ? 2 : 3);
    return 0;
  }
  if (y > BTN_Y + BTN_H + 4 || y < 34) return 4;  // en bas (Fermer) ou barre d'état
  return 0;
}

}  // namespace pg_media
