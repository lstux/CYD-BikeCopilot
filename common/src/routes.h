// Traces GPX à suivre, rangées sur la carte SD dans /routes/ : réception depuis le téléphone (messages
// FILE_BEGIN / FILE_DATA / FILE_END, protocole v1.1) et liste proposée dans « Destination ».
// Le fichier est écrit sous un nom temporaire, vérifié (taille, CRC-32), puis renommé : une trace à moitié
// reçue ne remplace jamais la précédente.
#pragma once
#include <Arduino.h>
#include "sdfs.h"
#include "ble_proto.h"

#define ROUTES_DIR "/routes"
#define ROUTES_MAX 24

namespace routes {

// --- liste ---
static char names[ROUTES_MAX][BLE_NAME_MAX + 1];  // sans extension
static int n = 0;

static void path(const char *name, char *out, size_t max) { snprintf(out, max, ROUTES_DIR "/%s.gpx", name); }

// Relit le contenu de /routes/ (ordre alphabétique)
static void scan() {
  n = 0;
  File dir = SDFS.open(ROUTES_DIR);
  if (!dir || !dir.isDirectory()) return;
  for (File f = dir.openNextFile(); f && n < ROUTES_MAX; f = dir.openNextFile()) {
    const char *nm = f.name();
    const char *base = strrchr(nm, '/');
    base = base ? base + 1 : nm;
    size_t l = strlen(base);
    bool gpx = !f.isDirectory() && l > 4 && strcasecmp(base + l - 4, ".gpx") == 0;
    f.close();
    if (!gpx || l - 4 > BLE_NAME_MAX) continue;
    memcpy(names[n], base, l - 4);
    names[n][l - 4] = 0;
    n++;
  }
  dir.close();
  for (int i = 1; i < n; i++)  // tri par insertion
    for (int j = i; j > 0 && strcasecmp(names[j], names[j - 1]) < 0; j--) {
      char t[BLE_NAME_MAX + 1];
      memcpy(t, names[j], sizeof(t));
      memcpy(names[j], names[j - 1], sizeof(t));
      memcpy(names[j - 1], t, sizeof(t));
    }
}

// --- réception ---
struct Rx {
  bool active = false;
  uint8_t id = 0;
  uint32_t size = 0, crc = 0, got = 0, crcNow = 0;
  char name[BLE_NAME_MAX + 1] = "";
  File f;
  int status = BLE_FILE_OK;  // erreur pendant la réception (renvoyée à la fin)
};
static Rx rx;

static void tmpPath(char *out, size_t max) { snprintf(out, max, ROUTES_DIR "/%s.tmp", rx.name); }

static void cancel() {
  if (rx.f) rx.f.close();
  char t[64];
  tmpPath(t, sizeof(t));
  SDFS.remove(t);
  rx.active = false;
}

// Renvoient le résultat à notifier au téléphone, ou -1 s'il n'y a rien à répondre (réception en cours).
static int begin(const BleFileBegin &b, bool sdOk) {
  if (rx.active) cancel();
  rx = Rx();
  rx.id = b.id;
  if (b.kind != BLE_FILE_ROUTE) return BLE_FILE_WRITE_ERR;
  if (!sdOk) return BLE_FILE_NO_STORAGE;
  if (b.size > BLE_FILE_MAX) return BLE_FILE_TOO_BIG;
  rx.size = b.size;
  rx.crc = b.crc;
  snprintf(rx.name, sizeof(rx.name), "%s", b.name);
  SDFS.mkdir(ROUTES_DIR);
  char t[64];
  tmpPath(t, sizeof(t));
  rx.f = SDFS.open(t, FILE_WRITE);
  if (!rx.f) return BLE_FILE_WRITE_ERR;
  rx.active = true;
  Serial.printf("[ble] réception de %s.gpx (%lu octets)\n", rx.name, (unsigned long)rx.size);
  return -1;
}

static int data(uint8_t id, uint32_t offset, const uint8_t *d, size_t len) {
  if (!rx.active || id != rx.id) return -1;  // pas de réception en cours : réponse à FILE_END
  if (rx.status != BLE_FILE_OK) return -1;
  if (offset != rx.got || rx.got + len > rx.size) {
    rx.status = BLE_FILE_BAD_SEQ;
    return -1;
  }
  if (rx.f.write(d, len) != len) {
    rx.status = BLE_FILE_WRITE_ERR;
    return -1;
  }
  rx.crcNow = bleCrc32(rx.crcNow, d, len);
  rx.got += len;
  return -1;
}

// Fin du fichier : vérifie et met en place. ok = nom définitif dans finalName.
static int end(uint8_t id, char *finalName, size_t max) {
  if (!rx.active || id != rx.id) return BLE_FILE_BAD_SEQ;
  rx.f.close();
  int st = rx.status;
  if (st == BLE_FILE_OK && rx.got != rx.size) st = BLE_FILE_BAD_SEQ;
  if (st == BLE_FILE_OK && rx.crcNow != rx.crc) st = BLE_FILE_BAD_CRC;
  char t[64], p[64];
  tmpPath(t, sizeof(t));
  path(rx.name, p, sizeof(p));
  if (st == BLE_FILE_OK) {
    SDFS.remove(p);
    if (!SDFS.rename(t, p)) st = BLE_FILE_WRITE_ERR;
  }
  if (st != BLE_FILE_OK) SDFS.remove(t);
  rx.active = false;
  snprintf(finalName, max, "%s", rx.name);
  Serial.printf("[ble] %s.gpx : %s\n", rx.name, st == BLE_FILE_OK ? "reçue" : "échec");
  if (st == BLE_FILE_OK) scan();
  return st;
}

}  // namespace routes
