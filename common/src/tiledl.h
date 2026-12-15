#pragma once
// Mode Préparation, partie matérielle : téléchargement des tuiles manquantes vers la SD, depuis le serveur de
// /tiles.url, dans une tâche à part (l'écran reste fluide pendant qu'on déplace la carte). Voir tileprep.h.
//
// Pour chaque tuile : PNG reçu (HTTP ou HTTPS) dans un fichier temporaire de la SD, décodé depuis la SD ligne
// par ligne (PNGdec, ~48 Ko de mémoire), recoloré au thème de la carte si le serveur ne l'a pas déjà fait
// (tilecolor.h), écrit en .raw dans le dossier de tuiles du thème (/tiles_dark ou /tiles_light), sous un nom
// temporaire renommé à la fin. Aucun tampon de tuile entière en mémoire : ça tient sur la CYD, qui n'a pas de
// PSRAM (Bluetooth arrêté).
//
// HTTPS sans vérification du certificat : ce sont des images de carte, rien de secret ne passe, et un serveur
// perso a souvent un certificat maison (la mise à jour du firmware, elle, reste vérifiée). Le PNG est contrôlé
// (taille, 256 × 256) avant d'être écrit.
//
// À inclure dans un seul fichier .cpp (définitions statiques), après sdfs.h.
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PNGdec.h>
#include <new>
#include "sdfs.h"
#include "tilecolor.h"
#include "tileprep.h"

namespace tdl {

static const char TMP_PNG[] = "/.prep.png";
static const char TMP_RAW[] = "/.prep.raw";
static const int32_t PNG_MAX = 192 * 1024;  // une tuile OSM fait 5 à 60 Ko

static SemaphoreHandle_t lock = nullptr;
static prep::Queue queue;          // partagée avec la tâche : toujours sous `lock`
static volatile bool running = false, quit = false;
static TaskHandle_t task = nullptr;
static char dir[20] = "/tiles_dark";  // dossier où ranger les tuiles (thème de la carte)
static tcol::Theme theme = tcol::T_DARK;
static char tmpl[128] = "";           // modèle d'adresse des tuiles (tileprep.h, makeTemplate)
static const int DONE_MAX = 8;
static prep::TileXY doneTiles[DONE_MAX];  // tuiles écrites, que la carte doit relire
static int nDone = 0;

// mémoire réservée pendant le mode (rendue en sortant)
static PNG *png = nullptr;
static tcol::Recolor *rc = nullptr;
static uint8_t *rowRgb = nullptr;
static File rawOut;
static bool rawOk = false;
static uint32_t rawBytes = 0;     // octets écrits dans le .raw (File::size() d'un fichier encore ouvert en
                                  // écriture lit l'entrée du dossier, pas à jour avant la fermeture)
static char lastErr[40] = "";     // dernier échec, affiché sur la carte

static void lockQ() { xSemaphoreTake(lock, portMAX_DELAY); }
static void unlockQ() { xSemaphoreGive(lock); }

// --- lecture du PNG depuis la SD (rappels de PNGdec) ---
static void *pOpen(const char *name, int32_t *size) {
  File *f = new (std::nothrow) File(SDFS.open(name, FILE_READ));
  if (!f) return nullptr;
  if (!*f) {
    delete f;
    return nullptr;
  }
  *size = (int32_t)f->size();
  return f;
}
static void pClose(void *h) {
  File *f = (File *)h;
  if (f) {
    f->close();
    delete f;
  }
}
static int32_t pRead(PNGFILE *pf, uint8_t *buf, int32_t len) { return ((File *)pf->fHandle)->read(buf, len); }
static int32_t pSeek(PNGFILE *pf, int32_t pos) { return ((File *)pf->fHandle)->seek(pos) ? pos : -1; }

// Ligne de pixels PNG (tous formats) -> 256 × R,G,B ; transparence posée sur du blanc
static void toRgb(PNGDRAW *d, uint8_t *o) {
  const uint8_t *s = d->pPixels, *pal = d->pPalette;
  const int bpp = d->iBpp, w = d->iWidth;
  for (int x = 0; x < w; x++) {
    int r, g, b, a = 255;
    switch (d->iPixelType) {
      case PNG_PIXEL_INDEXED: {
        int idx;
        if (bpp == 8) idx = s[x];
        else idx = (s[(x * bpp) >> 3] >> (8 - bpp - ((x * bpp) & 7))) & ((1 << bpp) - 1);
        r = pal[3 * idx], g = pal[3 * idx + 1], b = pal[3 * idx + 2];
        if (d->iHasAlpha) a = pal[768 + idx];
        break;
      }
      case PNG_PIXEL_TRUECOLOR: {
        int k = bpp == 16 ? 6 : 3;
        r = s[x * k], g = s[x * k + (k / 3)], b = s[x * k + 2 * (k / 3)];
        break;
      }
      case PNG_PIXEL_TRUECOLOR_ALPHA: {
        int k = bpp == 16 ? 8 : 4;
        r = s[x * k], g = s[x * k + k / 4], b = s[x * k + 2 * (k / 4)], a = s[x * k + 3 * (k / 4)];
        break;
      }
      case PNG_PIXEL_GRAY_ALPHA: {
        int k = bpp == 16 ? 4 : 2;
        r = g = b = s[x * k];
        a = s[x * k + k / 2];
        break;
      }
      default: {  // niveaux de gris
        int v;
        if (bpp == 16) v = s[2 * x];
        else if (bpp == 8) v = s[x];
        else v = ((s[(x * bpp) >> 3] >> (8 - bpp - ((x * bpp) & 7))) & ((1 << bpp) - 1)) * 255 / ((1 << bpp) - 1);
        r = g = b = v;
      }
    }
    if (a < 255) {
      r = (r * a + 255 * (255 - a)) / 255;
      g = (g * a + 255 * (255 - a)) / 255;
      b = (b * a + 255 * (255 - a)) / 255;
    }
    o[3 * x] = r, o[3 * x + 1] = g, o[3 * x + 2] = b;
  }
}

static void rawRow(void *, int, const uint16_t *line) {
  if (!rawOk) return;
  if (rawOut.write((const uint8_t *)line, 512) == 512) rawBytes += 512;
  else rawOk = false;
}

static int pDraw(PNGDRAW *d) {
  toRgb(d, rowRgb);
  rc->row(d->y, rowRgb);
  return 1;
}

static bool ensureDir(const char *p) {
  File f = SDFS.open(p);
  bool ok = f && f.isDirectory();
  if (f) f.close();
  return ok || SDFS.mkdir(p);
}

// PNG temporaire -> .raw dans le dossier du thème
static bool convert(const prep::TileXY &t, const char *d, tcol::Theme th, const char **err) {
  if (png->open(TMP_PNG, pOpen, pClose, pRead, pSeek, pDraw) != PNG_SUCCESS) {
    *err = "PNG illisible";
    return false;
  }
  if (png->getWidth() != 256 || png->getHeight() != 256) {
    png->close();
    *err = "tuile pas en 256x256";
    return false;
  }
  SDFS.remove(TMP_RAW);
  rawOut = SDFS.open(TMP_RAW, FILE_WRITE);
  rawOk = (bool)rawOut;
  rawBytes = 0;
  if (!rawOk) {
    png->close();
    *err = "écriture SD impossible";
    return false;
  }
  rc->begin(th, rawRow, nullptr);
  int rcode = png->decode(nullptr, 0);
  png->close();
  rc->finish();
  rawOut.close();
  if (rcode != PNG_SUCCESS || !rawOk || rawBytes != 131072) {
    SDFS.remove(TMP_RAW);
    *err = rcode != PNG_SUCCESS ? "PNG incomplet" : "écriture SD impossible";
    return false;
  }
  char p[48];
  snprintf(p, sizeof(p), "%s/%d", d, t.z);
  if (!ensureDir(d) || !ensureDir(p)) {
    *err = "dossier impossible";
    return false;
  }
  snprintf(p, sizeof(p), "%s/%d/%ld", d, t.z, (long)t.x);
  if (!ensureDir(p)) {
    *err = "dossier impossible";
    return false;
  }
  snprintf(p, sizeof(p), "%s/%d/%ld/%ld.raw", d, t.z, (long)t.x, (long)t.y);
  SDFS.remove(p);
  if (!SDFS.rename(TMP_RAW, p)) {  // la carte ne voit jamais une tuile à moitié écrite
    *err = "renommage impossible";
    return false;
  }
  return true;
}

static void worker(void *) {
  WiFiClientSecure tls;
  tls.setInsecure();  // voir l'en-tête du fichier
  WiFiClient plain;
  HTTPClient http;
  http.setReuse(true);  // une seule connexion pour toutes les tuiles
  http.setUserAgent(TILE_PREP_UA);
  http.setConnectTimeout(8000);
  http.setTimeout(15000);
  while (!quit) {
    if (WiFi.status() != WL_CONNECTED) {
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    prep::TileXY t;
    char d[20], tm[128];
    tcol::Theme th;
    lockQ();
    bool got = queue.next(t, millis());
    snprintf(d, sizeof(d), "%s", dir);
    snprintf(tm, sizeof(tm), "%s", tmpl);
    th = theme;
    unlockQ();
    if (!got) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    char u[160];
    prep::url(u, sizeof(u), tm, t, th == tcol::T_LIGHT);
    if (prep::themed(tm)) th = tcol::T_OSM;  // déjà au thème : conversion seule
    const char *err = "réseau";
    bool ok = false;
    int code = -1;
    bool began = strncmp(u, "https://", 8) == 0 ? http.begin(tls, u) : http.begin(plain, u);
    if (began) {
      code = http.GET();
      int32_t len = http.getSize();  // -1 : taille inconnue (envoi par morceaux)
      if (code == 200 && len <= PNG_MAX) {
        SDFS.remove(TMP_PNG);
        File f = SDFS.open(TMP_PNG, FILE_WRITE);
        if (f) {
          int n = http.writeToStream(&f);  // octets reçus (négatif : erreur)
          f.close();
          if (n > 0 && n <= PNG_MAX && (len < 0 || n == len)) ok = convert(t, d, th, &err);
          else err = "téléchargement incomplet";
        } else {
          err = "écriture SD impossible";
        }
      } else if (code == 200) {
        err = "tuile trop grosse";
      }
      http.end();
    }
    if (!ok) Serial.printf("[prépa] %d/%ld/%ld : %s (HTTP %d)\n", t.z, (long)t.x, (long)t.y, err, code);
    lockQ();
    queue.done(t, ok, millis());
    if (code == 403 || code == 418 || code == 429) {
      char why[40];
      snprintf(why, sizeof(why), "OSM refuse (HTTP %d)", code);
      queue.stop(why);
    }
    if (ok && nDone < DONE_MAX) doneTiles[nDone++] = t;
    if (!ok) {
      if (code > 0 && code != 200) snprintf(lastErr, sizeof(lastErr), "HTTP %d", code);
      else if (code < 0) snprintf(lastErr, sizeof(lastErr), "réseau (%d)", code);
      else snprintf(lastErr, sizeof(lastErr), "%s", err);
    }
    unlockQ();
    vTaskDelay(pdMS_TO_TICKS(ok ? 20 : 500));  // jamais de boucle serrée sur le serveur
  }
  SDFS.remove(TMP_PNG);
  running = false;
  vTaskDelete(nullptr);
}

static void freeAll() {
  if (png) {
    png->~PNG();
    free(png);
    png = nullptr;
  }
  delete rc;
  rc = nullptr;
  free(rowRgb);
  rowRgb = nullptr;
}

// Démarre la tâche avec le modèle d'adresse des tuiles (le Wi-Fi est géré à part, par wnet).
// false : pas assez de mémoire.
static bool start(const char *urlTemplate) {
  if (running) return true;
  snprintf(tmpl, sizeof(tmpl), "%s", urlTemplate);
  if (!lock) lock = xSemaphoreCreateMutex();
  png = (PNG *)malloc(sizeof(PNG));
  if (png) new (png) PNG();
  rc = new (std::nothrow) tcol::Recolor();
  rowRgb = (uint8_t *)malloc(3 * 256);
  if (!png || !rc || !rowRgb) {
    Serial.printf("[prépa] mémoire insuffisante (libre : %u)\n", (unsigned)ESP.getFreeHeap());
    freeAll();
    return false;
  }
  lockQ();
  queue.reset();
  nDone = 0;
  lastErr[0] = 0;
  unlockQ();
  quit = false;
  running = true;
  if (xTaskCreatePinnedToCore(worker, "tuiles", 8192, nullptr, 1, &task, 0) != pdPASS) {
    running = false;
    freeAll();
    return false;
  }
  Serial.printf("[prépa] démarrée, mémoire libre : %u\n", (unsigned)ESP.getFreeHeap());
  return true;
}

// Arrête la tâche (attend la fin de la tuile en cours, 20 s au plus) et rend la mémoire
static void stop() {
  if (!running) return;
  quit = true;
  for (int i = 0; i < 200 && running; i++) delay(100);
  if (!running) freeAll();  // sinon la tâche tient encore la mémoire : tant pis, la carte redémarre souvent
}

static bool active() { return running; }

// Dossier et thème des tuiles écrites (suit le thème de la carte)
static void target(const char *d, tcol::Theme th) {
  if (!lock) return;
  lockQ();
  snprintf(dir, sizeof(dir), "%s", d);
  theme = th;
  unlockQ();
}

// Tuiles visibles qui manquent sur la SD (après chaque image de la carte)
static void want(const prep::TileXY *t, int n) {
  if (!running) return;
  lockQ();
  queue.want(t, n);
  unlockQ();
}

// Tuiles écrites depuis le dernier appel (à relire par la carte) ; compteurs pour l'écran
struct Stats {
  uint32_t fetched, failed;
  int queued;
  bool stopped;
  char why[40];
  char lastErr[40];  // dernier échec (vide s'il n'y en a pas eu)
};
static int takeDone(prep::TileXY *out, int max, Stats &st) {
  if (!lock) return 0;
  lockQ();
  int n = nDone < max ? nDone : max;
  memcpy(out, doneTiles, sizeof(prep::TileXY) * n);
  nDone = 0;
  st.fetched = queue.fetched;
  st.failed = queue.failed;
  st.queued = queue.queued();
  st.stopped = queue.stopped();
  snprintf(st.why, sizeof(st.why), "%s", queue.why());
  snprintf(st.lastErr, sizeof(st.lastErr), "%s", lastErr);
  unlockQ();
  return n;
}

}  // namespace tdl
