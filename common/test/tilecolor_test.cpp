// Recoloration sur la carte (tilecolor.h) comparée à OSM-tiles/make_tiles.py.
//   python3 common/test/tilecolor_ref.py DOSSIER && tilecolor_test DOSSIER [DOSSIER_IMAGES]
// Sans texte, le résultat doit être celui du script (à l'arrondi près) ; avec texte, très proche.
// Avec DOSSIER_IMAGES : écrit les tuiles produites (.ppm) pour les regarder.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tilecolor.h"

static int fails = 0;
#define CHECK(c, ...)                   \
  do {                                  \
    if (!(c)) {                         \
      printf("ÉCHEC : " __VA_ARGS__);   \
      printf("\n");                     \
      fails++;                          \
    }                                   \
  } while (0)

static bool readFile(const char *path, void *buf, size_t n) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  size_t r = fread(buf, 1, n, f);
  fclose(f);
  return r == n;
}

static uint16_t got[256 * 256];
static int rowsSeen = 0;
static void collect(void *, int y, const uint16_t *raw) {
  memcpy(got + y * 256, raw, 512);
  rowsSeen++;
}

static void rgbOf(uint16_t be, int &r, int &g, int &b) {
  uint16_t v = (uint16_t)((be >> 8) | (be << 8));
  r = (v >> 8) & 0xF8, g = (v >> 3) & 0xFC, b = (v << 3) & 0xF8;
}

static void writePpm(const char *path) {
  FILE *f = fopen(path, "wb");
  if (!f) return;
  fprintf(f, "P6\n256 256\n255\n");
  for (int i = 0; i < 256 * 256; i++) {
    int r, g, b;
    rgbOf(got[i], r, g, b);
    fputc(r, f), fputc(g, f), fputc(b, f);
  }
  fclose(f);
}

// diff : pixels dont un canal diffère de plus de tol (en niveaux 0..255)
static void compare(const char *dir, const char *name, const char *thName, tcol::Theme th, int tol, double maxBadPct,
                    const char *imgDir) {
  static uint8_t rgb[256 * 256 * 3];
  static uint16_t want[256 * 256];
  char p[512];
  snprintf(p, sizeof(p), "%s/%s.rgb", dir, name);
  if (!readFile(p, rgb, sizeof(rgb))) {
    printf("ÉCHEC : %s introuvable\n", p);
    fails++;
    return;
  }
  snprintf(p, sizeof(p), "%s/%s_%s.raw", dir, name, thName);
  if (!readFile(p, want, sizeof(want))) {
    printf("ÉCHEC : %s introuvable\n", p);
    fails++;
    return;
  }
  static tcol::Recolor rc;  // ~18 Ko
  rowsSeen = 0;
  rc.begin(th, collect, nullptr);
  for (int y = 0; y < 256; y++) rc.row(y, rgb + y * 768);
  rc.finish();
  CHECK(rowsSeen == 256, "%s/%s : %d lignes sorties", name, thName, rowsSeen);
  int bad = 0, worst = 0;
  for (int i = 0; i < 256 * 256; i++) {
    int r1, g1, b1, r2, g2, b2;
    rgbOf(got[i], r1, g1, b1);
    rgbOf(want[i], r2, g2, b2);
    int d = abs(r1 - r2);
    if (abs(g1 - g2) > d) d = abs(g1 - g2);
    if (abs(b1 - b2) > d) d = abs(b1 - b2);
    if (d > worst) worst = d;
    if (d > tol) bad++;
  }
  double pct = 100.0 * bad / (256 * 256);
  printf("%-6s %-5s : %5.2f %% des pixels à plus de %d niveaux du script (écart max %d)\n", name, thName, pct, tol,
         worst);
  CHECK(pct <= maxBadPct, "%s/%s : %.2f %% > %.2f %%", name, thName, pct, maxBadPct);
  if (imgDir) {
    snprintf(p, sizeof(p), "%s/%s_%s_board.ppm", imgDir, name, thName);
    writePpm(p);
  }
}

int main(int argc, char **argv) {
  if (argc < 2) {
    printf("usage : %s DOSSIER [DOSSIER_IMAGES]\n", argv[0]);
    return 2;
  }
  const char *dir = argv[1], *img = argc > 2 ? argv[2] : nullptr;

  // Couleurs d'ancrage : sortie exacte
  for (int t = 1; t <= 2; t++) {
    const tcol::Anchor *a = tcol::THEMES[t].anchors;
    for (int i = 0; i < tcol::N_ANCHORS; i++) {
      uint8_t o[3];
      uint32_t f = a[i].from, w = a[i].to;
      tcol::Recolor::mapOne((tcol::Theme)t, f >> 16, (f >> 8) & 255, f & 255, o);
      int d = abs(o[0] - (int)(w >> 16)) + abs(o[1] - (int)((w >> 8) & 255)) + abs(o[2] - (int)(w & 255));
      CHECK(d <= 1, "thème %d, ancre %06x -> %02x%02x%02x au lieu de %06x", t, (unsigned)f, o[0], o[1], o[2],
            (unsigned)w);
    }
  }
  // Tuile sans texte : celle du script, à 1 niveau RGB565 près (arrondis flottants)
  compare(dir, "plain", "osm", tcol::T_OSM, 0, 0.0, img);
  compare(dir, "plain", "dark", tcol::T_DARK, 8, 0.05, img);
  compare(dir, "plain", "light", tcol::T_LIGHT, 8, 0.05, img);
  // Avec texte : traitement du halo simplifié (fenêtre de 9 lignes) ; proche, pas identique
  compare(dir, "text", "dark", tcol::T_DARK, 48, 2.0, img);
  compare(dir, "text", "light", tcol::T_LIGHT, 48, 2.0, img);
  printf("%s\n", fails ? "ÉCHEC" : "recoloration : OK");
  return fails ? 1 : 0;
}
