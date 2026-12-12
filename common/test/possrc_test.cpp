// Tests sur PC du choix de la source de position (common/src/possrc.h).
// Usage : common/test/run.sh
#include <stdio.h>
#include "possrc.h"

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("ÉCHEC ligne %d : %s\n", __LINE__, #c); } } while (0)

static Fix pt(bool valid, double lat, uint32_t seq) {
  Fix f;
  f.valid = valid;
  f.lat = lat;
  f.lon = lat == 0 ? 0 : 1;  // (0, 0) = aucune coordonnée
  f.seq = seq;
  return f;
}

int main() {
  PosSelector s;
  Fix out;
  // Auto : GPS valide -> GPS
  s.update(PM_AUTO, pt(true, 10, 1), pt(true, 20, 1), true, 5, 1000, out);
  CHECK(s.active == PS_GPS && out.lat == 10 && out.valid);
  uint32_t q = out.seq;
  // même point GPS : seq inchangé ; nouveau point : seq + 1
  s.update(PM_AUTO, pt(true, 10, 1), pt(true, 20, 2), true, 5, 1100, out);
  CHECK(out.seq == q);
  s.update(PM_AUTO, pt(true, 11, 2), pt(true, 20, 2), true, 5, 1200, out);
  CHECK(out.seq == q + 1 && out.lat == 11);
  // GPS perdu -> téléphone
  s.update(PM_AUTO, pt(false, 11, 2), pt(true, 21, 3), true, 5, 2000, out);
  CHECK(s.active == PS_PHONE && out.lat == 21 && out.valid);
  // GPS revient : on attend POS_GPS_BACK_MS avant de repasser dessus
  s.update(PM_AUTO, pt(true, 12, 3), pt(true, 22, 4), true, 5, 2500, out);
  CHECK(s.active == PS_PHONE);
  s.update(PM_AUTO, pt(true, 12, 4), pt(true, 22, 5), true, 5, 2500 + POS_GPS_BACK_MS, out);
  CHECK(s.active == PS_GPS && out.lat == 12);
  // plus rien : position invalide, dernières coordonnées gardées
  s.update(PM_AUTO, pt(false, 0, 4), pt(false, 0, 5), false, 0, 9000, out);
  CHECK(!out.valid && out.lat == 12);
  // forcé téléphone même si le GPS est bon
  s.update(PM_PHONE, pt(true, 13, 5), pt(true, 23, 6), true, 40, 9100, out);
  CHECK(s.active == PS_PHONE && out.lat == 23);
  CHECK(!s.qualityOk(out, 4, 3.0f, 25.0f));  // précision 40 m : pas assez pour démarrer
  // forcé GPS
  s.update(PM_GPS, pt(false, 0, 5), pt(true, 24, 7), true, 5, 9200, out);
  CHECK(s.active == PS_GPS && !out.valid);
  // heure prise sur l'autre source si besoin
  Fix g = pt(true, 14, 6), p = pt(false, 0, 7);
  p.timeValid = true; p.hour = 9; p.minute = 30;
  s.update(PM_GPS, g, p, false, 0, 9300, out);
  CHECK(out.timeValid && out.hour == 9 && out.minute == 30);
  printf("%d vérifications, %d échec(s)\n", checks, fails);
  return fails ? 1 : 0;
}
