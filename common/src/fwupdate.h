// Mise à jour du firmware depuis le site du projet (GitHub Pages), lancée depuis la carte (page Système).
// Le site publie pour chaque carte flash/<dossier>/manifest.json (version, taille et md5 du firmware, voir
// tools/site/manifest.py) et firmware.bin. Reprend le principe de HomePlanner (platform/central/src/update.cpp).
//
// Sécurité : HTTPS vérifié avec les autorités de rootcas.h ; taille et md5 contrôlés avant de basculer.
// Retour arrière : le nouveau firmware n'est gardé qu'après FW_VALID_AFTER_MS de fonctionnement ; s'il plante
// avant, le chargeur de démarrage revient au précédent (si le retour arrière est actif dans le framework).
// À inclure dans un seul fichier .cpp. Nécessite UPDATE_URL (dossier du manifest, terminé par « / »).
#pragma once
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_ota_ops.h>
#include "rootcas.h"

#ifndef BC_FW_VERSION
#define BC_FW_VERSION "dev"  // compilation locale ; la CI met la date et le commit (même valeur que le manifest)
#endif
#ifndef FW_VALID_AFTER_MS
#define FW_VALID_AFTER_MS 30000
#endif

// Le framework valide un nouveau firmware dès son démarrage : on préfère attendre qu'il ait tourné un moment.
extern "C" bool verifyRollbackLater() { return true; }

namespace fwup {

struct Info {
  bool checked = false;    // manifest lu
  char latest[40] = "";    // version publiée
  bool differs = false;    // différente de celle qui tourne
  char err[40] = "";       // dernière erreur, en clair
  bool pending = false;    // ce firmware n'est pas encore validé
  char rolledBack[40] = "";  // version revenue en arrière au dernier démarrage
};

static Info info;
static char md5[33] = "";
static int size = 0;

static bool runningPending() {
  esp_ota_img_states_t st;
  const esp_partition_t *run = esp_ota_get_running_partition();
  return run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
}

// Au démarrage : nouveau firmware à valider ? tentative précédente revenue en arrière ?
static void begin() {
  info.pending = runningPending();
  Preferences p;
  p.begin("fwup", false);
  String tried = p.getString("try", "");
  if (tried.length() && !info.pending && tried != BC_FW_VERSION) {
    snprintf(info.rolledBack, sizeof(info.rolledBack), "%s", tried.c_str());
    Serial.printf("[maj] %s est revenue en arrière\n", tried.c_str());
  }
  if (tried.length() && !info.pending) p.remove("try");
  p.end();
  if (info.pending) Serial.println("[maj] nouveau firmware : validé après 30 s de fonctionnement");
}

// Dans loop() : valide le nouveau firmware une fois qu'il a tourné assez longtemps.
static void tick(uint32_t now) {
  if (info.pending && now > FW_VALID_AFTER_MS) {
    esp_ota_mark_app_valid_cancel_rollback();
    info.pending = false;
    Preferences p;
    p.begin("fwup", false);
    p.remove("try");
    p.end();
    Serial.println("[maj] nouveau firmware validé");
  }
}

static bool open(HTTPClient &http, WiFiClientSecure &tls, const char *file, int &code) {
  tls.setCACert(UPDATE_ROOT_CAS);
  http.setConnectTimeout(8000);
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  String url = String(UPDATE_URL) + file;
  if (!http.begin(tls, url)) {
    code = -1;
    return false;
  }
  http.setUserAgent("BikeCopilot/" BC_FW_VERSION);
  code = http.GET();
  return code == 200;
}

// Valeur d'une clé dans un petit JSON plat (le manifest), sans bibliothèque : "clé": "texte" ou "clé": nombre
static String jsonValue(const String &body, const char *key) {
  String k = String("\"") + key + "\"";
  int i = body.indexOf(k);
  if (i < 0) return "";
  i = body.indexOf(':', i + k.length());
  if (i < 0) return "";
  i++;
  while (i < (int)body.length() && (body[i] == ' ' || body[i] == '\n' || body[i] == '\r')) i++;
  if (i < (int)body.length() && body[i] == '"') {
    int e = body.indexOf('"', i + 1);
    return e > i ? body.substring(i + 1, e) : "";
  }
  int e = i;
  while (e < (int)body.length() && isdigit((unsigned char)body[e])) e++;
  return body.substring(i, e);
}

// Lit le manifest (Wi-Fi connecté). false en cas d'erreur (voir info.err).
static bool check() {
  WiFiClientSecure tls;
  HTTPClient http;
  int code = 0;
  info.err[0] = 0;
  if (!open(http, tls, "manifest.json", code)) {
    if (code > 0) snprintf(info.err, sizeof(info.err), "site : erreur %d", code);
    else snprintf(info.err, sizeof(info.err), "site injoignable");
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();
  String v = jsonValue(body, "version");
  if (!v.length()) {
    snprintf(info.err, sizeof(info.err), "manifest illisible");
    return false;
  }
  snprintf(info.latest, sizeof(info.latest), "%s", v.c_str());
  snprintf(md5, sizeof(md5), "%s", jsonValue(body, "md5").c_str());
  size = jsonValue(body, "size").toInt();
  info.differs = v != BC_FW_VERSION;
  info.checked = true;
  Serial.printf("[maj] publiée : %s, installée : %s\n", info.latest, BC_FW_VERSION);
  return true;
}

// Télécharge et installe la version publiée, puis redémarre. progress(pourcentage) est appelée pendant
// l'écriture. Ne revient qu'en cas d'échec (voir info.err) : le firmware actuel reste en place.
static bool install(void (*progress)(int pct)) {
#ifdef ESPOS_APP
  // L'autre emplacement de la flash contient EspOS : ne jamais écrire dessus.
  (void)progress;
  snprintf(info.err, sizeof(info.err), "mise à jour par EspOS");
  return false;
#else
  if (!info.checked && !check()) return false;
  WiFiClientSecure tls;
  HTTPClient http;
  int code = 0;
  if (!open(http, tls, "firmware.bin", code)) {
    snprintf(info.err, sizeof(info.err), "téléchargement : erreur %d", code);
    http.end();
    return false;
  }
  int len = http.getSize();
  if (len < 100000 || (size && len != size)) {
    snprintf(info.err, sizeof(info.err), "taille inattendue");
    http.end();
    return false;
  }
  if (!Update.begin(len)) {
    snprintf(info.err, sizeof(info.err), "pas de place pour la mise à jour");
    http.end();
    return false;
  }
  if (strlen(md5) == 32) Update.setMD5(md5);
  static void (*cb)(int) = nullptr;
  cb = progress;
  static int last = -1;
  last = -1;
  Update.onProgress([](size_t done, size_t total) {
    int pct = total ? (int)(done * 100 / total) : 0;
    if (pct != last && cb) cb(pct);
    last = pct;
  });
  size_t written = Update.writeStream(*http.getStreamPtr());
  http.end();
  if (written != (size_t)len || !Update.end()) {
    snprintf(info.err, sizeof(info.err), "écriture : erreur %d", Update.getError());
    Update.abort();
    return false;
  }
  Preferences p;
  p.begin("fwup", false);
  p.putString("try", info.latest);  // si on revient en arrière, on le saura au démarrage
  p.end();
  Serial.println("[maj] installée, redémarrage");
  delay(500);
  ESP.restart();
  return true;
#endif
}

}  // namespace fwup
