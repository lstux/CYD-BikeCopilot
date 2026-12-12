// Choix de la source de position : GPS série de la carte, téléphone (BLE-Companion), ou automatique.
// Logique pure (pas d'Arduino) : testable sur PC.
//
// Auto : le GPS de la carte d'abord (plus précis, satellites et HDOP connus) ; le téléphone prend le relais
// quand le GPS n'a pas de position (absent, pas encore de fix, tunnel…). Le retour au GPS attend que sa
// position soit valide depuis POS_GPS_BACK_MS, pour ne pas basculer sans arrêt sur un fix intermittent.
// La Fix produite a son propre compteur seq (incrémenté à chaque nouveau point de la source retenue).
#pragma once
#include <stdint.h>
#include "fix.h"

enum PosMode { PM_AUTO = 0, PM_GPS = 1, PM_PHONE = 2 };
enum PosSrc { PS_NONE = 0, PS_GPS = 1, PS_PHONE = 2 };

#ifndef POS_GPS_BACK_MS
#define POS_GPS_BACK_MS 3000
#endif

struct PosSelector {
  int active = PS_NONE;  // source retenue pour la Fix produite
  uint32_t gpsValidSince = 0;
  uint32_t lastGpsSeq = 0, lastPhoneSeq = 0;
  bool phoneAccValid = false;
  float phoneAcc = 0;

  // gps / phone : Fix de chaque source ; out : Fix lue par le reste du code.
  void update(int mode, const Fix &gps, const Fix &phone, bool accValid, float acc, uint32_t now, Fix &out) {
    phoneAccValid = accValid;
    phoneAcc = acc;
    if (gps.valid) {
      if (gpsValidSince == 0) gpsValidSince = now ? now : 1;
    } else {
      gpsValidSince = 0;
    }
    int want;
    if (mode == PM_GPS) want = PS_GPS;
    else if (mode == PM_PHONE) want = PS_PHONE;
    else if (gps.valid && (active != PS_PHONE || now - gpsValidSince >= POS_GPS_BACK_MS)) want = PS_GPS;
    else if (phone.valid) want = PS_PHONE;
    else if (gps.valid) want = PS_GPS;  // téléphone muet : on garde le GPS même s'il vient de revenir
    else want = active == PS_NONE ? PS_GPS : active;  // aucune position : on reste sur la dernière source

    const Fix &src = want == PS_PHONE ? phone : gps;
    uint32_t &lastSeq = want == PS_PHONE ? lastPhoneSeq : lastGpsSeq;
    uint32_t seq = out.seq;
    bool changed = want != active;
    bool isNew = src.seq != lastSeq;
    lastGpsSeq = gps.seq;  // les deux compteurs suivent leur source, retenue ou non
    lastPhoneSeq = phone.seq;
    active = want;

    bool keepPos = !src.valid && out.lat != 0;  // pas de position : on garde les dernières coordonnées
    double la = out.lat, lo = out.lon;
    out = src;
    if (keepPos && src.lat == 0 && src.lon == 0) {
      out.lat = la;
      out.lon = lo;
    }
    out.seq = seq + ((isNew || changed) && src.valid ? 1 : 0);
    // Heure : celle de l'autre source si la source retenue n'en a pas (GPS sans fix mais téléphone à l'heure…)
    const Fix &other = want == PS_PHONE ? gps : phone;
    if (!out.timeValid && other.timeValid) {
      out.timeValid = true;
      out.hour = other.hour;
      out.minute = other.minute;
      out.second = other.second;
    }
    if (!out.dateValid && other.dateValid) {
      out.dateValid = true;
      out.year = other.year;
      out.month = other.month;
      out.day = other.day;
    }
  }

  // Précision suffisante pour déclarer « en mouvement » (filtre de vitesse)
  bool qualityOk(const Fix &f, int minSats, float hdopMax, float accMax) const {
    if (active == PS_PHONE) return !phoneAccValid || phoneAcc <= accMax;
    return f.sats >= minSats && f.hdopValid && f.hdop <= hdopMax;
  }
};
