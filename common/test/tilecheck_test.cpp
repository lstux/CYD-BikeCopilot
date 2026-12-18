// Vérification des tuiles à destination et sur la route, partie sans matériel (tilecheck.h).
#include <stdio.h>

#include <set>
#include <tuple>

#include "tilecheck.h"

static int fails = 0;
#define CHECK(c)                                            \
  do {                                                      \
    if (!(c)) {                                             \
      printf("ÉCHEC ligne %d : %s\n", __LINE__, #c);        \
      fails++;                                              \
    }                                                       \
  } while (0)

typedef std::set<std::tuple<int, int, int>> TileSet;
static bool hasFn(void *ctx, int z, int x, int y) { return ((TileSet *)ctx)->count(std::make_tuple(z, x, y)) > 0; }

struct Line {
  double la[3], lo[3];
  int n;
};
static bool ptFn(void *ctx, int i, double &la, double &lo) {
  Line *l = (Line *)ctx;
  if (i < 0 || i >= l->n) return false;
  la = l->la[i];
  lo = l->lo[i];
  return true;
}

static void runAll(tcheck::Scan &s, TileSet &have, int slice) {
  int guard = 0;
  while (!s.done && guard++ < 1000000) s.run(hasFn, &have, slice);
}

int main() {
  using namespace tcheck;
  TileSet have;

  // --- un lieu (Paris, 48.8584, 2.2945) : rien sur la SD ---
  Line pt = {{48.8584}, {2.2945}, 1};
  Scan s;
  s.start(ptFn, &pt, 1, PT_ZOOMS, 3, PT_RADIUS_M, false);
  CHECK(!s.done);
  runAll(s, have, 40);
  CHECK(s.done);
  CHECK(s.total > 0 && s.have == 0 && s.missing == s.total);
  // nombre attendu : somme des rectangles de tuiles au rayon donné, calculée à part
  uint32_t expect = 0;
  for (int i = 0; i < 3; i++) {
    int z = PT_ZOOMS[i];
    double la = 48.8584, lo = 2.2945;
    double dla = PT_RADIUS_M / 111320.0, dlo = PT_RADIUS_M / (111320.0 * cos(la * M_PI / 180));
    long x0 = (long)floor(tileX(lo - dlo, z)), x1 = (long)floor(tileX(lo + dlo, z));
    long y0 = (long)floor(tileY(la + dla, z)), y1 = (long)floor(tileY(la - dla, z));
    expect += (uint32_t)((x1 - x0 + 1) * (y1 - y0 + 1));
  }
  CHECK(s.total == expect);
  printf("lieu : %u tuiles (attendu %u), %d gardées\n", s.total, expect, s.nMiss);
  CHECK(s.miss[0].z == 12);  // les zooms bas d'abord

  // --- même chose par tranches de 1 : même résultat ---
  Scan s1;
  s1.start(ptFn, &pt, 1, PT_ZOOMS, 3, PT_RADIUS_M, false);
  runAll(s1, have, 1);
  CHECK(s1.total == s.total && s1.missing == s.missing);

  // --- la tuile du lieu au zoom 16 est sur la SD ---
  have.insert(std::make_tuple(16, (int)floor(tileX(2.2945, 16)), (int)floor(tileY(48.8584, 16))));
  Scan s2;
  s2.start(ptFn, &pt, 1, PT_ZOOMS, 3, PT_RADIUS_M, false);
  runAll(s2, have, 40);
  CHECK(s2.have == 1 && s2.missing == s2.total - 1);

  // --- une trace de ~40 km vers l'est, deux segments ---
  Line tr = {{48.0, 48.0, 48.1}, {2.0, 2.3, 2.5}, 3};
  Scan t;
  TileSet none;
  t.start(ptFn, &tr, 3, TR_ZOOMS, 2, TR_RADIUS_M, true);
  runAll(t, none, 40);
  CHECK(t.done && t.total > 20 && t.missing == t.total);
  // chaque point de la trace (échantillonné finement) a sa tuile dans le balayage (liste complète : MISS_MAX assez grand ?)
  printf("trace : %u tuiles, %d gardées\n", t.total, t.nMiss);
  if (t.total <= (uint32_t)MISS_MAX) {
    std::set<std::tuple<int, int, int>> got;
    for (int i = 0; i < t.nMiss; i++) got.insert(std::make_tuple((int)t.miss[i].z, (int)t.miss[i].x, (int)t.miss[i].y));
    int bad = 0;
    for (int seg = 0; seg < 2; seg++)
      for (int k = 0; k <= 200; k++) {
        double f = k / 200.0, la = tr.la[seg] + (tr.la[seg + 1] - tr.la[seg]) * f, lo = tr.lo[seg] + (tr.lo[seg + 1] - tr.lo[seg]) * f;
        for (int zi = 0; zi < 2; zi++) {
          int z = TR_ZOOMS[zi];
          if (!got.count(std::make_tuple(z, (int)floor(tileX(lo, z)), (int)floor(tileY(la, z))))) bad++;
        }
      }
    CHECK(bad == 0);
  }
  // le point d'arrivée est couvert
  {
    bool end14 = false;
    for (int i = 0; i < t.nMiss; i++)
      if (t.miss[i].z == 14 && t.miss[i].x == (int)floor(tileX(2.5, 14)) && t.miss[i].y == (int)floor(tileY(48.1, 14))) end14 = true;
    CHECK(end14);
  }

  // --- offer : renvoie des tuiles absentes, retire celles arrivées ---
  prep::TileXY o[8];
  int before = t.nMiss;
  int k = t.offer(hasFn, &none, o, 8);
  CHECK(k == 8);
  TileSet arrived;
  arrived.insert(std::make_tuple((int)o[0].z, (int)o[0].x, (int)o[0].y));
  // on rejoue depuis le début : la tuile arrivée disparaît de la liste
  Scan u = t;  // copie
  u.nMiss = before;
  int offered = 0;
  prep::TileXY q[8];
  for (int r = 0; r < before + 2 && offered < 1000; r++) {
    int m = u.offer(hasFn, &arrived, q, 8);
    offered += m;
    if (m == 0) break;
    for (int j = 0; j < m; j++) CHECK(!(q[j].z == o[0].z && q[j].x == o[0].x && q[j].y == o[0].y));
  }
  CHECK(u.nMiss == before - 1);

  // --- cas limites ---
  Scan e;
  e.start(ptFn, &pt, 0, PT_ZOOMS, 3, 1000, false);
  CHECK(e.done);
  Line pole = {{85.0}, {10.0}, 1};  // pas de division par zéro près des pôles
  Scan p;
  p.start(ptFn, &pole, 1, PT_ZOOMS, 3, PT_RADIUS_M, false);
  runAll(p, none, 40);
  CHECK(p.done && p.total > 0);

  if (fails == 0) printf("OK\n");
  return fails ? 1 : 0;
}
