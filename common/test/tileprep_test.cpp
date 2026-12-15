// Mode Préparation, partie sans matériel (tileprep.h) : tuiles visibles, file d'attente, adresses.
#include <stdio.h>

#include "tileprep.h"

static int fails = 0;
#define CHECK(c)                                            \
  do {                                                      \
    if (!(c)) {                                             \
      printf("ÉCHEC ligne %d : %s\n", __LINE__, #c);        \
      fails++;                                              \
    }                                                       \
  } while (0)

int main() {
  using namespace prep;
  TileXY v[16];
  // écran 320x240 dont le coin est au milieu de la tuile (100, 200) : 2 × 2 tuiles
  int n = visible(16, 100 * 256 + 128, 200 * 256 + 128, 320, 240, 160, 120, v, 16);
  CHECK(n == 4);
  CHECK(v[0].x == 101 && v[0].y == 200 && v[0].z == 16);  // la plus proche du centre de l'écran d'abord
  // aligné sur les tuiles : 2 colonnes (320 px), 1 ligne (240 px)
  n = visible(16, 100 * 256, 200 * 256, 320, 240, 160, 120, v, 16);
  CHECK(n == 2);
  // bord du monde : pas de tuile négative
  n = visible(2, -100, -100, 320, 240, 160, 120, v, 16);
  CHECK(n == 1 && v[0].x == 0 && v[0].y == 0);
  for (int i = 0; i < n; i++) CHECK(v[i].x >= 0 && v[i].y >= 0);

  char u[80];
  TileXY t = {16, 33152, 22543};
  url(u, sizeof(u), t);
  CHECK(strcmp(u, "https://tile.openstreetmap.org/16/33152/22543.png") == 0);

  Queue q;
  TileXY w[3] = {{16, 1, 1}, {16, 2, 1}, {16, 1, 1}};
  q.want(w, 3);
  CHECK(q.queued() == 2);  // doublon retiré
  TileXY a, b;
  CHECK(q.next(a, 0) && same(a, w[0]));
  CHECK(!q.next(b, 0));    // une à la fois
  q.want(w, 3);            // la tuile en cours n'est pas redemandée
  CHECK(q.queued() == 2);  // en cours + (2,1)
  q.done(a, false, 1000);  // échec : pas avant 30 s
  q.want(w, 3);
  CHECK(q.next(b, 2000) && same(b, w[1]));
  q.done(b, true, 2500);
  CHECK(q.fetched == 1 && q.failed == 1);
  CHECK(!q.next(b, 3000));      // (1,1) en attente de nouvelle tentative
  q.want(w, 3);
  CHECK(q.next(b, 32000) && same(b, w[0]));  // 30 s plus tard
  q.done(b, true, 32100);
  q.want(w, 2);
  q.stop("OSM refuse (HTTP 429)");
  CHECK(q.stopped() && !q.next(b, 40000));
  CHECK(strcmp(q.why(), "OSM refuse (HTTP 429)") == 0);
  q.reset();
  CHECK(!q.stopped() && q.queued() == 0 && q.fetched == 0);

  printf("%s\n", fails ? "ÉCHEC" : "préparation des tuiles : OK");
  return fails ? 1 : 0;
}
