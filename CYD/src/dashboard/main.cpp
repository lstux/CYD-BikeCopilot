// BikeCopilot - CYD (ESP32-2432S028) : ce qui est propre à la carte, puis le tableau de bord commun
// (common/src/touchdash.h, partagé avec l'ONX2432G028).
// Matériel : écran ILI9341 (HSPI), tactile résistif XPT2046 (SPI logiciel), SD (VSPI), photorésistance,
// GPS série sur IO35 (optionnel), boussole QMC5883 en I2C (optionnelle), téléphone en Bluetooth LE.
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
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
#include "touch_xpt2046.h"

static SPIClass sdSPI(VSPI);  // l'écran est sur HSPI (USE_HSPI_PORT dans platformio.ini)

static void boardBegin() {
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(100000);
}

static bool boardSdBegin() {
  sdSPI.begin(SD_SCK_PIN, SD_MISO_PIN, SD_MOSI_PIN, SD_CS_PIN);
  return SD.begin(SD_CS_PIN, sdSPI, 20000000, "/sd", 12);  // 8 tuiles ouvertes + trajet + préparation
}

static void boardTouchBegin() { xpt::begin(); }
static bool boardTouchRead(int &rx, int &ry) { return xpt::read(rx, ry); }
static int boardBatteryPercent() { return -1; }  // pas de mesure de batterie sur la CYD

#include "touchdash.h"
