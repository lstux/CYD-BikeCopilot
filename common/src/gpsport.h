// GPS série, commun aux cartes qui en ont un (CYD, ONX2432G028).
//  - Trouve tout seul la vitesse du GPS (essaie 38400, 9600, 115200, 57600, 19200, 4800 bauds) en regardant
//    si TinyGPSPlus reçoit des trames NMEA valides : GPS optionnel, branché ou non, avant ou après le démarrage.
//  - Si la broche TX vers le GPS est câblée (txPin >= 0) et que c'est un u-blox (BN-220, BN-180, NEO-M8…),
//    le configure : vitesse cible, cadence (5 Hz par défaut), seules les trames RMC et GGA (celles que lit
//    TinyGPSPlus), puis enregistre la configuration dans le GPS. Sans TX, garde la vitesse trouvée.
// Tout est non bloquant : poll() est appelée à chaque tour de loop().
#pragma once
#include <Arduino.h>
#include <TinyGPSPlus.h>

class GpsPort {
 public:
  enum State { SEARCH, FOUND, ABSENT };

  void begin(HardwareSerial &ser, int rxPin, int txPin, uint32_t targetBaud, int rateHz) {
    ser_ = &ser;
    rx_ = rxPin;
    tx_ = txPin;
    target_ = targetBaud;
    rateHz_ = rateHz < 1 ? 1 : (rateHz > 10 ? 10 : rateHz);
    ser_->setRxBufferSize(4096);  // marge pendant les redessins de la carte (~1 s de trames)
    idx_ = 0;
    open(target_);
  }

  // Lit les octets reçus, les donne à TinyGPSPlus et fait avancer la recherche de vitesse.
  void poll(TinyGPSPlus &g, uint32_t now) {
    while (ser_->available()) g.encode(ser_->read());
    uint32_t ok = g.passedChecksum();
    switch (state_) {
      case SEARCH:
        if (ok >= okAtOpen_ + 3) {  // trois trames valides : c'est la bonne vitesse
          found(g, now);
        } else if (now - openedMs_ > 1500) {
          if (++idx_ >= NB_BAUDS) {
            state_ = ABSENT;  // rien : on réessaiera plus tard (GPS branché après le démarrage)
            absentSince_ = now;
            idx_ = 0;
            Serial.println("[gps] aucun GPS détecté");
          }
          open(state_ == ABSENT ? target_ : BAUDS[idx_]);
          okAtOpen_ = g.passedChecksum();
        }
        break;
      case FOUND:
        if (ok != lastOk_) {
          lastOk_ = ok;
          lastOkMs_ = now;
        } else if (now - lastOkMs_ > 5000) {  // plus rien depuis 5 s : débranché ou vitesse changée
          Serial.println("[gps] plus de trames, nouvelle recherche");
          state_ = SEARCH;
          idx_ = 0;
          open(BAUDS[0]);
          okAtOpen_ = ok;
        }
        break;
      case ABSENT:
        if (ok >= okAtOpen_ + 3) {
          found(g, now);
        } else if (now - absentSince_ > 20000) {  // nouvelle série d'essais toutes les 20 s
          state_ = SEARCH;
          idx_ = 0;
          open(BAUDS[0]);
          okAtOpen_ = ok;
        }
        break;
    }
  }

  State state() const { return state_; }
  uint32_t baud() const { return baud_; }
  bool configured() const { return configured_; }  // configuration u-blox envoyée

 private:
  static constexpr int NB_BAUDS = 6;
  const uint32_t BAUDS[NB_BAUDS] = {38400, 9600, 115200, 57600, 19200, 4800};

  HardwareSerial *ser_ = nullptr;
  int rx_ = -1, tx_ = -1, rateHz_ = 5;
  uint32_t target_ = 38400, baud_ = 0;
  State state_ = SEARCH;
  int idx_ = 0;
  uint32_t openedMs_ = 0, okAtOpen_ = 0, lastOk_ = 0, lastOkMs_ = 0, absentSince_ = 0;
  bool configured_ = false;

  void open(uint32_t baud) {
    ser_->end();
    ser_->begin(baud, SERIAL_8N1, rx_, tx_);
    baud_ = baud;
    openedMs_ = millis();
  }

  void found(TinyGPSPlus &g, uint32_t now) {
    Serial.printf("[gps] trames NMEA à %lu bauds\n", (unsigned long)baud_);
    if (tx_ >= 0 && !configured_) configure(g);
    state_ = FOUND;
    lastOk_ = g.passedChecksum();
    lastOkMs_ = now;
  }

  // --- u-blox (protocole UBX) ---
  void ubx(uint8_t cls, uint8_t id, const uint8_t *payload, uint16_t len) {
    uint8_t h[6] = {0xB5, 0x62, cls, id, (uint8_t)(len & 0xFF), (uint8_t)(len >> 8)};
    uint8_t a = 0, b = 0;
    for (int i = 2; i < 6; i++) { a += h[i]; b += a; }
    for (uint16_t i = 0; i < len; i++) { a += payload[i]; b += a; }
    ser_->write(h, 6);
    ser_->write(payload, len);
    ser_->write(a);
    ser_->write(b);
    ser_->flush();
    delay(30);  // laisse le GPS traiter le message
  }

  void msgRate(uint8_t nmeaId, uint8_t rate) {  // CFG-MSG : fréquence d'une trame NMEA standard (classe 0xF0)
    const uint8_t p[3] = {0xF0, nmeaId, rate};
    ubx(0x06, 0x01, p, 3);
  }

  void configure(TinyGPSPlus &g) {
    // Trames inutiles pour TinyGPSPlus : GLL (01), GSA (02), GSV (03), VTG (05). On garde GGA (00) et RMC (04).
    msgRate(0x01, 0);
    msgRate(0x02, 0);
    msgRate(0x03, 0);
    msgRate(0x05, 0);
    msgRate(0x00, 1);
    msgRate(0x04, 1);
    // CFG-RATE : période de mesure en ms, 1 solution par mesure, temps GPS
    uint16_t ms = 1000 / rateHz_;
    const uint8_t rate[6] = {(uint8_t)(ms & 0xFF), (uint8_t)(ms >> 8), 1, 0, 1, 0};
    ubx(0x06, 0x08, rate, 6);
    // CFG-PRT : UART1, 8N1, vitesse cible, entrées UBX+NMEA, sortie NMEA seule. En dernier : la réponse
    // arrive déjà à la nouvelle vitesse.
    if (baud_ != target_) {
      uint32_t br = target_;
      const uint8_t prt[20] = {1, 0, 0, 0, 0xD0, 0x08, 0, 0,
                               (uint8_t)br, (uint8_t)(br >> 8), (uint8_t)(br >> 16), (uint8_t)(br >> 24),
                               0x03, 0, 0x02, 0, 0, 0, 0, 0};
      ubx(0x06, 0x00, prt, 20);
      delay(60);
      open(target_);
    }
    // CFG-CFG : enregistre (port, trames, navigation) dans la mémoire sauvegardée et la flash si présentes
    const uint8_t save[13] = {0, 0, 0, 0, 0x1F, 0, 0, 0, 0, 0, 0, 0, 0x17};
    ubx(0x06, 0x09, save, 13);
    configured_ = true;
    (void)g;
    Serial.printf("[gps] u-blox configuré : %lu bauds, %d Hz\n", (unsigned long)target_, rateHz_);
  }
};
