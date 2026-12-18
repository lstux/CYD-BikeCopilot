#pragma once
// Vérification des tuiles à destination et sur la route : quand une destination ou une trace est choisie,
// on regarde, par petites tranches, quelles tuiles de la carte manquent sur la SD (autour du point d'arrivée
// ou le long d'un couloir autour de la trace). Le bilan s'affiche sur la carte ; la liste des tuiles
// manquantes sert ensuite au mode Préparation (qui les télécharge en Wi-Fi).
// Partie sans matériel (comme tileprep.h) : testée sur PC (common/test/tilecheck_test.cpp). L'existence d'une
// tuile est demandée par une fonction (HasFn) : sur la carte, un stat() sur la SD.
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "tileprep.h"

namespace tcheck {

static const int MISS_MAX = 400;                  // tuiles manquantes gardées (le compte, lui, est exact)
static const uint8_t PT_ZOOMS[] = {12, 14, 16};    // destination : du général au détail
static const uint8_t TR_ZOOMS[] = {12, 14};        // trace : le détail (zoom 15 et plus) ferait des milliers de tuiles
static const double PT_RADIUS_M = 1500;            // rayon autour de la destination
static const double TR_RADIUS_M = 1000;            // demi-largeur du couloir autour de la trace

typedef bool (*PointFn)(void *ctx, int i, double &lat, double &lon);  // point i de la trace (false : indisponible)
typedef bool (*HasFn)(void *ctx, int z, int x, int y);                // la tuile est-elle sur la SD ?

static inline double tileX(double lon, int z) { return (lon + 180.0) / 360.0 * (double)(1L << z); }
static inline double tileY(double lat, int z) {
  double r = lat * M_PI / 180.0;
  return (1.0 - log(tan(r) + 1.0 / cos(r)) / M_PI) / 2.0 * (double)(1L << z);
}
// Côté d'une tuile en mètres à cette latitude
static inline double tileMeters(int z, double lat) { return 40075016.686 * cos(lat * M_PI / 180.0) / (double)(1L << z); }

class Scan {
 public:
  uint32_t total = 0, have = 0, missing = 0;  // tuiles regardées, présentes, absentes
  prep::TileXY miss[MISS_MAX];                // les premières absentes (zooms bas d'abord, dans l'ordre de la route)
  int nMiss = 0;
  bool done = true;                           // rien en cours (ou terminé)
  bool isTrack = false;

  // Démarre un balayage de n points (n = 1 : un lieu), aux zooms zs, dans un rayon / un couloir de radius mètres
  void start(PointFn pf, void *pctx, int n, const uint8_t *zs, int nz, double radius, bool track) {
    pf_ = pf;
    pctx_ = pctx;
    n_ = n;
    zs_ = zs;
    nz_ = nz;
    radius_ = radius;
    isTrack = track;
    total = have = missing = 0;
    nMiss = 0;
    cursor_ = 0;
    nRecent_ = rpos_ = 0;
    zi_ = -1;
    inTile_ = false;
    done = n < 1 || nz < 1 || !pf;
    if (!done) nextZoom();
  }

  void stop() { done = true; }

  // Une tranche : au plus `budget` tuiles testées. Appeler jusqu'à done.
  void run(HasFn has, void *hctx, int budget) {
    while (budget > 0 && !done) {
      if (!inTile_) {
        double la, lo;
        if (!nextSample(la, lo)) {
          nextZoom();
          continue;
        }
        const int z = zs_[zi_];
        double dla = radius_ / 111320.0, dlo = radius_ / (111320.0 * fmax(0.05, cos(la * M_PI / 180.0)));
        const long lim = 1L << z;
        x0_ = (long)floor(tileX(lo - dlo, z));
        x1_ = (long)floor(tileX(lo + dlo, z));
        y0_ = (long)floor(tileY(fmin(la + dla, 85.0), z));
        y1_ = (long)floor(tileY(fmax(la - dla, -85.0), z));
        if (x0_ < 0) x0_ = 0;
        if (y0_ < 0) y0_ = 0;
        if (x1_ >= lim) x1_ = lim - 1;
        if (y1_ >= lim) y1_ = lim - 1;
        tx_ = x0_;
        ty_ = y0_;
        inTile_ = x0_ <= x1_ && y0_ <= y1_;
        continue;
      }
      test(has, hctx, zs_[zi_], (int)tx_, (int)ty_);
      if (++tx_ > x1_) {
        tx_ = x0_;
        if (++ty_ > y1_) inTile_ = false;
      }
      budget--;
    }
  }

  // Tuiles manquantes à proposer au mode Préparation : au plus k, en recommençant là où on s'était arrêté.
  // Celles qui sont arrivées entre-temps sortent de la liste (au plus 2k tests de présence par appel).
  int offer(HasFn has, void *hctx, prep::TileXY *out, int k) {
    int o = 0, checks = 0;
    while (o < k && nMiss > 0 && checks < 2 * k) {
      if (cursor_ >= nMiss) cursor_ = 0;
      checks++;
      const prep::TileXY &t = miss[cursor_];
      if (has(hctx, t.z, (int)t.x, (int)t.y)) {
        miss[cursor_] = miss[nMiss - 1];
        nMiss--;
        if (missing) missing--;
        have++;
        continue;
      }
      out[o++] = miss[cursor_++];
    }
    return o;
  }

 private:
  PointFn pf_ = nullptr;
  void *pctx_ = nullptr;
  int n_ = 0;
  const uint8_t *zs_ = nullptr;
  int nz_ = 0, zi_ = -1;
  double radius_ = 0;
  int cursor_ = 0;
  // échantillons le long de la trace
  int segI_ = 0;
  double along_ = 0, segLen_ = 0, aLa_ = 0, aLo_ = 0, bLa_ = 0, bLo_ = 0;
  bool sampled_ = false, endDone_ = false;
  // tuiles autour de l'échantillon courant
  bool inTile_ = false;
  long x0_ = 0, x1_ = 0, y0_ = 0, y1_ = 0, tx_ = 0, ty_ = 0;
  // dernières tuiles testées (des échantillons voisins retombent sur les mêmes)
  static const int RECENT = 128;
  prep::TileXY recent_[RECENT];
  int nRecent_ = 0, rpos_ = 0;

  bool loadSeg() {
    if (n_ == 1) {
      bLa_ = aLa_;
      bLo_ = aLo_;
      segLen_ = 0;
      return pf_(pctx_, 0, aLa_, aLo_);
    }
    if (!pf_(pctx_, segI_, aLa_, aLo_) || !pf_(pctx_, segI_ + 1, bLa_, bLo_)) return false;
    double kx = 111320.0 * cos(aLa_ * M_PI / 180.0), ky = 111320.0;
    double dx = (bLo_ - aLo_) * kx, dy = (bLa_ - aLa_) * ky;
    segLen_ = sqrt(dx * dx + dy * dy);
    return true;
  }

  void nextZoom() {
    if (++zi_ >= nz_) {
      done = true;
      return;
    }
    segI_ = 0;
    along_ = 0;
    sampled_ = endDone_ = false;
    inTile_ = false;
    nRecent_ = rpos_ = 0;
    if (!loadSeg()) done = true;
  }

  bool nextSample(double &la, double &lo) {
    if (n_ == 1) {
      if (sampled_) return false;
      sampled_ = true;
      la = aLa_;
      lo = aLo_;
      return true;
    }
    for (;;) {
      if (segI_ >= n_ - 1) return false;
      if (along_ <= segLen_) {
        double f = segLen_ > 0 ? along_ / segLen_ : 0;
        la = aLa_ + (bLa_ - aLa_) * f;
        lo = aLo_ + (bLo_ - aLo_) * f;
        double step = 0.5 * tileMeters(zs_[zi_], la);
        along_ += step < 50 ? 50 : step;
        return true;
      }
      if (segI_ == n_ - 2 && !endDone_) {  // dernier segment : on termine par le point d'arrivée
        endDone_ = true;
        la = bLa_;
        lo = bLo_;
        return true;
      }
      segI_++;
      along_ = 0;
      if (segI_ >= n_ - 1) return false;
      if (!loadSeg()) return false;
    }
  }

  // true : tuile nouvelle (comptée)
  bool test(HasFn has, void *hctx, int z, int x, int y) {
    prep::TileXY t;
    t.z = (int8_t)z;
    t.x = x;
    t.y = y;
    for (int i = 0; i < nRecent_; i++)
      if (prep::same(recent_[i], t)) return false;
    recent_[rpos_] = t;
    rpos_ = (rpos_ + 1) % RECENT;
    if (nRecent_ < RECENT) nRecent_++;
    total++;
    if (has(hctx, z, x, y)) {
      have++;
    } else {
      missing++;
      if (nMiss < MISS_MAX) miss[nMiss++] = t;
    }
    return true;
  }
};

}  // namespace tcheck
