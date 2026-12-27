// Page « Système » (cartes avec mise à jour, BOARD_HAS_OTA) : version, réseau Wi-Fi, vérification et
// installation d'une mise à jour depuis le site du projet. Le Wi-Fi n'est allumé que pour ces actions et
// s'éteint en quittant la page. Inclus par touchdash.h (utilise tft, col::, BLE_NAME_PREFIX).
#pragma once
#include "hud.h"
#include "espos.h"
#include "wifinet.h"
#include "fwupdate.h"
#include "sdweb.h"
#include "qrcode.h"  // générateur de QR code d'ESP-IDF (esp_qrcode_generate)

namespace sys {
using namespace gfx;

enum Pending { P_NONE, P_CHECK, P_INSTALL, P_TRANSFER, P_PREP };
static Pending pending = P_NONE;
static char msg[48] = "";
static uint16_t msgColor = col::SEC;
static wnet::State shown = wnet::OFF;
static const int ROW_H = 22;
static const int GA_Y = 21, GB_Y = 102, GC_Y = 161;  // titres des groupes
static const int MSG_Y = 197;
enum Action { A_NONE, A_FLIP, A_QUIT };
#ifdef ESPOS_APP
static const Pending AFTER_SETUP = P_NONE;   // pas de mise à jour par le site
#else
static const Pending AFTER_SETUP = P_CHECK;  // réseau configuré : vérification directe
#endif

static Surf screen() { return onScreen(tft, col::BG); }

static void setMsg(const char *m, uint16_t c = col::SEC) {
  snprintf(msg, sizeof(msg), "%s", m);
  msgColor = c;
}

static void button(const Surf &s, int xr, int cy, int w, const char *label, bool primary, bool enabled = true) {
  uint16_t bg = !enabled ? col::SURF2 : (primary ? col::ACCENT : col::SURF2);
  roundRect(s, xr - w, cy - 8, w, 17, 6, bg);
  text(withBg(s, bg), FONT_S11, xr - w / 2, cy + 4, label, !enabled ? col::TER : (primary ? col::BG : col::TXT), AL_C);
}

static void row(const Surf &s, int y, bool first, bool last, const char *label, const char *value, uint16_t vc) {
  rect(s, 7, y + (first ? 1 : 0), 306, ROW_H - (first ? 1 : 0), col::CARD);
  if (!last) hline(s, 6, y + ROW_H - 1, 308, col::BORDER);
  Surf c = withBg(s, col::CARD);
  int lw = text(c, FONT_S13, 14, y + ROW_H / 2 + 5, label, col::TXT);
  if (value && value[0]) text(c, FONT_M9, 14 + lw + 8, y + ROW_H / 2 + 4, value, vc);
}

static void drawMessage() {
  Surf s = screen();
  rect(s, 0, MSG_Y, 320, 28, col::BG);
  if (msg[0]) text(s, FONT_S11, 160, MSG_Y + 14, msg, msgColor, AL_C);
}

// Barre de progression pendant le téléchargement
static void progress(int pct) {
  Surf s = screen();
  rect(s, 0, MSG_Y, 320, 28, col::BG);
  char b[32];
  snprintf(b, sizeof(b), "Téléchargement %d %%", pct);
  text(s, FONT_S11, 160, MSG_Y + 10, b, col::TXT, AL_C);
  roundRect(s, 30, MSG_Y + 16, 260, 7, 3.5f, col::SURF2);
  if (pct > 0) roundRect(s, 30, MSG_Y + 16, 260 * pct / 100 < 7 ? 7 : 260 * pct / 100, 7, 3.5f, col::ACCENT);
}

static void drawMain() {
  Surf s = screen();
  rect(s, 0, 20, 320, 206, col::BG);
  const fwup::Info &fi = fwup::info;
  // --- firmware ---
  text(s, FONT_S9, 12, GA_Y + 8, "FIRMWARE", col::SEC, AL_L, 1);
  card(s, 5, GA_Y + 11, 310, 3 * ROW_H, 11, col::CARD, col::BORDER);
  int y = GA_Y + 11;
  row(s, y, true, false, "Installée", BC_FW_VERSION, col::SEC);
  if (fi.pending) text(withBg(s, col::CARD), FONT_M9, 307, y + ROW_H / 2 + 4, "à valider", col::AMBER, AL_R);
  y += ROW_H;
#ifdef ESPOS_APP
  row(s, y, false, false, "Mise à jour", "remplacer le .bin dans /sd/bin", col::SEC);
  y += ROW_H;
  row(s, y, false, true, "EspOS", espos::hasOs ? "" : "absent", col::SEC);
  button(s, 307, y + ROW_H / 2, 70, "Quitter", true, espos::hasOs && !prepm::on);
#else
  const char *pub = fi.checked ? fi.latest : "pas encore vérifiée";
  row(s, y, false, false, "Publiée", pub, fi.checked && fi.differs ? col::ACCENT : col::SEC);
  if (fi.checked && !fi.differs) text(withBg(s, col::CARD), FONT_M9, 307, y + ROW_H / 2 + 4, "à jour", col::OK, AL_R);
  y += ROW_H;
  row(s, y, false, true, "Mise à jour", "", col::SEC);
  bool canInstall = fi.checked && fi.differs;
  button(s, 307, y + ROW_H / 2, 70, "Installer", true, canInstall);
  button(s, 307 - 78, y + ROW_H / 2, 70, "Vérifier", !canInstall);
#endif
  // --- Wi-Fi ---
  text(s, FONT_S9, 12, GB_Y + 8, "WI-FI (ALLUMÉ À LA DEMANDE)", col::SEC, AL_L, 1);
  card(s, 5, GB_Y + 11, 310, 2 * ROW_H, 11, col::CARD, col::BORDER);
  y = GB_Y + 11;
  const char *st = wnet::state == wnet::ONLINE ? "connecté" : (wnet::state == wnet::CONNECTING ? "connexion…" : "");
  char net[48];
  snprintf(net, sizeof(net), "%s%s%s", wnet::saved() ? wnet::ssid : "aucun", st[0] ? " · " : "", st);
  row(s, y, true, false, "Réseau", net, wnet::saved() ? col::SEC : col::TER);
  button(s, 307, y + ROW_H / 2, 70, "Transfert", !prepm::on, !prepm::on);
  button(s, 307 - 78, y + ROW_H / 2, 70, prepm::on ? "Terminer" : "Préparer", prepm::on);
  y += ROW_H;
  row(s, y, false, true, "Réglage", "", col::SEC);
  button(s, 307, y + ROW_H / 2, 70, "Oublier", false, wnet::saved());
  button(s, 307 - 78, y + ROW_H / 2, 70, "Configurer", false);
  // --- écran ---
  text(s, FONT_S9, 12, GC_Y + 8, "ÉCRAN", col::SEC, AL_L, 1);
  card(s, 5, GC_Y + 11, 310, ROW_H, 11, col::CARD, col::BORDER);
  y = GC_Y + 11;
  char ob[24];
  snprintf(ob, sizeof(ob), "%d/%d  (0x%02X)", dispIdx + 1, DISP_N, dispOrient() & 0xFF);
  row(s, y, true, true, "Orientation", ob, col::SEC);
  button(s, 307, y + ROW_H / 2, 70, "Changer", false, DISP_N > 1);
  if (!msg[0] && fi.rolledBack[0]) {
    char b[48];
    snprintf(b, sizeof(b), "%s n'a pas démarré : version précédente", fi.rolledBack);
    setMsg(b, col::AMBER);
  }
  drawMessage();
}

// --- écran du portail : QR code pour rejoindre le point d'accès, puis page de configuration ---
static int qrX = 0, qrY = 0, qrScale = 3;
static void qrDraw(esp_qrcode_handle_t q) {
  int n = esp_qrcode_get_size(q);
  qrScale = n <= 33 ? 4 : 3;
  int w = (n + 4) * qrScale;
  tft.fillRect(qrX, qrY, w, w, 0xFFFF);
  for (int yy = 0; yy < n; yy++)
    for (int xx = 0; xx < n; xx++)
      if (esp_qrcode_get_module(q, xx, yy)) tft.fillRect(qrX + (xx + 2) * qrScale, qrY + (yy + 2) * qrScale, qrScale, qrScale, 0x0000);
}

static void drawPortal() {
  Surf s = screen();
  rect(s, 0, 20, 320, 206, col::BG);
  char wifi[96];
  snprintf(wifi, sizeof(wifi), "WIFI:T:WPA;S:%s;P:%s;;", wnet::apName, WIFI_AP_PASS);
  qrX = 8;
  qrY = 30;
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func = qrDraw;
  cfg.max_qrcode_version = 6;
  esp_qrcode_generate(&cfg, wifi);
  int x = 168;
  text(s, FONT_B13, x, 44, "Configurer le Wi-Fi", col::TXT);
  text(s, FONT_M9, x, 64, "1. Scanne le QR code, ou", col::SEC);
  text(s, FONT_M9, x, 78, "rejoins le réseau :", col::SEC);
  text(s, FONT_S11, x, 94, wnet::apName, col::ACCENT);
  char pw[40];
  snprintf(pw, sizeof(pw), "mot de passe : %s", WIFI_AP_PASS);
  text(s, FONT_M9, x, 109, pw, col::SEC);
  text(s, FONT_M9, x, 129, "2. Sur la page qui s'ouvre", col::SEC);
  text(s, FONT_M9, x, 143, "(sinon : 192.168.4.1),", col::SEC);
  text(s, FONT_M9, x, 157, "choisis ton réseau.", col::SEC);
  button(s, 307, 196, 80, "Annuler", false);
}

// --- mode Transfert : serveur web de la carte SD ---
static uint32_t shownFiles = 0xFFFFFFFF;

static void drawTransferStats() {
  Surf s = screen();
  rect(s, 168, 150, 152, 30, col::BG);
  char b[40];
  snprintf(b, sizeof(b), "%lu fichier(s) reçu(s)", (unsigned long)sdweb::files);
  text(s, FONT_M9, 168, 162, b, col::SEC);
  snprintf(b, sizeof(b), "%.1f Mo", sdweb::bytes / 1048576.0);
  text(s, FONT_M9, 168, 176, b, col::SEC);
  shownFiles = sdweb::files;
}

static void drawTransfer() {
  Surf s = screen();
  rect(s, 0, 20, 320, 206, col::BG);
  bool ap = wnet::isAP();
  String ip = ap ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  char qr[96];
  if (ap) snprintf(qr, sizeof(qr), "WIFI:T:WPA;S:%s;P:%s;;", wnet::apName, WIFI_AP_PASS);
  else snprintf(qr, sizeof(qr), "http://%s/", ip.c_str());
  qrX = 8;
  qrY = 30;
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func = qrDraw;
  cfg.max_qrcode_version = 6;
  esp_qrcode_generate(&cfg, qr);
  int x = 168;
  text(s, FONT_B13, x, 44, "Transfert de fichiers", col::TXT);
  char b[64];
  if (ap) {
    text(s, FONT_M9, x, 62, "Rejoins le réseau (QR code) :", col::SEC);
    text(s, FONT_S11, x, 77, wnet::apName, col::ACCENT);
    snprintf(b, sizeof(b), "mot de passe : %s", WIFI_AP_PASS);
    text(s, FONT_M9, x, 91, b, col::SEC);
  } else {
    text(s, FONT_M9, x, 62, "Sur le même réseau Wi-Fi,", col::SEC);
    text(s, FONT_M9, x, 76, "ouvre dans un navigateur :", col::SEC);
  }
  snprintf(b, sizeof(b), "http://%s", ip.c_str());
  text(s, FONT_S11, x, ap ? 111 : 96, b, col::ACCENT);
  snprintf(b, sizeof(b), "%s.local", sdweb::host);
  text(s, FONT_M9, x, ap ? 126 : 112, b, col::SEC);
  drawTransferStats();
  button(s, 307, 204, 80, "Arrêter", false);
}

// Wi-Fi : le Bluetooth est arrêté d'abord (mémoire, radio sans veille) ; il revient au redémarrage de la carte.
static void wifiPrep() {
  bleLinkStop();
  wnet::noSleep = bleLinkStopped();
}

static void bleBack() {
  if (bleLinkStopped()) {
    delay(200);
    espos::restart();
  }
}

static void stopTransfer() {
  sdweb::stop();
  wnet::off();
  pending = P_NONE;
  bleBack();
}

static void startServer() {
  sdweb::begin(BLE_NAME_PREFIX, BLE_NAME_PREFIX);
  setMsg("");
}

static void draw() {
  if (wnet::state == wnet::PORTAL) drawPortal();
  else if (sdweb::running()) drawTransfer();
  else drawMain();
  shown = wnet::state;
}

static void enter() {
  wnet::load();
  if (!msg[0]) setMsg("");
  draw();
}

// En quittant la page : Wi-Fi éteint (sauf en mode Préparation : il sert à la carte)
static void leave() {
  if (prepm::on) {
    msg[0] = 0;
    return;
  }
  sdweb::stop();
  if (wnet::state != wnet::OFF) wnet::off();
  pending = P_NONE;
  msg[0] = 0;
  bleBack();
}

static void needWifi(Pending p) {
  pending = p;
  if (wnet::state == wnet::ONLINE) return;
  wifiPrep();
  if (!wnet::saved()) {
    setMsg("Recherche des réseaux…", col::TXT);
    drawMessage();
    wnet::startPortal(BLE_NAME_PREFIX);
    draw();
    return;
  }
  char b[48];
  snprintf(b, sizeof(b), "Connexion à %s…", wnet::ssid);
  setMsg(b, col::TXT);
  wnet::connect();
  draw();
}

static int tap(int x, int y) {
  if (sdweb::running()) {
    if (x >= 220 && y >= 186 && y <= 222) {  // Arrêter
      stopTransfer();
      setMsg("Transfert arrêté");
      draw();
    }
    return A_NONE;
  }
  if (wnet::state == wnet::PORTAL) {
    if (x >= 220 && y >= 180 && y <= 214) {  // Annuler
      wnet::off();
      pending = P_NONE;
      setMsg("");
      draw();
      bleBack();
    }
    return A_NONE;
  }
  int r6 = GC_Y + 11;
  if (y >= r6 && y < r6 + ROW_H && x >= 237 && DISP_N > 1) return A_FLIP;  // orientation suivante
  int r3 = GA_Y + 11 + 2 * ROW_H, r5 = GB_Y + 11 + ROW_H, r4 = GB_Y + 11;
  if (y >= r4 && y < r4 + ROW_H && x >= 159 && x < 237) {  // Préparer : tuiles de la carte par le Wi-Fi
    if (prepm::on) {
      prepm::finish();
      setMsg("Préparation terminée");
      draw();
    } else {
      char tm[128];
      const char *why = "";
      if (prepm::server(tm, sizeof(tm), &why)) {  // serveur de tuiles d'abord : pas de Wi-Fi pour rien
        needWifi(P_PREP);
      } else {
        setMsg(why, col::AMBER);
        draw();
      }
    }
    return A_NONE;
  }
  if (prepm::on) return A_NONE;  // pendant la préparation : le Wi-Fi est pris
  if (y >= r4 && y < r4 + ROW_H && x >= 237) {  // Transfert : réseau enregistré, sinon point d'accès de la carte
    pending = P_TRANSFER;
    wifiPrep();
    if (wnet::state == wnet::ONLINE) {
      startServer();
      draw();
    } else if (wnet::saved()) {
      char b[48];
      snprintf(b, sizeof(b), "Connexion à %s…", wnet::ssid);
      setMsg(b, col::TXT);
      wnet::connect();
      draw();
    } else {
      wnet::startAP(BLE_NAME_PREFIX);
      startServer();
      draw();
    }
    return A_NONE;
  }
  if (y >= r3 && y < r3 + ROW_H) {
#ifdef ESPOS_APP
    if (x >= 237 && espos::hasOs) return A_QUIT;
#else
    if (x >= 237) {
      if (fwup::info.checked && fwup::info.differs) needWifi(P_INSTALL);
    } else if (x >= 159) {
      needWifi(P_CHECK);
    }
#endif
  } else if (y >= r5 && y < r5 + ROW_H) {
    if (x >= 237 && wnet::saved()) {
      wnet::off();
      wnet::forget();
      setMsg("Réseau oublié");
      draw();
    } else if (x >= 159 && x < 237) {
      pending = AFTER_SETUP;
      wifiPrep();
      setMsg("Recherche des réseaux…", col::TXT);
      drawMessage();
      wnet::startPortal(BLE_NAME_PREFIX);
      draw();
    }
  }
  return A_NONE;
}

// À appeler à chaque tour tant que la page est affichée
static void loop() {
  if (wnet::state == wnet::OFF) return;
  wnet::tick();
  if (sdweb::running()) {
    sdweb::tick();
    static uint32_t lastStats = 0;
    if (sdweb::files != shownFiles && millis() - lastStats > 1000) {
      lastStats = millis();
      drawTransferStats();
    }
    return;
  }
  if (wnet::state != shown) {
    if (wnet::state == wnet::FAILED && pending == P_TRANSFER) {  // réseau absent : point d'accès de la carte
      wnet::startAP(BLE_NAME_PREFIX);
      startServer();
      draw();
      return;
    }
    if (wnet::state == wnet::FAILED) {
      char b[48];
      snprintf(b, sizeof(b), "Connexion à %s impossible", wnet::ssid);
      setMsg(b, col::AMBER);
      pending = P_NONE;
      wnet::state = wnet::OFF;
    }
    draw();
  }
#ifdef ESPOS_APP
  if (wnet::state == wnet::ONLINE && pending == P_NONE && !prepm::on) {  // réseau configuré : rien d'autre à faire
    wnet::off();
    setMsg("Réseau enregistré", col::OK);
    draw();
    return;
  }
#endif
  if (wnet::state != wnet::ONLINE || pending == P_NONE) return;
  Pending p = pending;
  pending = P_NONE;
  if (p == P_TRANSFER) {
    startServer();
    draw();
    return;
  }
  if (p == P_PREP) {
    const char *why = "";
    if (!prepm::begin(&why)) {  // sinon la carte s'affiche
      wnet::off();
      setMsg(why, col::AMBER);
      draw();
      bleBack();
    }
    return;
  }
  if (p == P_CHECK || !fwup::info.checked) {
    setMsg("Vérification…", col::TXT);
    drawMessage();
    if (!fwup::check()) setMsg(fwup::info.err, col::AMBER);
    else setMsg(fwup::info.differs ? "Nouvelle version disponible" : "Firmware à jour", fwup::info.differs ? col::ACCENT : col::OK);
    if (!fwup::info.differs) wnet::off();  // rien à installer : Wi-Fi coupé
    draw();
    if (p == P_CHECK) return;
  }
  if (p == P_INSTALL && fwup::info.differs) {
    progress(0);
    fwup::install(progress);  // ne revient qu'en cas d'échec
    setMsg(fwup::info.err, col::RED);
    draw();
  }
}

}  // namespace sys
