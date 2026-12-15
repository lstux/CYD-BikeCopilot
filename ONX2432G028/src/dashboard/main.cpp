// BikeCopilot - Open Nextion ONX2432G028 : ce qui est propre à la carte, puis le tableau de bord commun
// (common/src/touchdash.h, partagé avec la CYD).
// Matériel : ESP32-S3R8, écran ST7789 (SPI), tactile capacitif CST826 et expandeur PCF8574 en I2C,
// SD en SDMMC 1 bit, batterie sur IO4, GPS série optionnel sur UART1 (BN-220), téléphone en Bluetooth LE.
#include <Arduino.h>
#include <Wire.h>
#include <SD_MMC.h>
// Bibliothèques utilisées par le code commun (../common/src) : PlatformIO ne les détecte que si un fichier
// du projet les inclut.
#include <Preferences.h>
#include <FS.h>
#include <SPI.h>
#include <TinyGPSPlus.h>
#include <NimBLEDevice.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <ESPmDNS.h>
#include "config.h"

// --- Expandeur PCF8574 : une écriture = les 8 sorties (1 = haut faible / entrée, 0 = bas) ---
static uint8_t pcfState = 0xFF;

static void pcfWrite(uint8_t v) {
  pcfState = v;
  Wire.beginTransmission(PCF8574_ADDR);
  Wire.write(v);
  Wire.endTransmission();
}

static void pcfPin(int pin, bool high) { pcfWrite(high ? (pcfState | (1 << pin)) : (pcfState & ~(1 << pin))); }

static void boardBegin() {
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 400000);
  // Reset de l'écran (P6), CS de la SD (P7) et autres sorties laissés hauts
  pcfWrite(0xFF);
  pcfPin(PCF_LCD_RST, false);
  delay(20);
  pcfPin(PCF_LCD_RST, true);
  delay(120);
  analogReadResolution(12);
}

static bool boardSdBegin() {
  pcfPin(PCF_SD_CS, true);  // la SD est lue en SDMMC : CS (DAT3) reste haut
  SD_MMC.setPins(SD_CLK_PIN, SD_CMD_PIN, SD_D0_PIN);
  return SD_MMC.begin("/sdcard", true /* 1 bit */, false, SDMMC_FREQ_DEFAULT, 12 /* fichiers ouverts : 8 tuiles + trajet + préparation */);
}

// --- Tactile CST826 : registre 0x02 = nombre de doigts, puis X (12 bits) et Y (12 bits) ---
// Valeurs brutes dans le repère « portrait » de l'écran (0..239, 0..319) ; la calibration du tableau de bord
// (trois croix au premier démarrage, ou BOOT 4 s) trouve l'orientation.
static void boardTouchBegin() {}

static bool boardTouchRead(int &rx, int &ry) {
  Wire.beginTransmission(CST826_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)CST826_ADDR, 5) != 5) return false;
  uint8_t n = Wire.read(), xh = Wire.read(), xl = Wire.read(), yh = Wire.read(), yl = Wire.read();
  if (n == 0 || n > 2) return false;
  rx = ((xh & 0x0F) << 8) | xl;
  ry = ((yh & 0x0F) << 8) | yl;
  return rx < 400 && ry < 400;
}

// --- Batterie : tension lissée, pourcentage linéaire entre BATT_EMPTY_MV et BATT_FULL_MV ---
static int boardBatteryPercent() {
  static uint32_t filt = 0;
  uint32_t s = 0;
  for (int i = 0; i < 16; i++) s += analogReadMilliVolts(BATT_ADC_PIN);
  uint32_t mv = (s / 16) * (BATT_R_UPPER + BATT_R_LOWER) / BATT_R_LOWER;
  filt = filt == 0 ? mv : (filt * 3 + mv) / 4;
  if (filt < 2500) return -1;  // rien de branché sur la prise batterie
  if (filt <= BATT_EMPTY_MV) return 0;
  if (filt >= BATT_FULL_MV) return 100;
  return (int)((filt - BATT_EMPTY_MV) * 100 / (BATT_FULL_MV - BATT_EMPTY_MV));
}

#include "touchdash.h"
