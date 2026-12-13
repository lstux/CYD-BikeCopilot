// Liste plein écran à défilement au doigt : « Destination » (page Direction, case DEST) et « Téléphone »
// (barre d'état : favoris à appeler, dernières notifications).
// Contenu fourni par le tableau de bord : automatique, domicile, fin du dernier trajet, point reçu,
// lieux du téléphone, traces GPX de /routes/. Dessin pur (aucun accès à la SD ni au BLE).
#pragma once
#include "gfx.h"
#include "theme.h"

namespace pg_dest {
using namespace gfx;

enum Kind { K_AUTO, K_HOME, K_LASTTRIP, K_POINT, K_PLACE, K_ROUTE, K_SECTION, K_CONTACT, K_NOTIF, K_INFO, K_MEDIA, K_ACTION };

struct Entry {
  int kind = K_AUTO;
  int index = 0;            // lieu ou trace
  char label[40] = "";
  char tag[14] = "";        // petite étiquette à droite
  bool enabled = true;
  bool active = false;      // destination actuelle
};

static const int MAX_ENTRIES = 48;
static const int TOP = 20, HEAD = 26, ROW = 29, BOTTOM = 226;
static const int LIST_Y = TOP + HEAD;
static const int VISIBLE = (BOTTOM - LIST_Y) / ROW;  // lignes visibles (6)

struct List {
  Entry e[MAX_ENTRIES];
  int n = 0;
  int top = 0;  // première ligne affichée
  int acc = 0;  // glissé accumulé (pixels)
  Entry &add(int kind, const char *label, const char *tag = "", int index = 0) {
    Entry &x = e[n < MAX_ENTRIES ? n++ : MAX_ENTRIES - 1];
    x = Entry();
    x.kind = kind;
    x.index = index;
    snprintf(x.label, sizeof(x.label), "%s", label);
    snprintf(x.tag, sizeof(x.tag), "%s", tag);
    return x;
  }
};

static void drawRows(const Surf &s, const List &l) {
  rect(s, 0, LIST_Y, 320, BOTTOM - LIST_Y + 2, col::BG);
  for (int r = 0; r < VISIBLE && l.top + r < l.n; r++) {
    const Entry &x = l.e[l.top + r];
    int y = LIST_Y + r * ROW;
    if (x.kind == K_SECTION) {
      text(s, FONT_S9, 12, y + ROW - 8, x.label, col::SEC, AL_L, 1);
      continue;
    }
    uint16_t bg = x.active ? col::SURF2 : col::CARD;
    roundRect(s, 6, y + 2, 302, ROW - 4, 7, bg);
    Surf c = withBg(s, bg);
    uint16_t dot = x.active ? col::ACCENT : (x.kind == K_CONTACT || x.kind == K_MEDIA ? col::OK : col::DOT);
    disc(s, 18, y + ROW / 2, 4.0f, dot);
    int tw = x.tag[0] ? textWidth(FONT_M9, x.tag) + 10 : 0;
    text(c, FONT_S13, 30, y + ROW / 2 + 5, x.label, x.enabled ? col::TXT : col::TER, AL_L);
    if (x.tag[0]) {
      rect(s, 300 - tw - 6, y + 4, tw + 6, ROW - 8, bg);  // le libellé trop long passe sous l'étiquette
      text(c, FONT_M9, 300, y + ROW / 2 + 4, x.tag, col::SEC, AL_R);
    }
  }
  if (l.n > VISIBLE) {  // ascenseur
    int h = (BOTTOM - LIST_Y) * VISIBLE / l.n;
    int y = LIST_Y + (BOTTOM - LIST_Y - h) * l.top / (l.n - VISIBLE);
    rect(s, 314, LIST_Y, 3, BOTTOM - LIST_Y, col::BG);
    roundRect(s, 314, y, 3, h, 1.5f, col::TER);
  }
}

static void draw(const Surf &s, const List &l, const char *current, const char *title = "DESTINATION") {
  rect(s, 0, TOP, 320, BOTTOM - TOP + 2, col::BG);
  text(s, FONT_S9, 12, TOP + 16, title, col::SEC, AL_L, 1);
  if (current && current[0]) text(s, FONT_M9, 112, TOP + 16, current, col::ACCENT, AL_L);
  roundRect(s, 252, TOP + 3, 60, 19, 6, col::SURF2);
  text(withBg(s, col::SURF2), FONT_S11, 282, TOP + 17, "Fermer", col::TXT, AL_C);
  drawRows(s, l);
}

// Glissé vertical : défile ligne par ligne ; true s'il faut redessiner les lignes
static bool drag(List &l, int dy) {
  l.acc += dy;
  int old = l.top;
  while (l.acc <= -ROW / 2) { l.top++; l.acc += ROW; }
  while (l.acc >= ROW / 2) { l.top--; l.acc -= ROW; }
  int mx = l.n > VISIBLE ? l.n - VISIBLE : 0;
  if (l.top < 0) l.top = 0;
  if (l.top > mx) l.top = mx;
  return l.top != old;
}

// Ligne touchée (index dans la liste), -1 : Fermer, -2 : rien d'utile
static int hit(const List &l, int x, int y) {
  if (y < LIST_Y) return (x >= 240) ? -1 : -2;
  int r = (y - LIST_Y) / ROW;
  if (r >= VISIBLE || l.top + r >= l.n) return -2;
  const Entry &e = l.e[l.top + r];
  return (e.kind == K_SECTION || e.kind == K_INFO || !e.enabled) ? -2 : l.top + r;
}

}  // namespace pg_dest
