// Variante « app EspOS » (-DESPOS_APP=1) : BikeCopilot lancé par EspOS (https://github.com/lstux/EspOS).
// EspOS copie firmware.bin dans sa partition « app » (ota_1) et redémarre dessus. EspOS reste dans « os » (ota_0) :
// BikeCopilot ne doit jamais y écrire, donc pas de mise à jour par le site (voir fwupdate.h).
//
//   espos::begin()    en tout premier dans setup() : le prochain démarrage (reset, plantage, coupure) ramène à EspOS
//   espos::restart()  redémarrage voulu par BikeCopilot : revient dans BikeCopilot
//   espos::quit()     retour à EspOS
//
// Sans ESPOS_APP, restart() est un simple redémarrage.
#pragma once
#include <Arduino.h>
#ifdef ESPOS_APP
#include <string.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <nvs.h>

// EspOS et BikeCopilot partagent la partition NVS, et leurs deux versions de NimBLE y rangent les appareils
// appairés sous le même nom. On sépare les listes, sinon « Oublier les téléphones » effacerait les claviers et
// manettes d'EspOS. Nécessite l'option de l'éditeur de liens -Wl,--wrap=nvs_open (platformio.ini).
extern "C" esp_err_t __real_nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *out);
extern "C" esp_err_t __wrap_nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *out) {
  if (name && strcmp(name, "nimble_bond") == 0) name = "bc_bond";
  return __real_nvs_open(name, mode, out);
}
#endif

namespace espos {

#ifdef ESPOS_APP
static bool hasOs = false;  // faux si l'image a été flashée seule, sans EspOS

static void begin() {
  const esp_partition_t *os = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, "os");
  if (!os || os == esp_ota_get_running_partition()) return;
  esp_err_t err = esp_ota_set_boot_partition(os);
  hasOs = err == ESP_OK;
  Serial.printf("[espos] retour à EspOS au prochain démarrage : %s\n", hasOs ? "oui" : esp_err_to_name(err));
}

static void quit() { ESP.restart(); }
#endif

static void restart() {
#ifdef ESPOS_APP
  if (hasOs) esp_ota_set_boot_partition(esp_ota_get_running_partition());
#endif
  ESP.restart();
}

}  // namespace espos
