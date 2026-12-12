// Liaison téléphone en Bluetooth LE, commune à toutes les cartes : la carte est PÉRIPHÉRIQUE, l'appli
// Android BLE-Companion se connecte et écrit sa position dans la caractéristique Feed
// (protocole : common/ble/PROTOCOL.md). Le reste du code ne voit qu'un PhoneSample (phonefix.h).
//
// À inclure dans UN SEUL fichier .cpp de la carte (définitions statiques), avec NimBLE-Arduino 1.4.x.
// Les rappels BLE arrivent sur la tâche de NimBLE : l'état partagé est protégé par un mutex.
#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>
#include "ble_proto.h"
#include "blesample.h"

struct BleLinkInfo {
  bool started = false;      // bleLinkBegin() appelée
  bool advertising = false;  // la carte s'annonce, en attente d'un téléphone
  bool connected = false;    // un téléphone est connecté
  uint16_t mtu = 0;          // taille de paquet négociée (0 = pas encore)
  uint32_t msgs = 0;         // positions reçues depuis le démarrage
  char name[24] = "";        // nom de la carte dans l'appli, ex. BikeCopilot-ONX-A1B2
};

namespace blelink {
static SemaphoreHandle_t mtx = nullptr;
static PhoneSample shared;
static BleLinkInfo info;

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *) override {
    xSemaphoreTake(mtx, portMAX_DELAY);
    info.connected = true;
    info.advertising = false;
    xSemaphoreGive(mtx);
  }
  void onDisconnect(NimBLEServer *) override {
    xSemaphoreTake(mtx, portMAX_DELAY);
    info.connected = false;
    info.mtu = 0;
    info.advertising = true;
    xSemaphoreGive(mtx);
    NimBLEDevice::startAdvertising();  // l'annonce s'arrête à la connexion : on la reprend
  }
  void onMTUChange(uint16_t mtu, ble_gap_conn_desc *) override {
    xSemaphoreTake(mtx, portMAX_DELAY);
    info.mtu = mtu;
    xSemaphoreGive(mtx);
  }
};

class FeedCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *c) override {
    auto v = c->getValue();
    PhoneSample s;
    if (!bleFeedToSample((const uint8_t *)v.data(), v.size(), millis(), s)) return;  // type inconnu : ignoré
    xSemaphoreTake(mtx, portMAX_DELAY);
    shared = s;
    info.msgs++;
    xSemaphoreGive(mtx);
  }
};
}  // namespace blelink

// Démarre l'annonce. prefix : début du nom (ex. "BikeCopilot-ONX"), complété par la fin de l'adresse.
// Sans effet si déjà démarrée (on peut l'appeler quand l'utilisateur choisit la source « téléphone »).
static void bleLinkBegin(const char *prefix, BleBoardKind boardId) {
  using namespace blelink;
  if (mtx) return;
  mtx = xSemaphoreCreateMutex();
  char name[24];
  snprintf(name, sizeof(name), "%s-%04X", prefix, (unsigned)((ESP.getEfuseMac() >> 32) & 0xFFFF));

  NimBLEDevice::init(name);
  NimBLEDevice::setMTU(247);  // le téléphone en demande autant ; minimum exigé par le protocole : 25

  NimBLEServer *server = NimBLEDevice::createServer();
  server->setCallbacks(new ServerCb());
  NimBLEService *svc = server->createService(BLE_UUID_SERVICE);

  // Device Info (lecture) : version du protocole, type de carte, messages acceptés
  uint8_t di[8];
  const uint8_t accepted[] = {BLE_MSG_GPS_FIX};
  size_t n = bleBuildDeviceInfo(di, boardId, accepted, sizeof(accepted));
  NimBLECharacteristic *ci = svc->createCharacteristic(BLE_UUID_INFO, NIMBLE_PROPERTY::READ);
  ci->setValue(di, n);

  // Feed (écriture, avec ou sans réponse) : messages du téléphone
  NimBLECharacteristic *cf = svc->createCharacteristic(BLE_UUID_FEED, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  cf->setCallbacks(new FeedCb());

  // Event (notification) : réservée pour plus tard, présente pour que les UUID ne changent plus
  svc->createCharacteristic(BLE_UUID_EVENT, NIMBLE_PROPERTY::NOTIFY);
  svc->start();

  // L'UUID du service est dans l'annonce (c'est ce que filtre l'appli) ; le nom va dans la réponse au scan.
  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_UUID_SERVICE);
  adv->setScanResponse(true);
  NimBLEDevice::startAdvertising();

  xSemaphoreTake(mtx, portMAX_DELAY);
  strncpy(info.name, name, sizeof(info.name) - 1);
  info.started = true;
  info.advertising = true;
  xSemaphoreGive(mtx);
  Serial.printf("[ble] annonce : %s\n", name);
}

// Copie du dernier point reçu ; false si aucun.
static bool bleLinkGetSample(PhoneSample &out) {
  if (!blelink::mtx) return false;
  xSemaphoreTake(blelink::mtx, portMAX_DELAY);
  out = blelink::shared;
  xSemaphoreGive(blelink::mtx);
  return out.have;
}

static void bleLinkGetInfo(BleLinkInfo &out) {
  if (!blelink::mtx) {
    out = BleLinkInfo();
    return;
  }
  xSemaphoreTake(blelink::mtx, portMAX_DELAY);
  out = blelink::info;
  xSemaphoreGive(blelink::mtx);
}

// Déconnecte le téléphone courant ; l'annonce reprend (utile pour changer de téléphone).
static void bleLinkDisconnect() {
  NimBLEServer *server = NimBLEDevice::getServer();
  if (server && server->getConnectedCount() > 0) {
    std::vector<uint16_t> peers = server->getPeerDevices();
    for (uint16_t h : peers) server->disconnect(h);
  }
}
