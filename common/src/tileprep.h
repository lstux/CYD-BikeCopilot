#pragma once
// Mode Préparation : avec le Wi-Fi, les tuiles affichées sur la carte et absentes de la SD sont téléchargées
// depuis TON serveur de tuiles (voir tileserver/), et rangées sur la SD : elles sont là pendant la sortie,
// sans réseau.
//
// Le serveur est donné par le fichier /tiles.url de la SD, une ligne :
//   http://192.168.1.20:8080                          serveur tileserver/ : styles bikecopilot-dark / -light
//   http://hote/chemin/{theme}/{z}/{x}/{y}.png        modèle : {theme} -> dark ou light, tuiles déjà au thème
//   https://hote/{z}/{x}/{y}.png?cle=…               modèle sans {theme} : couleurs OSM, recolorées sur la carte
// Les serveurs d'OpenStreetMap (tile.openstreetmap.org, openstreetmap.fr…) sont refusés : leur règlement
// interdit de garder les tuiles pour s'en servir hors ligne.
// Une requête à la fois, un User-Agent qui identifie l'appli. Ce fichier contient la partie sans matériel
// (quelles tuiles, dans quel ordre, nouvelles tentatives, adresses) : testée sur PC
// (common/test/tileprep_test.cpp). Le réseau et la SD : tiledl.h.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TILE_PREP_UA "BikeCopilot/1.1 (+https://github.com/lstux/CYD-BikeCopilot)"

namespace prep {

struct TileXY {
  int8_t z;
  int32_t x, y;
};
static inline bool same(const TileXY &a, const TileXY &b) { return a.z == b.z && a.x == b.x && a.y == b.y; }

// Tuiles qui couvrent l'écran (w × h) dont le coin haut-gauche est le pixel « monde » (ox, oy) au zoom z,
// les plus proches du point (cx, cy) de l'écran d'abord. Renvoie leur nombre (au plus max, et 16).
static int visible(int z, int32_t ox, int32_t oy, int w, int h, int cx, int cy, TileXY *out, int max) {
  const long lim = 1L << z;
  long tx0 = (long)floor(ox / 256.0), ty0 = (long)floor(oy / 256.0);
  long tx1 = (long)floor((ox + w - 1) / 256.0), ty1 = (long)floor((oy + h - 1) / 256.0);
  double fx = (ox + cx) / 256.0, fy = (oy + cy) / 256.0;
  double d[16];
  int n = 0;
  for (long ty = ty0; ty <= ty1; ty++)
    for (long tx = tx0; tx <= tx1; tx++) {
      if (tx < 0 || ty < 0 || tx >= lim || ty >= lim || n >= max || n >= 16) continue;
      double dd = (tx + 0.5 - fx) * (tx + 0.5 - fx) + (ty + 0.5 - fy) * (ty + 0.5 - fy);
      int i = n++;
      while (i > 0 && d[i - 1] > dd) {  // insertion : les plus proches d'abord
        d[i] = d[i - 1];
        out[i] = out[i - 1];
        i--;
      }
      d[i] = dd;
      out[i].z = (int8_t)z;
      out[i].x = (int32_t)tx;
      out[i].y = (int32_t)ty;
    }
  return n;
}

// Ligne de /tiles.url -> modèle d'adresse (espaces et fin de ligne retirés ; une adresse de serveur seule
// reçoit le chemin des styles de tileserver/). false : ligne vide ou pas http(s)://.
static bool makeTemplate(const char *line, char *out, size_t n) {
  while (*line == ' ' || *line == '\t') line++;
  size_t l = strcspn(line, "\r\n");
  while (l > 0 && (line[l - 1] == ' ' || line[l - 1] == '\t')) l--;
  if (l == 0 || (strncmp(line, "http://", 7) != 0 && strncmp(line, "https://", 8) != 0)) return false;
  bool tmpl = false;
  for (size_t i = 0; i + 2 < l; i++) tmpl = tmpl || strncmp(line + i, "{z}", 3) == 0;
  while (!tmpl && l > 0 && line[l - 1] == '/') l--;  // « http://hote:8080/ »
  int w = snprintf(out, n, "%.*s%s", (int)l, line, tmpl ? "" : "/styles/bikecopilot-{theme}/{z}/{x}/{y}.png");
  return w > 0 && (size_t)w < n;
}

// Le serveur rend déjà les tuiles au thème (modèle avec {theme}) : pas de recoloration sur la carte
static bool themed(const char *tmpl) { return strstr(tmpl, "{theme}") != nullptr; }

// Serveurs d'OpenStreetMap : garder leurs tuiles hors ligne est interdit par leur règlement
static bool forbidden(const char *tmpl) {
  const char *h = strstr(tmpl, "://");
  if (!h) return true;
  h += 3;
  size_t hl = strcspn(h, "/:?");
  static const char *const NO[] = {"openstreetmap.org", "openstreetmap.fr", "openstreetmap.de", "osm.org"};
  for (const char *d : NO) {
    size_t dl = strlen(d);
    if (hl >= dl && strncmp(h + hl - dl, d, dl) == 0 && (hl == dl || h[hl - dl - 1] == '.')) return true;
  }
  return false;
}

// Adresse d'une tuile : {z} {x} {y} et {theme} (dark ou light) remplacés
static bool url(char *out, size_t n, const char *tmpl, const TileXY &t, bool light) {
  size_t o = 0;
  for (const char *p = tmpl; *p;) {
    char num[16];
    const char *rep = nullptr;
    if (strncmp(p, "{z}", 3) == 0) snprintf(num, sizeof(num), "%d", t.z), rep = num, p += 3;
    else if (strncmp(p, "{x}", 3) == 0) snprintf(num, sizeof(num), "%ld", (long)t.x), rep = num, p += 3;
    else if (strncmp(p, "{y}", 3) == 0) snprintf(num, sizeof(num), "%ld", (long)t.y), rep = num, p += 3;
    else if (strncmp(p, "{theme}", 7) == 0) rep = light ? "light" : "dark", p += 7;
    if (rep) {
      size_t rl = strlen(rep);
      if (o + rl >= n) return false;
      memcpy(out + o, rep, rl);
      o += rl;
    } else {
      if (o + 1 >= n) return false;
      out[o++] = *p++;
    }
  }
  out[o] = 0;
  return true;
}

// File d'attente : la carte donne les tuiles visibles qui manquent après chaque image, la tâche de
// téléchargement demande la suivante et rend le résultat.
class Queue {
 public:
  static const int WANT = 16, FAILED = 32;
  uint32_t fetched = 0, failed = 0;

  // Tuiles voulues maintenant (remplace la liste : une tuile sortie de l'écran n'est plus demandée)
  void want(const TileXY *t, int n) {
    nWant_ = 0;
    for (int i = 0; i < n && nWant_ < WANT; i++) {
      if (busy_ && same(t[i], cur_)) continue;
      bool dup = false;
      for (int j = 0; j < nWant_; j++) dup = dup || same(want_[j], t[i]);
      if (!dup) want_[nWant_++] = t[i];
    }
  }

  // Prochaine tuile à télécharger (pas déjà en cours, pas en échec récent) ; false s'il n'y a rien à faire
  bool next(TileXY &t, uint32_t now) {
    if (stopped_ || busy_) return false;
    for (int i = 0; i < nWant_; i++) {
      if (recentlyFailed(want_[i], now)) continue;
      t = cur_ = want_[i];
      busy_ = true;
      memmove(want_ + i, want_ + i + 1, sizeof(TileXY) * (size_t)(nWant_ - i - 1));
      nWant_--;
      return true;
    }
    return false;
  }

  // Après un téléchargement (ok : tuile écrite sur la SD). Un échec n'est retenté qu'après 30 s.
  void done(const TileXY &t, bool ok, uint32_t now) {
    busy_ = false;
    if (ok) {
      fetched++;
      return;
    }
    failed++;
    int slot = -1;
    for (int i = 0; i < nFail_; i++)
      if (same(fail_[i].t, t) || (int32_t)(fail_[i].until - now) <= 0) slot = i;
    if (slot < 0) {
      if (nFail_ < FAILED) {
        slot = nFail_++;
      } else {
        memmove(fail_, fail_ + 1, sizeof(Fail) * (FAILED - 1));
        slot = FAILED - 1;
      }
    }
    fail_[slot].t = t;
    fail_[slot].until = now + 30000;
  }

  // Le serveur refuse (403, 418, 429) : plus rien jusqu'à reset()
  void stop(const char *why) {
    stopped_ = true;
    busy_ = false;
    snprintf(why_, sizeof(why_), "%s", why);
  }
  void reset() {
    stopped_ = busy_ = false;
    why_[0] = 0;
    nWant_ = nFail_ = 0;
    fetched = failed = 0;
  }
  bool stopped() const { return stopped_; }
  const char *why() const { return why_; }
  int queued() const { return nWant_ + (busy_ ? 1 : 0); }

 private:
  struct Fail {
    TileXY t;
    uint32_t until;
  };
  TileXY want_[WANT];
  int nWant_ = 0;
  Fail fail_[FAILED];
  int nFail_ = 0;
  bool busy_ = false, stopped_ = false;
  TileXY cur_ = {0, 0, 0};
  char why_[40] = "";

  bool recentlyFailed(const TileXY &t, uint32_t now) const {
    for (int i = 0; i < nFail_; i++)
      if (same(fail_[i].t, t) && (int32_t)(fail_[i].until - now) > 0) return true;
    return false;
  }
};

}  // namespace prep
