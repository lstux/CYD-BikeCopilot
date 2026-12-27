#pragma once
// Mode Préparation (cartes avec Wi-Fi, BOARD_HAS_OTA) : lancé depuis la page Système (bouton « Préparer »),
// il garde le Wi-Fi allumé, ouvre la carte et télécharge les tuiles affichées qui manquent (tiledl.h), depuis
// le serveur de tuiles écrit dans /tiles.url sur la SD (voir tileprep.h et tileserver/README.md).
// « Terminer » (sur la carte ou la page Système) coupe le Wi-Fi ; si le Bluetooth avait été arrêté, la carte
// redémarre pour le relancer, comme après le mode Transfert.
// Inclus par touchdash.h avant syspage.h (utilise tiles, mapPrep…, mapUseTheme, mapLight, page, sdOk).
#include "wifinet.h"
#include "tiledl.h"

static void gotoPage(int p);

namespace prepm {

static bool on = false;
static uint32_t retryAt = 0, lastRefresh = 0;

// Les tuiles de l'écran d'abord, puis (s'il reste de la place) celles qui manquent à destination et sur la route
static void hook(const prep::TileXY *t, int n) {
  prep::TileXY all[prep::Queue::WANT];
  int k = 0;
  for (int i = 0; i < n && k < prep::Queue::WANT; i++) all[k++] = t[i];
  int room = prep::Queue::WANT - k;
  if (room > 8) room = 8;
  if (room > 0) k += rc::scan.offer(rc::has, nullptr, all + k, room);
  tdl::want(all, k);
}

// Lit /tiles.url (modèle d'adresse dans out). false : why dit quoi faire.
static bool server(char *out, size_t n, const char **why) {
  if (!sdOk) {
    *why = "Pas de carte SD";
    return false;
  }
  File f = SDFS.open("/tiles.url", FILE_READ);
  if (!f) {
    *why = "Pas de serveur : /tiles.url sur la SD";
    return false;
  }
  char line[200];
  int l = f.readBytes(line, sizeof(line) - 1);
  f.close();
  line[l < 0 ? 0 : l] = 0;
  if (!prep::makeTemplate(line, out, n)) {
    *why = "/tiles.url : adresse http(s) attendue";
    return false;
  }
  if (prep::forbidden(out)) {  // règlement des serveurs OSM : pas d'usage hors ligne
    *why = "Serveur OSM refusé : hors ligne interdit";
    return false;
  }
  return true;
}

// Les tuiles vont dans le dossier affiché, recolorées à son thème
static void updateTarget() {
  const char *d = tiles.dir();
  tdl::target(d, strstr(d, "light") ? tcol::T_LIGHT : tcol::T_DARK);
}

static void refresh() {
  tdl::Stats st;
  prep::TileXY done[8];
  int n = tdl::takeDone(done, 8, st);
  for (int i = 0; i < n; i++) tiles.forget(done[i].z, (int)done[i].x, (int)done[i].y);
  if (n) mapForce = true;  // nouvelles tuiles : on redessine
  MapPrepView &v = mapPrepView;
  v.ok = false;
  if (st.stopped) snprintf(v.line1, sizeof(v.line1), "%s", st.why);
  else if (wnet::state == wnet::ONLINE) {
    snprintf(v.line1, sizeof(v.line1), "Préparation · %s", wnet::ssid);
    v.ok = true;
  } else if (wnet::state == wnet::CONNECTING) snprintf(v.line1, sizeof(v.line1), "Connexion à %s…", wnet::ssid);
  else snprintf(v.line1, sizeof(v.line1), "Wi-Fi %s perdu", wnet::ssid);
  if (st.failed)  // avec la raison du dernier échec, pour comprendre sans câble série
    snprintf(v.line2, sizeof(v.line2), "%lu ok · %lu échec%s : %s", (unsigned long)st.fetched,
             (unsigned long)st.failed, st.failed > 1 ? "s" : "", st.lastErr);
  else
    snprintf(v.line2, sizeof(v.line2), "%lu tuile%s gardée%s · %d en file", (unsigned long)st.fetched,
             st.fetched > 1 ? "s" : "", st.fetched > 1 ? "s" : "", st.queued);
}

// Wi-Fi connecté (page Système) : démarre le téléchargement et ouvre la carte. false : SD ou mémoire.
static bool begin(const char **why) {
  char tm[128];
  if (!server(tm, sizeof(tm), why)) return false;
  if (!tdl::start(tm)) {
    *why = "Mémoire insuffisante";
    return false;
  }
  on = true;
  mapPrep = true;
  mapPrepHook = hook;
  mapUseTheme(mapLight);
  updateTarget();
  refresh();
  gotoPage(MAP_PAGE_IDX);
  return true;
}

// Arrêt : téléchargement, Wi-Fi ; redémarrage si le Bluetooth était arrêté
static void finish() {
  if (!on) return;
  tdl::stop();
  on = false;
  mapPrep = false;
  mapPrepHook = nullptr;
  wnet::off();
  Serial.println("[prépa] terminée");
  if (bleLinkStopped()) {
    delay(200);
    espos::restart();
  }
  mapUseTheme(mapLight);  // zooms disponibles d'après la SD
  mapForce = true;
}

// À chaque tour de boucle
static void loop(uint32_t now) {
  if (!on) return;
  if (page != 5) wnet::tick();  // la page Système s'en charge quand elle est affichée
  if ((wnet::state == wnet::FAILED || wnet::state == wnet::OFF) && (int32_t)(now - retryAt) >= 0) {
    retryAt = now + 20000;  // réseau perdu : nouvelle tentative toutes les 20 s
    wnet::connect();
  }
  if (now - lastRefresh >= 400) {
    lastRefresh = now;
    updateTarget();
    refresh();
  }
}

}  // namespace prepm
