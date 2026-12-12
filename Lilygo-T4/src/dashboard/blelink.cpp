// Liaison téléphone en Bluetooth LE pour la T4 : simple adaptateur vers common/src/blelink.h (partagé avec
// la CYD et l'ONX2432G028). Même interface que phonelink.cpp (Wi-Fi / SensorServer).
// Compilé seulement avec -DPHONE_LINK_BLE=1 (environnement dashboard-ble de platformio.ini).
#include "phonelink.h"

#ifdef PHONE_LINK_BLE
// Preferences : utilisée par common/settings.h ; PlatformIO ne la détecte que si un fichier du projet l'inclut
// (dans la variante Wi-Fi c'est phone/netconfig.cpp, exclu ici).
#include <Preferences.h>
#include "blelink.h"

bool phoneLinkGetSample(PhoneSample &out) { return bleLinkGetSample(out); }

void phoneLinkGetInfo(PhoneLinkInfo &out) {
  BleLinkInfo b;
  bleLinkGetInfo(b);
  out.bleAdvertising = b.advertising;
  out.bleConnected = b.connected;
  out.bleMtu = b.mtu;
  out.bleMsgs = b.msgs;
  strncpy(out.bleName, b.name, sizeof(out.bleName) - 1);
}

void phoneLinkDisconnect() { bleLinkDisconnect(); }

// Nom visible dans l'appli : BikeCopilot-T4-XXXX (XXXX = fin de l'adresse, pour distinguer plusieurs cartes)
void phoneLinkBegin() { bleLinkBegin("BikeCopilot-T4", BLE_BOARD_LILYGO_T4); }

#endif  // PHONE_LINK_BLE
