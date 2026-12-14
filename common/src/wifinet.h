// Wi-Fi à la demande (mise à jour du firmware) : éteint par défaut, allumé seulement depuis la page Système.
//  - un réseau mémorisé (Preferences, espace « wifi ») ;
//  - connexion non bloquante (wifiConnect puis wifiTick) ;
//  - portail de configuration : la carte crée un point d'accès BLE_NAME_PREFIX-XXXX (mot de passe
//    WIFI_AP_PASS) ; un téléphone qui s'y connecte (QR code affiché à l'écran) tombe sur une page où il
//    choisit le réseau et saisit son mot de passe. Inspiré du portail de la T4 (Lilygo-T4/src/dashboard/phone).
// À inclure dans un seul fichier .cpp (définitions statiques).
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>

#ifndef WIFI_AP_PASS
#define WIFI_AP_PASS "bikecopilot"
#endif

namespace wnet {

enum State { OFF, CONNECTING, ONLINE, FAILED, PORTAL };

static State state = OFF;
static char ssid[33] = "", pass[65] = "";  // réseau mémorisé
static char apName[32] = "";
static uint32_t t0 = 0, saveAt = 0;
static WebServer *server = nullptr;
static DNSServer dns;
static String scanList[12];
static int scanN = 0;

static void load() {
  Preferences p;
  p.begin("wifi", true);
  p.getString("ssid", ssid, sizeof(ssid));
  p.getString("pass", pass, sizeof(pass));
  p.end();
}

static bool saved() { return ssid[0] != 0; }

static void store(const char *s, const char *pw) {
  snprintf(ssid, sizeof(ssid), "%s", s);
  snprintf(pass, sizeof(pass), "%s", pw);
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();
}

static void forget() {
  ssid[0] = pass[0] = 0;
  Preferences p;
  p.begin("wifi", false);
  p.clear();
  p.end();
}

static void stopPortal() {
  if (server) {
    server->stop();
    delete server;
    server = nullptr;
    dns.stop();
  }
}

// Radio sans mise en veille (bien plus rapide) : seulement quand le Bluetooth est arrêté (sinon la pile abandonne)
static bool noSleep = false;
static void applySleep() { if (noSleep) WiFi.setSleep(false); }

// Éteint complètement le Wi-Fi
static void off() {
  stopPortal();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  state = OFF;
}

static void connect() {
  stopPortal();
  if (!saved()) {
    state = FAILED;
    return;
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  applySleep();
  WiFi.begin(ssid, pass);
  t0 = millis();
  state = CONNECTING;
  Serial.printf("[wifi] connexion à %s\n", ssid);
}

// --- portail ---
static String esc(const String &s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}

static const char PAGE_HEAD[] =
    "<!doctype html><html lang=fr><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'><title>BikeCopilot</title><style>"
    "body{font-family:system-ui,sans-serif;margin:1em auto;max-width:28em;padding:0 1em;background:#11151b;color:#e6eaf0}"
    "input,select,button{width:100%;padding:.7em;margin:.3em 0 .8em;box-sizing:border-box;font-size:1em;"
    "border-radius:8px;border:1px solid #2f3946;background:#1a2029;color:#e6eaf0}"
    "button{background:#29b6f6;color:#11151b;font-weight:600;border:0}</style></head><body>";

static void handleRoot() {
  String h = PAGE_HEAD;
  h += "<h2>BikeCopilot : Wi-Fi</h2><p>Réseau utilisé pour les mises à jour du firmware.</p>"
       "<form method=post action=/save><label>Réseau</label><select name=ssid>";
  for (int i = 0; i < scanN; i++) h += "<option>" + esc(scanList[i]) + "</option>";
  h += "<option value=''>Autre (saisir ci-dessous)</option></select>"
       "<label>Autre réseau (nom)</label><input name=other autocomplete=off>"
       "<label>Mot de passe</label><input name=pass type=password>"
       "<button>Enregistrer</button></form></body></html>";
  server->send(200, "text/html", h);
}

static void handleSave() {
  String s = server->arg("other");
  s.trim();
  if (!s.length()) s = server->arg("ssid");
  String pw = server->arg("pass");
  String h = PAGE_HEAD;
  if (s.length() == 0 || s.length() > 32 || pw.length() > 64) {
    h += "<p>Nom de réseau invalide.</p><p><a href='/' style='color:#29b6f6'>Retour</a></p></body></html>";
    server->send(200, "text/html", h);
    return;
  }
  store(s.c_str(), pw.c_str());
  h += "<h2>Enregistré</h2><p>La carte se connecte à <b>" + esc(s) +
       "</b>. Le résultat s'affiche sur son écran ; tu peux fermer cette page.</p></body></html>";
  server->send(200, "text/html", h);
  saveAt = millis() ? millis() : 1;  // on laisse partir la réponse avant de couper le point d'accès
}

static void handleOther() {  // portail captif : toute adresse renvoie vers la page
  server->sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
  server->send(302, "text/plain", "");
}

// Démarre le portail (scan bloquant d'environ 2 s d'abord). prefix : début du nom du point d'accès.
static void startPortal(const char *prefix) {
  stopPortal();
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks(false, false);
  scanN = 0;
  for (int i = 0; i < n && scanN < 12; i++) {
    String s = WiFi.SSID(i);
    bool dup = s.length() == 0;
    for (int k = 0; k < scanN && !dup; k++) dup = scanList[k] == s;
    if (!dup) scanList[scanN++] = s;
  }
  WiFi.scanDelete();
  snprintf(apName, sizeof(apName), "%s-%04X", prefix, (unsigned)((ESP.getEfuseMac() >> 32) & 0xFFFF));
  WiFi.mode(WIFI_AP);
  applySleep();
  WiFi.softAP(apName, WIFI_AP_PASS);
  dns.start(53, "*", WiFi.softAPIP());
  server = new WebServer(80);
  server->on("/", HTTP_GET, handleRoot);
  server->on("/save", HTTP_POST, handleSave);
  server->onNotFound(handleOther);
  server->begin();
  saveAt = 0;
  state = PORTAL;
  Serial.printf("[wifi] portail : réseau %s, http://%s/\n", apName, WiFi.softAPIP().toString().c_str());
}

// Point d'accès simple (mode Transfert sans réseau enregistré) : pas de portail ni de DNS
static void startAP(const char *prefix) {
  stopPortal();
  WiFi.persistent(false);
  snprintf(apName, sizeof(apName), "%s-%04X", prefix, (unsigned)((ESP.getEfuseMac() >> 32) & 0xFFFF));
  WiFi.mode(WIFI_AP);
  applySleep();
  WiFi.softAP(apName, WIFI_AP_PASS);
  state = ONLINE;
  Serial.printf("[wifi] point d'accès %s, http://%s/\n", apName, WiFi.softAPIP().toString().c_str());
}

static bool isAP() { return (WiFi.getMode() & WIFI_AP) != 0; }

// À appeler souvent tant que le Wi-Fi est allumé
static void tick() {
  uint32_t now = millis();
  if (state == CONNECTING) {
    if (WiFi.status() == WL_CONNECTED) {
      state = ONLINE;
      Serial.printf("[wifi] connecté, IP %s\n", WiFi.localIP().toString().c_str());
    } else if (now - t0 > 15000) {
      Serial.println("[wifi] échec de connexion");
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      state = FAILED;
    }
  } else if (state == PORTAL && server) {
    dns.processNextRequest();
    server->handleClient();
    if (saveAt && now - saveAt > 1500) connect();
  } else if (state == ONLINE && !isAP() && WiFi.status() != WL_CONNECTED) {
    state = FAILED;
  }
}

}  // namespace wnet
