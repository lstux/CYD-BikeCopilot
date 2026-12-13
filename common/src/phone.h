// Téléphone vu par la carte (protocole v1.2) : dernières notifications, état des appels, contacts favoris.
// Données seulement (l'affichage est dans phoneui.h). Les favoris sont gardés en mémoire interne.
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "ble_proto.h"

#define PHONE_NOTIFS 10
#define PHONE_CONTACTS 8

namespace phone {

struct Notif {
  uint8_t kind = 0;
  char app[21] = "";
  char title[33] = "";
  char text[121] = "";
  uint32_t at = 0;  // millis() à la réception
};

struct Contact {
  char name[25] = "";
  char number[21] = "";
};

// --- notifications (les plus récentes d'abord) ---
static Notif notifs[PHONE_NOTIFS];
static int notifN = 0;
static int unread = 0;

static const Notif &addNotif(const BleNotify &n, uint32_t now) {
  if (notifN < PHONE_NOTIFS) notifN++;
  for (int i = notifN - 1; i > 0; i--) notifs[i] = notifs[i - 1];
  Notif &x = notifs[0];
  x.kind = n.kind;
  snprintf(x.app, sizeof(x.app), "%s", n.app);
  snprintf(x.title, sizeof(x.title), "%s", n.title);
  snprintf(x.text, sizeof(x.text), "%s", n.text);
  x.at = now;
  if (unread < 99) unread++;
  return x;
}

// --- appel en cours ---
static uint8_t callState = BLE_CALL_IDLE;
static char callName[33] = "";
static uint32_t callSince = 0;

static void setCall(const BleCall &c, uint32_t now) {
  if (c.state != callState) callSince = now;
  callState = c.state;
  if (c.name[0] || c.state == BLE_CALL_IDLE) snprintf(callName, sizeof(callName), "%s", c.name);
}

// --- favoris ---
static Contact contacts[PHONE_CONTACTS];
static int contactN = 0;
static Contact staging[PHONE_CONTACTS];
static int stagingCount = -1;

static void loadContacts() {
  Preferences p;
  p.begin("contacts", true);
  contactN = p.getUChar("n", 0);
  if (contactN > PHONE_CONTACTS) contactN = 0;
  if (contactN && p.getBytes("list", contacts, sizeof(Contact) * contactN) != sizeof(Contact) * contactN) contactN = 0;
  p.end();
}

static void saveContacts() {
  Preferences p;
  p.begin("contacts", false);
  p.putUChar("n", (uint8_t)contactN);
  if (contactN) p.putBytes("list", contacts, sizeof(Contact) * contactN);
  else p.remove("list");
  p.end();
}

// Un message CONTACT ; true quand la liste vient d'être remplacée
static bool receiveContact(const BleContact &c) {
  if (c.count == 0) {
    contactN = 0;
    saveContacts();
    return true;
  }
  int count = c.count > PHONE_CONTACTS ? PHONE_CONTACTS : c.count;
  if (c.index == 0) stagingCount = count;
  if (stagingCount != count || c.index >= count) return false;
  snprintf(staging[c.index].name, sizeof(staging[c.index].name), "%s", c.name[0] ? c.name : c.number);
  snprintf(staging[c.index].number, sizeof(staging[c.index].number), "%s", c.number);
  if (c.index != count - 1) return false;
  memcpy(contacts, staging, sizeof(Contact) * count);
  contactN = count;
  stagingCount = -1;
  saveContacts();
  return true;
}

// --- guidage (v1.3) ---
static bool navActive = false;
static BleNav nav;
static uint16_t iconId = 0;               // icône reçue (NAV_ICON)
static uint8_t iconBits[BLE_NAV_ICON_BYTES];
static uint32_t navAt = 0;                // millis() du dernier NAV (le guidage s'arrête seul sans nouvelles)

static bool haveIcon() { return navActive && nav.iconId != 0 && nav.iconId == iconId; }

// --- musique (v1.4) ---
static BleMedia media;

// --- météo (v1.5) : ici et à destination ---
static BleWeather wx[2];
static uint32_t wxAt[2] = {0, 0};  // millis() de réception, 0 = jamais
static bool wxFresh(int i, uint32_t now) { return wxAt[i] && now - wxAt[i] < 90UL * 60 * 1000; }

// --- état du téléphone ---
static int battery = -1;  // %, -1 inconnu
static bool charging = false;

}  // namespace phone
