// Lecture brute du tactile résistif XPT2046 de la CYD, en SPI logiciel (les deux bus matériels sont pris :
// HSPI par l'écran, VSPI par la carte SD). Les gestes et la calibration sont dans common/src/touch.h.
#pragma once
#include <Arduino.h>
#include "config.h"

namespace xpt {

static void begin() {
  pinMode(TOUCH_CS_PIN, OUTPUT);
  digitalWrite(TOUCH_CS_PIN, HIGH);
  pinMode(TOUCH_CLK_PIN, OUTPUT);
  digitalWrite(TOUCH_CLK_PIN, LOW);
  pinMode(TOUCH_MOSI_PIN, OUTPUT);
  pinMode(TOUCH_MISO_PIN, INPUT);
  pinMode(TOUCH_IRQ_PIN, INPUT);
}

// Une conversion : commande 8 bits puis lecture de 16 bits (bit nul + 12 bits + 3 bits)
static int xfer(uint8_t cmd) {
  digitalWrite(TOUCH_CS_PIN, LOW);
  for (int i = 7; i >= 0; i--) {
    digitalWrite(TOUCH_MOSI_PIN, (cmd >> i) & 1);
    digitalWrite(TOUCH_CLK_PIN, HIGH);
    delayMicroseconds(1);
    digitalWrite(TOUCH_CLK_PIN, LOW);
    delayMicroseconds(1);
  }
  uint16_t v = 0;
  for (int i = 0; i < 16; i++) {
    digitalWrite(TOUCH_CLK_PIN, HIGH);
    delayMicroseconds(1);
    v = (v << 1) | (digitalRead(TOUCH_MISO_PIN) ? 1 : 0);
    digitalWrite(TOUCH_CLK_PIN, LOW);
    delayMicroseconds(1);
  }
  digitalWrite(TOUCH_CS_PIN, HIGH);
  return (v >> 3) & 0xFFF;
}

static int median5(int *v) {
  for (int i = 1; i < 5; i++)
    for (int j = i; j > 0 && v[j] < v[j - 1]; j--) {
      int t = v[j];
      v[j] = v[j - 1];
      v[j - 1] = t;
    }
  return v[2];
}

// Valeurs brutes (médiane de 5 mesures). false si pas d'appui.
static bool read(int &rx, int &ry) {
  if (digitalRead(TOUCH_IRQ_PIN) != LOW) return false;
  int xs[5], ys[5];
  xfer(0xD0);  // mesure à blanc
  for (int i = 0; i < 5; i++) {
    xs[i] = xfer(0xD0);
    ys[i] = xfer(0x90);
  }
  xfer(0x80);  // remet le contrôleur en veille, IRQ réactivée
  if (digitalRead(TOUCH_IRQ_PIN) != LOW) return false;
  rx = median5(xs);
  ry = median5(ys);
  return rx > 50 && rx < 4050 && ry > 50 && ry < 4050;
}

}  // namespace xpt
