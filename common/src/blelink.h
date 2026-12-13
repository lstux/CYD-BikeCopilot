// Liaison téléphone en Bluetooth LE, commune à toutes les cartes : la carte est PÉRIPHÉRIQUE, l'appli
// Android BLE-Companion se connecte et écrit sa position dans la caractéristique Feed
// (protocole : common/ble/PROTOCOL.md). Le reste du code ne voit qu'un PhoneSample (phonefix.h).
//
// À inclure dans UN SEUL fichier .cpp de la carte (définitions statiques), avec NimBLE-Arduino 1.4.x.
// Les rappels BLE arrivent sur la tâche de NimBLE : l'état partagé est protégé par un mutex.
// Les messages autres que GPS_FIX (destination, lieux, fichiers…) sont mis dans une file et traités par
// loop() avec bleLinkPollMsg() : la carte SD et l'écran ne sont ainsi touchés que depuis la boucle principale.
// Quand la file est pleine, le rappel attend (jusqu'à 2 s) : avec des écritures « avec réponse », le téléphone
// patiente aussi, ce qui règle le débit d'un envoi de fichier.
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

// Un message reçu (en-tête de 2 octets compris), à traiter dans loop()
struct BleMsg {
  uint16_t len = 0;
  uint8_t data[244];
};

namespace blelink {
static SemaphoreHandle_t mtx = nullptr;
static QueueHandle_t queue = nullptr;  // messages autres que GPS_FIX
static NimBLECharacteristic *event = nullptr;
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
    const uint8_t *d = (const uint8_t *)v.data();
    size_t n = v.size();
    if (n >= 2 && d[0] != BLE_MSG_GPS_FIX) {  // destination, lieux, fichiers : traités par loop()
      if (!queue || n > sizeof(BleMsg::data)) return;
      static BleMsg m;  // un seul rappel à la fois (tâche NimBLE) : statique pour épargner la pile
      m.len = (uint16_t)n;
      memcpy(m.data, d, n);
      xQueueSend(queue, &m, pdMS_TO_TICKS(2000));
      return;
    }
    PhoneSample s;
    if (!bleFeedToSample(d, n, millis(), s)) return;  // type inconnu : ignoré
    xSemaphoreTake(mtx, portMAX_DELAY);
    shared = s;
    info.msgs++;
    xSemaphoreGive(mtx);
  }
};
}  // namespace blelink

// Démarre l'annonce. prefix : début du nom (ex. "BikeCopilot-ONX"), complété par la fin de l'adresse.
// accepted : types de messages traités par la carte (Device Info) ; par défaut la position seule.
// Sans effet si déjà démarrée (on peut l'appeler quand l'utilisateur choisit la source « téléphone »).
static void bleLinkBegin(const char *prefix, BleBoardKind boardId, const uint8_t *accepted = nullptr, uint8_t nAccepted = 0) {
  using namespace blelink;
  if (mtx) return;
  mtx = xSemaphoreCreateMutex();
  static const uint8_t gpsOnly[] = {BLE_MSG_GPS_FIX};
  if (!accepted || nAccepted == 0) {
    accepted = gpsOnly;
    nAccepted = 1;
  }
  if (nAccepted > 1) queue = xQueueCreate(12, sizeof(BleMsg));
  char name[24];
  snprintf(name, sizeof(name), "%s-%04X", prefix, (unsigned)((ESP.getEfuseMac() >> 32) & 0xFFFF));

  NimBLEDevice::init(name);
  NimBLEDevice::setMTU(247);  // le téléphone en demande autant ; minimum exigé par le protocole : 25

  NimBLEServer *server = NimBLEDevice::createServer();
  server->setCallbacks(new ServerCb());
  NimBLEService *svc = server->createService(BLE_UUID_SERVICE);

  // Device Info (lecture) : version du protocole, type de carte, messages acceptés
  uint8_t di[4 + 16];
  if (nAccepted > 16) nAccepted = 16;
  size_t n = bleBuildDeviceInfo(di, boardId, accepted, nAccepted);
  NimBLECharacteristic *ci = svc->createCharacteristic(BLE_UUID_INFO, NIMBLE_PROPERTY::READ);
  ci->setValue(di, n);

  // Feed (écriture, avec ou sans réponse) : messages du téléphone
  NimBLECharacteristic *cf = svc->createCharacteristic(BLE_UUID_FEED, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  cf->setCallbacks(new FeedCb());

  // Event (notification) : réponses de la carte (FILE_ACK…)
  event = svc->createCharacteristic(BLE_UUID_EVENT, NIMBLE_PROPERTY::NOTIFY);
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

// Prochain message en attente (destination, lieux, fichiers…) ; false s'il n'y en a pas. À appeler dans loop().
static bool bleLinkPollMsg(BleMsg &m) {
  return blelink::queue && xQueueReceive(blelink::queue, &m, 0) == pdTRUE;
}

// Envoie un message au téléphone (caractéristique Event), s'il est connecté et abonné.
static void bleLinkNotify(const uint8_t *data, size_t n) {
  if (!blelink::event) return;
  blelink::event->setValue(data, n);
  blelink::event->notify();
}
