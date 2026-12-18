#pragma once
// Vérification des tuiles à destination et sur la route : branchement de tilecheck.h sur la carte.
// Quand une destination ou une trace est choisie (chooseDest), le balayage démarre 1,5 s plus tard, par petites
// tranches à chaque tour de boucle (un stat() par tuile : rien n'est ouvert, le cache de la carte est intact).
// Le bilan sort en pastille ; les tuiles manquantes sont proposées au mode Préparation (prepmode.h).
#include <sys/stat.h>
#include "tilecheck.h"
#include "phone.h"

namespace rc {

static tcheck::Scan scan;
static bool pending = false, reported = true;
static uint32_t pendingAt = 0;

// La tuile est-elle sur la SD, dans le dossier de thème affiché ? (chemin POSIX, sans ouvrir le fichier)
static bool has(void *, int z, int x, int y) {
  char p[96];
  const char *d = tiles.dir();
  snprintf(p, sizeof(p), "%s%s/%d/%d/%d.raw", SDFS_MOUNT, d[0] ? d : "/tiles_dark", z, x, y);
  struct stat st;
  return stat(p, &st) == 0 && st.st_size > 0;
}

static bool trackPt(void *, int i, double &la, double &lo) {
  if (i < 0 || i >= track.count()) return false;
  la = track.latAt(i);
  lo = track.lonAt(i);
  return true;
}

static bool destPt(void *, int i, double &la, double &lo) {
  if (i != 0 || !destValid) return false;
  la = destLat;
  lo = destLon;
  return true;
}

// Une destination ou une trace vient d'être choisie : à vérifier dans un instant
static void request() {
  pending = true;
  pendingAt = millis();
}

// À chaque tour de boucle. true : balayage fini, n contient le bilan à afficher.
static bool tick(uint32_t now, phone::Notif &n) {
  if (pending && now - pendingAt >= 1500) {
    pending = false;
    if (!sdOk) return false;
    const bool point = (cfg.destMode == DM_POINT && cfg.pointOk) || (cfg.destMode == DM_HOME && cfg.homeOk) || !track.valid();
    if (point && !destValid) {
      scan.stop();
      return false;
    }
    if (point) scan.start(destPt, nullptr, 1, tcheck::PT_ZOOMS, sizeof(tcheck::PT_ZOOMS), tcheck::PT_RADIUS_M, false);
    else scan.start(trackPt, nullptr, track.count(), tcheck::TR_ZOOMS, sizeof(tcheck::TR_ZOOMS), tcheck::TR_RADIUS_M, true);
    reported = false;
  }
  if (scan.done) {
    if (reported) return false;
    reported = true;
    n = phone::Notif();
    snprintf(n.app, sizeof(n.app), "Tuiles");
    snprintf(n.title, sizeof(n.title), "%s", scan.isTrack ? "Sur la route" : "À destination");
    if (scan.missing == 0) snprintf(n.text, sizeof(n.text), "Toutes présentes sur la SD (%lu)", (unsigned long)scan.total);
    else snprintf(n.text, sizeof(n.text), "%lu manquante%s sur %lu : mode Préparation", (unsigned long)scan.missing, scan.missing > 1 ? "s" : "", (unsigned long)scan.total);
    n.at = now;
    Serial.printf("[tuiles] %s : %lu vérifiées, %lu absentes\n", scan.isTrack ? "route" : "destination", (unsigned long)scan.total, (unsigned long)scan.missing);
    return true;
  }
  scan.run(has, nullptr, 4);  // quelques tuiles par tour : l'écran reste fluide
  return false;
}

}  // namespace rc
