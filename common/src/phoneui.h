// Affichage des fonctions « téléphone » (protocole v1.2) : bandeau de notification, écran d'appel.
// La liste « Téléphone » (favoris + notifications) réutilise destlist.h. Dessin pur.
#pragma once
#include "gfx.h"
#include "theme.h"
#include "phone.h"

namespace pg_phone {
using namespace gfx;

// Copie str dans out en la coupant (« … ») pour tenir dans maxW pixels, sans couper un caractère UTF-8.
static void fit(const FontDef &f, const char *str, int maxW, char *out, size_t max) {
  snprintf(out, max, "%s", str);
  if (textWidth(f, out) <= maxW) return;
  size_t n = strlen(out);
  char tmp[160];
  while (n > 0) {
    n--;
    while (n > 0 && ((uint8_t)out[n] & 0xC0) == 0x80) n--;  // début du caractère précédent
    snprintf(tmp, sizeof(tmp), "%.*s…", (int)n, out);
    if (textWidth(f, tmp) <= maxW) break;
  }
  snprintf(out, max, "%s", tmp);
}

// Coupe un texte en deux lignes (au dernier espace qui tient), la seconde terminée par « … » si besoin.
static void twoLines(const FontDef &f, const char *str, int maxW, char *l1, char *l2, size_t max) {
  l1[0] = l2[0] = 0;
  size_t len = strlen(str), cut = 0, lastSpace = 0;
  char tmp[160];
  for (size_t i = 1; i <= len && i < sizeof(tmp); i++) {
    if (i < len && ((uint8_t)str[i] & 0xC0) == 0x80) continue;
    snprintf(tmp, sizeof(tmp), "%.*s", (int)i, str);
    if (textWidth(f, tmp) > maxW) break;
    cut = i;
    if (i < len && str[i] == ' ') lastSpace = i;
  }
  if (cut >= len) {
    snprintf(l1, max, "%s", str);
    return;
  }
  size_t c = lastSpace > cut / 2 ? lastSpace : cut;
  snprintf(l1, max, "%.*s", (int)c, str);
  const char *rest = str + c;
  while (*rest == ' ') rest++;
  fit(f, rest, maxW, l2, max);
}

static const char *kindLabel(uint8_t k) {
  switch (k) {
    case BLE_NOTIF_MESSAGE: return "MESSAGE";
    case BLE_NOTIF_MISSED_CALL: return "APPEL MANQUÉ";
    default: return "NOTIFICATION";
  }
}

// --- bandeau de notification (sous la barre d'état) ---
static const int BAN_Y = 22, BAN_H = 62;

static void drawBanner(const Surf &s, const phone::Notif &n) {
  uint16_t accent = n.kind == BLE_NOTIF_MISSED_CALL ? col::RED : col::ACCENT;
  card(s, 4, BAN_Y, 312, BAN_H, 10, col::CARD, accent);
  Surf c = withBg(s, col::CARD);
  char b[160], l1[160], l2[160];
  snprintf(b, sizeof(b), "%s%s%s", kindLabel(n.kind), n.app[0] ? " · " : "", n.app);
  fit(FONT_S9, b, 290, l1, sizeof(l1));
  text(c, FONT_S9, 14, BAN_Y + 14, l1, accent, AL_L, 1);
  fit(FONT_S13, n.title[0] ? n.title : n.app, 290, l1, sizeof(l1));
  text(c, FONT_S13, 14, BAN_Y + 32, l1, col::TXT);
  twoLines(FONT_M9, n.text, 290, l1, l2, sizeof(l1));
  text(c, FONT_M9, 14, BAN_Y + 46, l1, col::SEC);
  if (l2[0]) text(c, FONT_M9, 14, BAN_Y + 58, l2, col::SEC);
}

static bool bannerHit(int x, int y) { return y >= BAN_Y && y < BAN_Y + BAN_H; }

// --- écran d'appel ---
static const int BTN_Y = 168, BTN_H = 40;

static void drawCall(const Surf &s, uint8_t state, const char *name, uint32_t elapsedS) {
  rect(s, 0, 20, 320, 208, col::BG);
  text(s, FONT_S9, 160, 50, state == BLE_CALL_RINGING ? "APPEL ENTRANT" : "EN APPEL", col::SEC, AL_C, 1);
  char b[64];
  fit(FONT_B17, name[0] ? name : "Numéro masqué", 296, b, sizeof(b));  // B21 ne contient que des chiffres
  text(s, FONT_B17, 160, 90, b, col::TXT, AL_C);
  if (state == BLE_CALL_ACTIVE) {
    snprintf(b, sizeof(b), "%lu:%02lu", (unsigned long)(elapsedS / 60), (unsigned long)(elapsedS % 60));
    text(s, FONT_S13, 160, 122, b, col::OK, AL_C);
  } else {
    text(s, FONT_M9, 160, 122, "le son passe par le téléphone ou le casque", col::TER, AL_C);
  }
  // deux boutons : gauche = Refuser / Raccrocher (rouge), droite = Décrocher (vert) ou Masquer
  roundRect(s, 16, BTN_Y, 136, BTN_H, 12, col::RED);
  text(withBg(s, col::RED), FONT_S13, 84, BTN_Y + 26, state == BLE_CALL_RINGING ? "Refuser" : "Raccrocher", col::WHITE, AL_C);
  uint16_t rc = state == BLE_CALL_RINGING ? col::OK : col::SURF2;
  roundRect(s, 168, BTN_Y, 136, BTN_H, 12, rc);
  text(withBg(s, rc), FONT_S13, 236, BTN_Y + 26, state == BLE_CALL_RINGING ? "Décrocher" : "Masquer",
       state == BLE_CALL_RINGING ? col::BG : col::TXT, AL_C);
}

// Durée affichée pendant l'appel (à redessiner chaque seconde)
static void drawCallTimer(const Surf &s, uint32_t elapsedS) {
  rect(s, 100, 108, 120, 20, col::BG);
  char b[16];
  snprintf(b, sizeof(b), "%lu:%02lu", (unsigned long)(elapsedS / 60), (unsigned long)(elapsedS % 60));
  text(s, FONT_S13, 160, 122, b, col::OK, AL_C);
}

// 0 : rien, 1 : bouton gauche (refuser / raccrocher), 2 : bouton droit (décrocher / masquer)
static int callHit(int x, int y) {
  if (y < BTN_Y - 6 || y > BTN_Y + BTN_H + 6) return 0;
  if (x >= 10 && x <= 158) return 1;
  if (x >= 162 && x <= 310) return 2;
  return 0;
}

// --- appairage Bluetooth : code à taper sur le téléphone ---
static void drawPair(const Surf &s, uint32_t passkey) {
  rect(s, 0, 20, 320, 208, col::BG);
  card(s, 16, 34, 288, 180, 14, col::CARD, col::BORDER);
  Surf c = withBg(s, col::CARD);
  text(c, FONT_S9, 160, 58, "APPAIRAGE BLUETOOTH", col::SEC, AL_C, 1);
  text(c, FONT_S11, 160, 84, "Tape ce code sur le téléphone :", col::TXT, AL_C);
  char b[12];
  snprintf(b, sizeof(b), "%03lu %03lu", (unsigned long)(passkey / 1000), (unsigned long)(passkey % 1000));
  text(c, FONT_B30, 160, 136, b, col::ACCENT, AL_C);  // B30 : chiffres et espace
  text(c, FONT_M9, 160, 170, "la liaison sera chiffrée, le téléphone retenu", col::TER, AL_C);
  text(c, FONT_M9, 160, 196, "toucher pour masquer", col::TER, AL_C);
}

}  // namespace pg_phone
