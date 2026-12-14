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
//
// Sécurité (cartes avec écran, BLE_SECURE défini dans config.h) : appairage LE Secure Connections avec protection
// contre l'interception (code à 6 chiffres affiché par la carte, tapé sur le téléphone), clés gardées (« bonding »).
// La carte le demande à chaque connexion : un téléphone déjà appairé chiffre la liaison sans rien demander.
// Le réseau Wi-Fi n'est accepté que sur une liaison chiffrée ; avec « appairage obligatoire », plus rien ne l'est
// sans chiffrement (la carte répond PAIR_REQUIRED).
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
  bool encrypted = false;    // liaison chiffrée (téléphone appairé)
  uint32_t passkey = 0;      // appairage en cours : code à afficher (0 : aucun)
  uint8_t pairResult = 0;    // dernier appairage : 0 rien, 1 réussi, 2 échoué (remis à 0 par bleLinkTakePairResult)
  char name[24] = "";        // nom de la carte dans l'appli, ex. BikeCopilot-ONX-A1B2
};

// Un message reçu (en-tête de 2 octets compris), à traiter dans loop()
struct BleMsg {
  uint16_t len = 0;
  bool enc = false;  // reçu sur une liaison chiffrée
  uint8_t data[244];
};

namespace blelink {
static SemaphoreHandle_t mtx = nullptr;
static QueueHandle_t queue = nullptr;  // messages autres que GPS_FIX
static NimBLECharacteristic *event = nullptr;
static PhoneSample shared;
static BleLinkInfo info;
static volatile bool secRequired = false;  // appairage obligatoire (réglage de la carte)
static bool stopped = false;               // pile BLE arrêtée (Wi-Fi en cours) : redémarrage de la carte pour la relancer

static void notifyRaw(const uint8_t *data, size_t n) {
  if (!event) return;
  event->setValue(data, n);
  event->notify();
}

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, ble_gap_conn_desc *desc) override {
    xSemaphoreTake(mtx, portMAX_DELAY);
    info.connected = true;
    info.advertising = false;
    info.encrypted = desc->sec_state.encrypted;
    xSemaphoreGive(mtx);
#ifdef BLE_SECURE
    NimBLEDevice::startSecurity(desc->conn_handle);  // appairé : chiffrement direct ; sinon demande d'appairage
#endif
  }
  void onDisconnect(NimBLEServer *) override {
    xSemaphoreTake(mtx, portMAX_DELAY);
    info.connected = false;
    info.encrypted = false;
    info.passkey = 0;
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
  // Code à afficher pendant l'appairage (la carte affiche, le téléphone saisit)
  uint32_t onPassKeyRequest() override {
    uint32_t k = 100000 + esp_random() % 900000;
    xSemaphoreTake(mtx, portMAX_DELAY);
    info.passkey = k;
    xSemaphoreGive(mtx);
    return k;
  }
  void onAuthenticationComplete(ble_gap_conn_desc *desc) override {
    xSemaphoreTake(mtx, portMAX_DELAY);
    bool wasPairing = info.passkey != 0;
    info.encrypted = desc->sec_state.encrypted;
    info.passkey = 0;
    if (wasPairing) info.pairResult = info.encrypted ? 1 : 2;
    xSemaphoreGive(mtx);
  }
};

class FeedCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *c, ble_gap_conn_desc *desc) override {
    auto v = c->getValue();
    const uint8_t *d = (const uint8_t *)v.data();
    size_t n = v.size();
    const bool enc = desc && desc->sec_state.encrypted;
    if (secRequired && !enc) {  // appairage obligatoire : on le rappelle au téléphone (au plus toutes les 5 s)
      static uint32_t last = 0;
      if (!last || millis() - last > 5000) {
        last = millis() | 1;
        uint8_t m[2];
        notifyRaw(m, bleBuildPairRequired(m));
      }
      return;
    }
    if (n >= 2 && d[0] != BLE_MSG_GPS_FIX) {  // destination, lieux, fichiers : traités par loop()
      if (!queue || n > sizeof(BleMsg::data)) return;
      static BleMsg m;  // un seul rappel à la fois (tâche NimBLE) : statique pour épargner la pile
      m.enc = enc;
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
#ifdef BLE_SECURE
  NimBLEDevice::setSecurityAuth(true, true, true);           // clés gardées, anti-interception, Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);    // la carte affiche le code, le téléphone le saisit
#endif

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
  if (blelink::stopped) return;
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
static void bleLinkNotify(const uint8_t *data, size_t n) { blelink::notifyRaw(data, n); }

// Appairage obligatoire : sans liaison chiffrée, les messages du téléphone sont ignorés.
static void bleLinkSetRequired(bool on) { blelink::secRequired = on; }

// Résultat du dernier appairage (1 réussi, 2 échoué), une seule fois ; 0 sinon.
static uint8_t bleLinkTakePairResult() {
  if (!blelink::mtx) return 0;
  xSemaphoreTake(blelink::mtx, portMAX_DELAY);
  uint8_t r = blelink::info.pairResult;
  blelink::info.pairResult = 0;
  xSemaphoreGive(blelink::mtx);
  return r;
}

// Oublie tous les téléphones appairés (il faudra aussi « oublier » la carte dans les réglages Bluetooth du téléphone).
static void bleLinkForgetBonds() {
  if (blelink::stopped) return;
  bleLinkDisconnect();
  NimBLEDevice::deleteAllBonds();
}

// Arrête la pile BLE et libère sa mémoire (pendant le Wi-Fi : mise à jour, transfert). Le Wi-Fi sans veille de la
// radio n'est permis que sans Bluetooth, et la RAM libérée sert au serveur web et au HTTPS. Pour relancer le
// BLE, la carte redémarre (bleLinkStopped() dit s'il faut le faire).
static void bleLinkStop() {
  using namespace blelink;
  if (!mtx || stopped) return;
  stopped = true;
  NimBLEDevice::deinit(true);
  event = nullptr;
  xSemaphoreTake(mtx, portMAX_DELAY);
  info.connected = false;
  info.advertising = false;
  xSemaphoreGive(mtx);
  Serial.printf("[ble] arrêté (Wi-Fi), mémoire libre : %u\n", (unsigned)ESP.getFreeHeap());
}

static bool bleLinkStopped() { return blelink::stopped; }
