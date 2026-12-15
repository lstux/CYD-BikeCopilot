#pragma once
// Recoloration d'une tuile OSM sur la carte elle-même (mode Préparation), avec les mêmes couleurs que
// OSM-tiles/make_tiles.py : thème « dark », « light », ou « osm » (couleurs d'origine).
//
// Deux étapes, comme dans make_tiles.py :
//  1. chaque couleur est décrite comme un mélange de deux couleurs OSM connues et remplacée par le mélange des
//     couleurs de sortie (couleur inconnue : atténuée / inversée) ; calcul identique au script, mis en cache
//     par couleur (une tuile n'en a que quelques dizaines) ;
//  2. le texte (noir avec halo blanc) : halo effacé, encre claire sur fond sombre (ou sombre sur fond clair).
//     Le script travaille sur la tuile entière ; ici, faute de mémoire (la CYD n'a pas de PSRAM), une fenêtre
//     glissante de 9 lignes suffit : même idée, résultat très proche mais pas identique au pixel près.
//
// Utilisation : begin(thème), puis row(y, rgb) pour chaque ligne 0..255 dans l'ordre (rgb : 256 × R,G,B) ;
// les lignes finies sortent par le rappel `out` (RGB565 « big-endian », le format des .raw), avec un retard
// de 4 lignes ; finish() sort les dernières. Pas d'Arduino ici : testé sur PC (common/test/tilecolor_test.cpp).
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace tcol {

enum Theme { T_OSM = 0, T_DARK = 1, T_LIGHT = 2 };

struct Anchor {
  uint32_t from, to;
};

// (couleur OSM d'origine, couleur de sortie) : tables _DARK et _LIGHT de make_tiles.py
static const Anchor DARK[] = {
    {0xf2efe9, 0x0b1017}, {0xe0dfdf, 0x0e141c}, {0xeef0d5, 0x0d151a}, {0xebdbe8, 0x141320}, {0xf2dad9, 0x161320},
    {0xffd6d1, 0x181320}, {0xf0f0d8, 0x0f161b}, {0xffffe5, 0x0f161b}, {0xcdebb0, 0x0f2a20}, {0xc8facc, 0x10301f},
    {0xadd19e, 0x0d3322}, {0xc8d7ab, 0x112a1f}, {0xaad3df, 0x0c2a55}, {0xd9d0c9, 0x1b232d}, {0xc2b5aa, 0x34424f},
    {0xd1c6bd, 0x27323d}, {0xffffff, 0xa5c4d8}, {0xfefefe, 0xa5c4d8}, {0xeeeeee, 0x5f7587}, {0xbbbbbb, 0x5a7080},
    {0xf7fabe, 0xffe58a}, {0xfcd6a4, 0xffbd5e}, {0xf9b29c, 0xff8a63}, {0xe892a2, 0xff6f98}, {0xdc2a67, 0x9a3a5a},
    {0xc84e2f, 0x98513a}, {0xa06b00, 0x8f6a2a}, {0xa7a574, 0x8a8650}, {0x8f8f8f, 0x4d6272}, {0xfa8072, 0xb87c72},
    {0x0000ff, 0x5c9bff}, {0x0092da, 0x3fb0f0}, {0x808080, 0x6d8294}, {0x000000, 0xecf3f9},
};
static const Anchor LIGHT[] = {
    {0xf2efe9, 0xecedf0}, {0xe0dfdf, 0xe0e3e8}, {0xeef0d5, 0xe9ede6}, {0xebdbe8, 0xe4dfe8}, {0xf2dad9, 0xeadfe0},
    {0xffd6d1, 0xecdcdc}, {0xf0f0d8, 0xe8ebe3}, {0xffffe5, 0xe8ebe3}, {0xcdebb0, 0xc4e0bd}, {0xc8facc, 0xbfe8c4},
    {0xadd19e, 0xa8cfa2}, {0xc8d7ab, 0xc6d9b0}, {0xaad3df, 0x8cc0ea}, {0xd9d0c9, 0xbfc4cc}, {0xc2b5aa, 0x8d96a3},
    {0xd1c6bd, 0xaab0ba}, {0xffffff, 0x27506f}, {0xfefefe, 0x27506f}, {0xeeeeee, 0xa4b0bc}, {0xbbbbbb, 0x7d8c9a},
    {0xf7fabe, 0xd6a800}, {0xfcd6a4, 0xee8a12}, {0xf9b29c, 0xdc4a2c}, {0xe892a2, 0xc8205f}, {0xdc2a67, 0x7a1238},
    {0xc84e2f, 0x7e2c1a}, {0xa06b00, 0x6e4800}, {0xa7a574, 0x6e6a30}, {0x8f8f8f, 0x566472}, {0xfa8072, 0xd0604f},
    {0x0000ff, 0x2450e0}, {0x0092da, 0x0a78c0}, {0x808080, 0x50606e}, {0x000000, 0x0c121a},
};
static const int N_ANCHORS = sizeof(DARK) / sizeof(DARK[0]);

struct ThemeDef {
  const Anchor *anchors;
  uint8_t bg[3], inkBg[3], inkRoad[3];
  float fbOff, fbSlope;
  bool fbInvert;
};
static const ThemeDef THEMES[3] = {
    {nullptr, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, 0, 0, false},
    {DARK, {11, 16, 23}, {236, 243, 249}, {8, 14, 22}, 18.0f, 0.38f, true},
    {LIGHT, {236, 238, 240}, {12, 18, 26}, {246, 249, 251}, 8.0f, 0.9f, false},
};

static inline float chan(uint32_t c, int k) { return (float)((c >> (16 - 8 * k)) & 0xFF); }

// --- CIELAB (mêmes constantes que le script) ---
static void rgb2lab(const float rgb[3], float lab[3]) {
  float c[3], xyz[3];
  for (int k = 0; k < 3; k++) {
    float v = rgb[k] / 255.0f;
    c[k] = v > 0.04045f ? powf((v + 0.055f) / 1.055f, 2.4f) : v / 12.92f;
  }
  xyz[0] = (0.4124564f * c[0] + 0.3575761f * c[1] + 0.1804375f * c[2]) / 0.95047f;
  xyz[1] = (0.2126729f * c[0] + 0.7151522f * c[1] + 0.0721750f * c[2]) / 1.0f;
  xyz[2] = (0.0193339f * c[0] + 0.1191920f * c[1] + 0.9503041f * c[2]) / 1.08883f;
  float f[3];
  for (int k = 0; k < 3; k++) f[k] = xyz[k] > 0.008856f ? cbrtf(xyz[k]) : 7.787f * xyz[k] + 16.0f / 116.0f;
  lab[0] = 116 * f[1] - 16;
  lab[1] = 500 * (f[0] - f[1]);
  lab[2] = 200 * (f[1] - f[2]);
}

static void lab2rgb(const float lab[3], float rgb[3]) {
  float fy = (lab[0] + 16) / 116, f[3] = {fy + lab[1] / 500, fy, fy - lab[2] / 200}, xyz[3];
  static const float WP[3] = {0.95047f, 1.0f, 1.08883f};
  for (int k = 0; k < 3; k++) {
    float f3 = f[k] * f[k] * f[k];
    xyz[k] = (f3 > 0.008856f ? f3 : (f[k] - 16.0f / 116.0f) / 7.787f) * WP[k];
  }
  // inverse de la matrice sRGB -> XYZ
  float c[3] = {3.2404542f * xyz[0] - 1.5371385f * xyz[1] - 0.4985314f * xyz[2],
                -0.9692660f * xyz[0] + 1.8760108f * xyz[1] + 0.0415560f * xyz[2],
                0.0556434f * xyz[0] - 0.2040259f * xyz[1] + 1.0572252f * xyz[2]};
  for (int k = 0; k < 3; k++) {
    float v = c[k] > 0.0031308f ? 1.055f * powf(c[k] > 0 ? c[k] : 0, 1 / 2.4f) - 0.055f : 12.92f * c[k];
    v = v * 255 + 0.5f;
    rgb[k] = v < 0 ? 0 : (v > 255 ? 255 : v);
  }
}

// Étape 1 pour une couleur (fonction _recolor du script), résultat en flottants 0..255
static void mapColor(const ThemeDef &th, const float src[3], float out[3]) {
  float best = 1e9f, res = 0;
  for (int i = 0; i < N_ANCHORS; i++) {
    float a[3] = {chan(th.anchors[i].from, 0), chan(th.anchors[i].from, 1), chan(th.anchors[i].from, 2)};
    for (int j = i; j < N_ANCHORS; j++) {
      float t = 0, q[3], pen = 0;
      float b[3] = {chan(th.anchors[j].from, 0), chan(th.anchors[j].from, 1), chan(th.anchors[j].from, 2)};
      if (i == j) {
        q[0] = a[0], q[1] = a[1], q[2] = a[2];
      } else {
        float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        float l2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        t = ((src[0] - a[0]) * d[0] + (src[1] - a[1]) * d[1] + (src[2] - a[2]) * d[2]) / l2;
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        for (int k = 0; k < 3; k++) q[k] = a[k] + t * d[k];
        pen = 0.02f * sqrtf(l2);
      }
      float r = sqrtf((src[0] - q[0]) * (src[0] - q[0]) + (src[1] - q[1]) * (src[1] - q[1]) + (src[2] - q[2]) * (src[2] - q[2]));
      if (r + pen < best) {
        best = r + pen;
        res = r;
        for (int k = 0; k < 3; k++) {
          float ti = chan(th.anchors[i].to, k), tj = chan(th.anchors[j].to, k);
          out[k] = ti + t * (tj - ti);
        }
      }
    }
  }
  // couleur inconnue : atténuée (et inversée pour le thème sombre)
  float lab[3], fb[3];
  rgb2lab(src, lab);
  lab[0] = th.fbInvert ? th.fbOff + th.fbSlope * (100 - lab[0]) : th.fbOff + th.fbSlope * lab[0];
  lab[1] *= 0.55f;
  lab[2] *= 0.55f;
  lab2rgb(lab, fb);
  float alpha = 1 - (res - 5.0f) / 12.0f;
  alpha = alpha < 0 ? 0 : (alpha > 1 ? 1 : alpha);
  for (int k = 0; k < 3; k++) {
    float v = alpha * out[k] + (1 - alpha) * fb[k];
    out[k] = v < 0 ? 0 : (v > 255 ? 255 : v);
  }
}

static inline uint16_t rgb565be(int r, int g, int b) {
  uint16_t v = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
  return (uint16_t)((v >> 8) | (v << 8));
}

static inline uint8_t clamp8(float v) {
  v += 0.5f;
  return v <= 0 ? 0 : (v >= 255 ? 255 : (uint8_t)v);
}

typedef void (*RowOut)(void *ctx, int y, const uint16_t *raw565be);

class Recolor {
 public:
  static const int W = 256, WIN = 9;  // fenêtre : ligne finie y quand y+4 est arrivée

  void begin(Theme t, RowOut out, void *ctx) {
    theme_ = t;
    out_ = out;
    ctx_ = ctx;
    next_ = 0;
    memset(cacheKey_, 0xFF, sizeof(cacheKey_));
  }

  // Ligne y (0..255, dans l'ordre), 256 pixels R,G,B
  void row(int y, const uint8_t *rgb) {
    if (theme_ == T_OSM) {  // pas de recoloration : conversion directe
      for (int x = 0; x < W; x++) line_[x] = rgb565be(rgb[3 * x], rgb[3 * x + 1], rgb[3 * x + 2]);
      out_(ctx_, y, line_);
      return;
    }
    const ThemeDef &th = THEMES[theme_];
    int s = y % WIN;
    for (int x = 0; x < W; x++) {
      uint8_t r = rgb[3 * x], g = rgb[3 * x + 1], b = rgb[3 * x + 2];
      uint8_t *o = out3_[s] + 3 * x;
      lookup(th, r, g, b, o);
      float lum = 0.299f * r + 0.587f * g + 0.114f * b;
      int mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
      lum_[s][x] = clamp8(lum);
      ink_[s][x] = (mx - mn) < 24 && lum < 110;  // texte : gris foncé ou noir
    }
    rowsIn_ = y + 1;
    // zone du texte (encre dilatée de 2 px) pour la ligne y-2 : il faut les lignes y-4..y
    if (y >= 2) zoneRow(y - 2);
    if (y >= 4) emit(y - 4);
  }

  void finish() {
    if (theme_ == T_OSM) return;
    for (int k = rowsIn_ - 2 < 0 ? 0 : rowsIn_ - 2; k < rowsIn_; k++) zoneRow(k);
    for (int k = rowsIn_ - 4 < 0 ? 0 : rowsIn_ - 4; k < rowsIn_; k++) emit(k);
  }

  // Couleur seule (étape 1), pour les tests : RGB d'entrée -> RGB de sortie
  static void mapOne(Theme t, uint8_t r, uint8_t g, uint8_t b, uint8_t out[3]) {
    float s[3] = {(float)r, (float)g, (float)b}, o[3];
    mapColor(THEMES[t], s, o);
    for (int k = 0; k < 3; k++) out[k] = clamp8(o[k]);
  }

 private:
  Theme theme_ = T_OSM;
  RowOut out_ = nullptr;
  void *ctx_ = nullptr;
  int next_ = 0, rowsIn_ = 0;
  uint8_t out3_[WIN][3 * W];
  uint8_t lum_[WIN][W];
  bool ink_[WIN][W];
  bool zone_[WIN][W];
  uint16_t line_[W];
  // cache des couleurs (adressage ouvert)
  static const int CACHE = 512;
  uint32_t cacheKey_[CACHE];
  uint8_t cacheVal_[CACHE][3];

  void lookup(const ThemeDef &th, uint8_t r, uint8_t g, uint8_t b, uint8_t *o) {
    uint32_t key = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    uint32_t h = (key * 2654435761u) >> 23;  // 9 bits
    for (int p = 0; p < 8; p++) {
      uint32_t i = (h + p) & (CACHE - 1);
      if (cacheKey_[i] == key) {
        memcpy(o, cacheVal_[i], 3);
        return;
      }
      if (cacheKey_[i] == 0xFFFFFFFFu) {
        float s[3] = {(float)r, (float)g, (float)b}, f[3];
        mapColor(th, s, f);
        for (int k = 0; k < 3; k++) cacheVal_[i][k] = o[k] = clamp8(f[k]);
        cacheKey_[i] = key;
        return;
      }
    }
    float s[3] = {(float)r, (float)g, (float)b}, f[3];  // cache plein par ici : calcul direct
    mapColor(th, s, f);
    for (int k = 0; k < 3; k++) o[k] = clamp8(f[k]);
  }

  bool have(int y) const { return y >= 0 && y < rowsIn_ && y > rowsIn_ - 1 - WIN; }

  void zoneRow(int y) {
    bool *z = zone_[y % WIN];
    for (int x = 0; x < W; x++) z[x] = false;
    for (int yy = y - 2; yy <= y + 2; yy++) {
      if (!have(yy)) continue;
      const bool *ik = ink_[yy % WIN];
      for (int x = 0; x < W; x++)
        if (ik[x]) {
          int x0 = x - 2 < 0 ? 0 : x - 2, x1 = x + 2 >= W ? W - 1 : x + 2;
          for (int k = x0; k <= x1; k++) z[k] = true;
        }
    }
  }

  void emit(int y) {
    const ThemeDef &th = THEMES[theme_];
    const int s = y % WIN;
    const bool *z = zone_[s];
    const uint8_t *o = out3_[s];
    for (int x = 0; x < W; x++) {
      if (!z[x]) {
        line_[x] = rgb565be(o[3 * x], o[3 * x + 1], o[3 * x + 2]);
        continue;
      }
      // fond sous le texte : moyenne des pixels voisins hors texte (5 lignes × 9 colonnes), sinon le fond du thème
      int sum[3] = {0, 0, 0}, n = 0;
      for (int yy = y - 2; yy <= y + 2; yy++) {
        if (!have(yy)) continue;
        const bool *zz = zone_[yy % WIN];
        const uint8_t *oo = out3_[yy % WIN];
        for (int k = x - 4; k <= x + 4; k++) {
          if (k < 0 || k >= W || zz[k]) continue;
          sum[0] += oo[3 * k], sum[1] += oo[3 * k + 1], sum[2] += oo[3 * k + 2];
          n++;
        }
      }
      float base[3];
      for (int k = 0; k < 3; k++) base[k] = n >= 2 ? (float)sum[k] / n : th.bg[k];
      // encre : celle qui tranche le plus avec le fond (route claire du thème sombre : encre sombre)
      float bl = 0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2];
      float lb = 0.299f * th.inkBg[0] + 0.587f * th.inkBg[1] + 0.114f * th.inkBg[2];
      float lr = 0.299f * th.inkRoad[0] + 0.587f * th.inkRoad[1] + 0.114f * th.inkRoad[2];
      const uint8_t *ink = fabsf(bl - lb) >= fabsf(bl - lr) ? th.inkBg : th.inkRoad;
      float a = (238.0f - lum_[s][x]) / 200.0f;  // 0 = halo / fond, 1 = encre
      a = a < 0 ? 0 : (a > 1 ? 1 : a);
      line_[x] = rgb565be(clamp8(base[0] * (1 - a) + ink[0] * a), clamp8(base[1] * (1 - a) + ink[1] * a),
                          clamp8(base[2] * (1 - a) + ink[2] * a));
    }
    out_(ctx_, y, line_);
  }
};

}  // namespace tcol
