// Lieux envoyés par le téléphone (appli BLE-Companion, messages PLACE) : liste remplacée en entier à chaque
// envoi, gardée en mémoire interne (Preferences) pour rester disponible sans téléphone.
// Proposés dans la liste « Destination » de la page Direction.
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "ble_proto.h"

#define PLACES_MAX 16

struct Place {
  double lat = 0, lon = 0;
  char name[BLE_NAME_MAX + 1] = "";
};

namespace places {

static Place list[PLACES_MAX];
static int n = 0;
static Place staging[PLACES_MAX];  // liste en cours de réception
static int stagingCount = -1;

static void load() {
  Preferences p;
  p.begin("places", true);
  n = p.getUChar("n", 0);
  if (n > PLACES_MAX) n = 0;
  if (n && p.getBytes("list", list, sizeof(Place) * n) != sizeof(Place) * n) n = 0;
  p.end();
  for (int i = 0; i < n; i++) list[i].name[BLE_NAME_MAX] = 0;
}

static void save() {
  Preferences p;
  p.begin("places", false);
  p.putUChar("n", (uint8_t)n);
  if (n) p.putBytes("list", list, sizeof(Place) * n);
  else p.remove("list");
  p.end();
}

// Un message PLACE reçu. Renvoie true quand la liste vient d'être remplacée (dernier lieu reçu).
static bool receive(const BlePlace &pl) {
  if (pl.count == 0) {
    n = 0;
    save();
    return true;
  }
  int count = pl.count > PLACES_MAX ? PLACES_MAX : pl.count;
  if (pl.index == 0) stagingCount = count;
  if (stagingCount != count || pl.index >= count) return false;  // envoi incomplet ou mélangé : ignoré
  Place &d = staging[pl.index];
  d.lat = pl.dest.lat;
  d.lon = pl.dest.lon;
  snprintf(d.name, sizeof(d.name), "%s", pl.dest.name[0] ? pl.dest.name : "Lieu");
  if (pl.index != count - 1) return false;
  memcpy(list, staging, sizeof(Place) * count);
  n = count;
  stagingCount = -1;
  save();
  Serial.printf("[ble] %d lieu(x) reçu(s)\n", n);
  return true;
}

}  // namespace places
