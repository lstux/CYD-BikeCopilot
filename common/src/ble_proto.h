// Protocole BLE BikeCopilot v1 (voir common/ble/PROTOCOL.md) : constantes et décodage côté carte.
// Sans dépendance matérielle : la pile BLE de la carte (NimBLE, Bluedroid…) appelle bleHandleFeedWrite()
// avec les octets reçus dans la caractéristique Feed, et lit la Fix obtenue.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#include "fix.h"

// ---- UUID (famille 0a2b00NN-ec15-422d-8e42-7dfd3f9bff50) ----
#define BLE_UUID_SERVICE "0a2b0001-ec15-422d-8e42-7dfd3f9bff50"
#define BLE_UUID_INFO "0a2b0002-ec15-422d-8e42-7dfd3f9bff50"   // Read
#define BLE_UUID_FEED "0a2b0003-ec15-422d-8e42-7dfd3f9bff50"   // Write (avec ou sans réponse)
#define BLE_UUID_EVENT "0a2b0004-ec15-422d-8e42-7dfd3f9bff50"  // Notify : messages de la carte (FILE_ACK…)

#define BLE_PROTO_MAJOR 1
#define BLE_PROTO_MINOR 5  // 1.1 : DEST, PLACE, FILE_*, WIFI ; 1.2 : NOTIFY, CALL, CONTACT, CALL_ACTION ;
                           // 1.3 : NAV, NAV_ICON, PHONE_STATUS ; 1.4 : MEDIA, MEDIA_ACTION ;
                           // 1.5 : WEATHER, WEATHER_REQ
#define BLE_MIN_WRITE_LEN 22   // taille du plus gros message v1 (GPS_FIX) : la carte doit accepter au moins ça
#define BLE_FIX_TIMEOUT_MS 5000  // sans message depuis ce délai, la Fix n'est plus valide

enum BleMsgType : uint8_t {
  BLE_MSG_GPS_FIX = 0x01,
  BLE_MSG_DEST = 0x02,        // aller à un point (latitude, longitude, nom)
  // 0x03 TIME : prévu, pas encore défini
  BLE_MSG_PLACE = 0x04,       // un lieu de la liste du téléphone (index, nombre, latitude, longitude, nom)
  BLE_MSG_FILE_BEGIN = 0x05,  // début d'un fichier (trace GPX…) : numéro, nature, taille, CRC-32, nom
  BLE_MSG_FILE_DATA = 0x06,   // morceau du fichier : numéro, position, octets
  BLE_MSG_FILE_END = 0x07,    // fin du fichier : la carte vérifie et répond FILE_ACK
  BLE_MSG_WIFI = 0x08,        // réseau Wi-Fi à utiliser (mises à jour, transfert) : nom, mot de passe
  BLE_MSG_NOTIFY = 0x09,      // notification du téléphone : appli, expéditeur, texte
  BLE_MSG_CALL = 0x0A,        // état des appels : rien, sonnerie, en appel (+ nom)
  BLE_MSG_CONTACT = 0x0B,     // un contact favori (index, nombre, nom, numéro)
  BLE_MSG_NAV = 0x0C,         // guidage (Google Maps…) : état, icône, distance, consigne, arrivée
  BLE_MSG_NAV_ICON = 0x0D,    // flèche du guidage : 32 x 32 points, 1 bit par point
  BLE_MSG_PHONE_STATUS = 0x0E,  // état du téléphone : batterie, en charge
  BLE_MSG_MEDIA = 0x0F,       // musique : état (rien, pause, lecture), appli, titre, artiste
  BLE_MSG_WEATHER = 0x10,     // météo (ici ou à destination) : température, ciel, vent, pluie à venir
  BLE_EVT_FILE_ACK = 0x40,    // carte -> téléphone (Event) : numéro, résultat (BleFileStatus)
  BLE_EVT_WIFI_ACK = 0x41,    // carte -> téléphone (Event) : 0 = réseau enregistré
  BLE_EVT_CALL_ACTION = 0x42, // carte -> téléphone (Event) : décrocher, refuser / raccrocher, appeler un favori
  BLE_EVT_MEDIA_ACTION = 0x43,  // carte -> téléphone (Event) : lecture/pause, suivant, précédent
  BLE_EVT_WEATHER_REQ = 0x44,   // carte -> téléphone (Event) : météo demandée en un point (la destination)
  BLE_EVT_PAIR_REQUIRED = 0x45,  // carte -> téléphone (Event) : message ignoré, appairage obligatoire
};

enum BleFileKind : uint8_t { BLE_FILE_ROUTE = 1 };  // trace GPX à suivre, rangée dans /routes/

enum BleFileStatus : uint8_t {
  BLE_FILE_OK = 0,
  BLE_FILE_NO_STORAGE = 1,  // pas de carte SD
  BLE_FILE_BAD_CRC = 2,     // contenu différent de celui annoncé
  BLE_FILE_WRITE_ERR = 3,   // écriture impossible
  BLE_FILE_TOO_BIG = 4,     // plus gros que BLE_FILE_MAX
  BLE_FILE_BAD_SEQ = 5,     // morceau inattendu (numéro, position)
};
#define BLE_FILE_MAX (1024UL * 1024UL)  // 1 Mo : une trace GPX de plusieurs centaines de km
#define BLE_NAME_MAX 32                  // octets UTF-8 d'un nom de lieu ou de fichier

enum BleBoardKind : uint8_t {
  BLE_BOARD_UNKNOWN = 0,
  BLE_BOARD_CYD = 1,
  BLE_BOARD_LILYGO_T4 = 2,
  BLE_BOARD_WAVESHARE_C6 = 3,
  BLE_BOARD_ONX2432G028 = 4,
  BLE_BOARD_OTHER = 255,
};

// ---- Device Info (valeur à fournir en lecture) ----
// Écrit dans `out` (au moins 4 + nTypes octets) ; renvoie la taille.
inline size_t bleBuildDeviceInfo(uint8_t* out, BleBoardKind board, const uint8_t* types, uint8_t nTypes) {
  out[0] = BLE_PROTO_MAJOR;
  out[1] = BLE_PROTO_MINOR;
  out[2] = board;
  out[3] = nTypes;
  for (uint8_t i = 0; i < nTypes; i++) out[4 + i] = types[i];
  return 4 + nTypes;
}

// ---- Décodage (little-endian, indépendant du CPU) ----
inline uint16_t bleU16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint32_t bleU32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Jour civil (calendrier grégorien) depuis le nombre de jours depuis 1970-01-01 (algorithme de H. Hinnant).
inline void bleCivilFromDays(int32_t z, uint16_t& y, uint8_t& m, uint8_t& d) {
  z += 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const uint32_t doe = (uint32_t)(z - era * 146097);
  const uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int32_t yy = (int32_t)yoe + era * 400;
  const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const uint32_t mp = (5 * doy + 2) / 153;
  d = (uint8_t)(doy - (153 * mp + 2) / 5 + 1);
  m = (uint8_t)(mp < 10 ? mp + 3 : mp - 9);
  y = (uint16_t)(yy + (m <= 2));
}

// Position décodée, en unités « physiques », pour les cartes qui ont leur propre structure (ex. PhoneSample de la T4).
struct BleGps {
  double lat = 0, lon = 0;
  bool speedValid = false;
  float kmh = 0;
  bool courseValid = false;
  float course = 0;  // degrés, 0 = nord
  bool altValid = false;
  float alt = 0;  // mètres
  bool accValid = false;
  float accM = 0;  // précision horizontale, mètres
  uint8_t sats = 0;
  uint32_t utc = 0;  // secondes Unix UTC, 0 = inconnu
};

// Décode la charge utile d'un GPS_FIX (sans les 2 octets d'en-tête). Les champs absents (message plus court :
// ancienne appli) restent « inconnus ». Faux si lat/lon manquent.
inline bool bleParseGpsPayload(const uint8_t* p, size_t len, BleGps& g) {
  if (len < 8) return false;  // lat + lon obligatoires
  g = BleGps();
  g.lat = (int32_t)bleU32(p) / 1e7;
  g.lon = (int32_t)bleU32(p + 4) / 1e7;
  g.speedValid = len >= 10 && bleU16(p + 8) != 0xFFFF;
  g.kmh = g.speedValid ? bleU16(p + 8) / 10.0f : 0;
  g.courseValid = len >= 12 && bleU16(p + 10) != 0xFFFF;
  g.course = g.courseValid ? bleU16(p + 10) / 10.0f : 0;
  const int16_t alt = len >= 14 ? (int16_t)bleU16(p + 12) : (int16_t)-32768;
  g.altValid = alt != -32768;
  g.alt = g.altValid ? alt : 0;
  const uint8_t acc = len >= 15 ? p[14] : 255;
  g.accValid = acc != 255;
  g.accM = g.accValid ? (float)acc : 0;
  g.sats = len >= 16 ? p[15] : 0;
  g.utc = len >= 20 ? bleU32(p + 16) : 0;
  return true;
}

// Décode un message Feed complet (en-tête + charge utile) s'il s'agit d'un GPS_FIX valide.
// Les types inconnus et les messages tronqués sont ignorés (faux).
inline bool bleParseGpsFeed(const uint8_t* data, size_t len, BleGps& g) {
  if (len < 2 || data[0] != BLE_MSG_GPS_FIX) return false;
  const size_t plen = data[1];
  if (plen > len - 2) return false;  // annonce plus longue que ce qui est arrivé
  return bleParseGpsPayload(data + 2, plen, g);
}

// Décode un message GPS_FIX (charge utile seule, sans les 2 octets d'en-tête) dans `f`.
// `f.valid` et `f.seq` sont mis à jour.
inline bool bleDecodeGpsFix(const uint8_t* p, size_t len, Fix& f) {
  BleGps g;
  if (!bleParseGpsPayload(p, len, g)) return false;
  f.lat = g.lat;
  f.lon = g.lon;
  f.speedValid = g.speedValid;
  f.kmh = g.kmh;
  f.courseValid = g.courseValid;
  f.course = g.course;
  f.altValid = g.altValid;
  f.alt = g.alt;
  f.hdopValid = g.accValid;
  f.hdop = g.accValid ? g.accM / 5.0f : 99;  // approximation : précision ≈ HDOP × 5 m
  f.sats = g.sats;

  f.timeValid = f.dateValid = g.utc != 0;
  if (f.timeValid) {
    const uint32_t secs = g.utc % 86400;
    f.hour = (uint8_t)(secs / 3600);
    f.minute = (uint8_t)(secs % 3600 / 60);
    f.second = (uint8_t)(secs % 60);
    bleCivilFromDays((int32_t)(g.utc / 86400), f.year, f.month, f.day);
  } else {
    f.hour = f.minute = f.second = 0;
    f.year = 0;
    f.month = f.day = 0;
  }

  f.valid = true;
  f.seq++;
  return true;
}

// À appeler avec chaque écriture reçue dans Feed. Renvoie true si le message a mis la Fix à jour.
// Les types inconnus et les messages tronqués sont ignorés.
inline bool bleHandleFeedWrite(const uint8_t* data, size_t len, Fix& f) {
  if (len < 2) return false;
  const uint8_t type = data[0];
  const size_t plen = data[1];
  if (plen > len - 2) return false;  // annonce plus longue que ce qui est arrivé
  switch (type) {
    case BLE_MSG_GPS_FIX:
      return bleDecodeGpsFix(data + 2, plen, f);
    default:
      return false;
  }
}

// À appeler régulièrement (loop) : invalide la Fix si plus rien n'est arrivé depuis BLE_FIX_TIMEOUT_MS.
inline void bleExpireFix(Fix& f, uint32_t nowMs, uint32_t lastMsgMs) {
  if (f.valid && (uint32_t)(nowMs - lastMsgMs) > BLE_FIX_TIMEOUT_MS) f.valid = false;
}

// ================================================================== v1.1 : destinations, lieux, fichiers

// Copie un nom UTF-8 (pas forcément terminé par 0) en le coupant à max-1 octets sans couper un caractère.
inline void bleCopyName(char* out, size_t max, const uint8_t* p, size_t len) {
  if (len > max - 1) {
    len = max - 1;
    while (len > 0 && (p[len] & 0xC0) == 0x80) len--;  // pas au milieu d'un caractère multi-octets
  }
  size_t n = 0;
  for (size_t i = 0; i < len; i++) {
    uint8_t c = p[i];
    if (c == 0) break;
    out[n++] = (c < 0x20) ? ' ' : (char)c;  // pas de caractères de contrôle (retours à la ligne…)
  }
  out[n] = 0;
}

struct BleDest {
  double lat = 0, lon = 0;
  char name[BLE_NAME_MAX + 1] = "";
};

// DEST : lat (int32, degrés × 10⁷), lon, puis le nom (UTF-8, facultatif, jusqu'à la fin)
inline bool bleParseDest(const uint8_t* p, size_t len, BleDest& d) {
  if (len < 8) return false;
  d = BleDest();
  d.lat = (int32_t)bleU32(p) / 1e7;
  d.lon = (int32_t)bleU32(p + 4) / 1e7;
  if (d.lat < -90 || d.lat > 90 || d.lon < -180 || d.lon > 180) return false;
  bleCopyName(d.name, sizeof(d.name), p + 8, len - 8);
  return true;
}

struct BlePlace {
  uint8_t index = 0, count = 0;  // count = 0 : liste vide
  BleDest dest;
};

// PLACE : index (uint8), nombre (uint8), puis comme DEST. Le téléphone envoie tous les lieux, dans l'ordre ;
// la carte remplace sa liste à la réception du dernier (index = nombre - 1). Nombre 0 : liste vidée.
inline bool bleParsePlace(const uint8_t* p, size_t len, BlePlace& pl) {
  if (len < 2) return false;
  pl = BlePlace();
  pl.index = p[0];
  pl.count = p[1];
  if (pl.count == 0) return true;
  if (pl.index >= pl.count) return false;
  return bleParseDest(p + 2, len - 2, pl.dest);
}

// Nom de fichier sûr : lettres et chiffres ASCII, « - » et « _ » ; le reste devient « _ ». Jamais vide.
inline void bleSafeFileName(char* out, size_t max, const char* in) {
  size_t n = 0;
  for (const char* c = in; *c && n < max - 1; c++) {
    char ch = *c;
    bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
    if ((uint8_t)ch >= 0x80 && ((uint8_t)ch & 0xC0) == 0x80) continue;  // suite d'un caractère accentué : un seul « _ »
    out[n++] = ok ? ch : '_';
  }
  if (n == 0) out[n++] = 'x';
  out[n] = 0;
}

struct BleFileBegin {
  uint8_t id = 0, kind = 0;
  uint32_t size = 0, crc = 0;
  char name[BLE_NAME_MAX + 1] = "";  // nom de fichier sûr, sans extension
};

// FILE_BEGIN : id (uint8), nature (uint8, BleFileKind), taille (uint32), CRC-32 (uint32, celui de zlib), nom
inline bool bleParseFileBegin(const uint8_t* p, size_t len, BleFileBegin& f) {
  if (len < 10) return false;
  f = BleFileBegin();
  f.id = p[0];
  f.kind = p[1];
  f.size = bleU32(p + 2);
  f.crc = bleU32(p + 6);
  char raw[BLE_NAME_MAX + 1];
  bleCopyName(raw, sizeof(raw), p + 10, len - 10);
  // enlève une extension .gpx éventuelle avant de nettoyer le nom
  size_t rl = strlen(raw);
  if (rl > 4 && (raw[rl - 4] == '.') && (raw[rl - 3] | 0x20) == 'g' && (raw[rl - 2] | 0x20) == 'p' && (raw[rl - 1] | 0x20) == 'x')
    raw[rl - 4] = 0;
  bleSafeFileName(f.name, sizeof(f.name), raw);
  return true;
}

// FILE_DATA : id (uint8), position (uint32), octets jusqu'à la fin du message
inline bool bleParseFileData(const uint8_t* p, size_t len, uint8_t& id, uint32_t& offset, const uint8_t*& data, size_t& n) {
  if (len < 5) return false;
  id = p[0];
  offset = bleU32(p + 1);
  data = p + 5;
  n = len - 5;
  return true;
}

// FILE_ACK (Event) : 4 octets prêts à notifier
inline size_t bleBuildFileAck(uint8_t* out, uint8_t id, uint8_t status) {
  out[0] = BLE_EVT_FILE_ACK;
  out[1] = 2;
  out[2] = id;
  out[3] = status;
  return 4;
}

// CRC-32 (polynôme 0xEDB88320, celui de zlib et de java.util.zip.CRC32), par morceaux :
// crc = bleCrc32(0, a, na); crc = bleCrc32(crc, b, nb)…
inline uint32_t bleCrc32(uint32_t crc, const uint8_t* p, size_t n) {
  crc = ~crc;
  while (n--) {
    crc ^= *p++;
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

// WIFI : longueur du nom (uint8, 1..32), nom (octets), puis le mot de passe jusqu'à la fin (0..64 octets)
struct BleWifi {
  char ssid[33] = "";
  char pass[65] = "";
};

inline bool bleParseWifi(const uint8_t* p, size_t len, BleWifi& w) {
  if (len < 2) return false;
  const size_t sl = p[0];
  if (sl < 1 || sl > 32 || 1 + sl > len) return false;
  const size_t pl = len - 1 - sl;
  if (pl > 64) return false;
  w = BleWifi();
  memcpy(w.ssid, p + 1, sl);
  w.ssid[sl] = 0;
  memcpy(w.pass, p + 1 + sl, pl);
  w.pass[pl] = 0;
  return true;
}

inline size_t bleBuildWifiAck(uint8_t* out, uint8_t status) {
  out[0] = BLE_EVT_WIFI_ACK;
  out[1] = 1;
  out[2] = status;
  return 3;
}

// ================================================================== v1.2 : notifications, appels, favoris

enum BleNotifyKind : uint8_t { BLE_NOTIF_MESSAGE = 1, BLE_NOTIF_OTHER = 2, BLE_NOTIF_MISSED_CALL = 3 };
enum BleCallState : uint8_t { BLE_CALL_IDLE = 0, BLE_CALL_RINGING = 1, BLE_CALL_ACTIVE = 2 };
enum BleCallAction : uint8_t { BLE_ACT_ANSWER = 1, BLE_ACT_REJECT = 2, BLE_ACT_DIAL = 3 };  // REJECT : refuser ou raccrocher

// Champ « longueur (uint8) + octets » ; avance pos. Faux si le message est trop court.
inline bool bleTakeField(const uint8_t* p, size_t len, size_t& pos, char* out, size_t max) {
  if (pos >= len) return false;
  size_t n = p[pos++];
  if (pos + n > len) return false;
  bleCopyName(out, max, p + pos, n);
  pos += n;
  return true;
}

struct BleNotify {
  uint16_t id = 0;
  uint8_t kind = BLE_NOTIF_OTHER;
  char app[21] = "";     // nom de l'appli (WhatsApp, Messages…)
  char title[33] = "";   // expéditeur
  char text[121] = "";   // début du texte
};

// NOTIFY : id (uint16), nature (uint8), appli (longueur + octets), expéditeur (longueur + octets), texte (jusqu'à la fin)
inline bool bleParseNotify(const uint8_t* p, size_t len, BleNotify& n) {
  if (len < 5) return false;
  n = BleNotify();
  n.id = bleU16(p);
  n.kind = p[2];
  size_t pos = 3;
  if (!bleTakeField(p, len, pos, n.app, sizeof(n.app))) return false;
  if (!bleTakeField(p, len, pos, n.title, sizeof(n.title))) return false;
  bleCopyName(n.text, sizeof(n.text), p + pos, len - pos);
  return true;
}

struct BleCall {
  uint8_t state = BLE_CALL_IDLE;
  char name[33] = "";  // nom ou numéro de l'interlocuteur (vide : inconnu)
};

// CALL : état (uint8, BleCallState), puis le nom jusqu'à la fin
inline bool bleParseCall(const uint8_t* p, size_t len, BleCall& c) {
  if (len < 1 || p[0] > BLE_CALL_ACTIVE) return false;
  c = BleCall();
  c.state = p[0];
  bleCopyName(c.name, sizeof(c.name), p + 1, len - 1);
  return true;
}

struct BleContact {
  uint8_t index = 0, count = 0;  // count = 0 : liste vide
  char name[25] = "";
  char number[21] = "";
};

// CONTACT : index (uint8), nombre (uint8), nom (longueur + octets), numéro (jusqu'à la fin). Comme PLACE :
// liste remplacée à la réception du dernier (index = nombre - 1) ; nombre 0 : liste vide.
inline bool bleParseContact(const uint8_t* p, size_t len, BleContact& c) {
  if (len < 2) return false;
  c = BleContact();
  c.index = p[0];
  c.count = p[1];
  if (c.count == 0) return true;
  if (c.index >= c.count) return false;
  size_t pos = 2;
  if (!bleTakeField(p, len, pos, c.name, sizeof(c.name))) return false;
  bleCopyName(c.number, sizeof(c.number), p + pos, len - pos);
  return c.number[0] != 0;
}

// CALL_ACTION (Event) : 4 octets prêts à notifier ; index : contact favori pour BLE_ACT_DIAL
inline size_t bleBuildCallAction(uint8_t* out, uint8_t action, uint8_t index = 0) {
  out[0] = BLE_EVT_CALL_ACTION;
  out[1] = 2;
  out[2] = action;
  out[3] = index;
  return 4;
}

// --- v1.3 : guidage et état du téléphone ----------------------------------------------------------------------

// NAV : état (0 fin, 1 en cours), n° d'icône (uint16), distance (longueur + octets, 12 au plus),
// consigne (longueur + octets, 64 au plus), puis ligne d'arrivée (jusqu'à la fin, 40 au plus).
struct BleNav {
  uint8_t active = 0;
  uint16_t iconId = 0;  // 0 : pas d'icône
  char dist[13] = "";   // « 200 m », « 1,2 km »
  char instr[65] = "";  // « Rue de Rivoli », « Tournez à droite »
  char info[41] = "";   // « 22:30 · 12 min » (texte du téléphone, tel quel)
};

inline bool bleParseNav(const uint8_t* p, size_t len, BleNav& n) {
  if (len < 1) return false;
  n = BleNav();
  n.active = p[0] ? 1 : 0;
  if (!n.active) return true;
  if (len < 5) return false;
  n.iconId = bleU16(p + 1);
  size_t pos = 3;
  if (!bleTakeField(p, len, pos, n.dist, sizeof(n.dist))) return false;
  if (!bleTakeField(p, len, pos, n.instr, sizeof(n.instr))) return false;
  bleCopyName(n.info, sizeof(n.info), p + pos, len - pos);
  return true;
}

#define BLE_NAV_ICON 32  // côté de l'icône, en points
#define BLE_NAV_ICON_BYTES (BLE_NAV_ICON * BLE_NAV_ICON / 8)

// NAV_ICON : n° d'icône (uint16, non nul), côté (32), puis 128 octets : lignes de haut en bas, 4 octets par ligne,
// bit de poids fort = point de gauche ; 1 = point allumé.
inline bool bleParseNavIcon(const uint8_t* p, size_t len, uint16_t& id, uint8_t* bits) {
  if (len != 3 + BLE_NAV_ICON_BYTES || p[2] != BLE_NAV_ICON) return false;
  id = bleU16(p);
  if (id == 0) return false;
  memcpy(bits, p + 3, BLE_NAV_ICON_BYTES);
  return true;
}

// PHONE_STATUS : batterie (0 … 100, 255 inconnue), drapeaux (bit 0 : en charge).
struct BlePhoneStatus {
  uint8_t battery = 255;
  bool charging = false;
};

inline bool bleParsePhoneStatus(const uint8_t* p, size_t len, BlePhoneStatus& s) {
  if (len < 2 || (p[0] > 100 && p[0] != 255)) return false;
  s.battery = p[0];
  s.charging = p[1] & 1;
  return true;
}

// --- v1.4 : musique -----------------------------------------------------------------------------------------

enum BleMediaState : uint8_t { BLE_MEDIA_NONE = 0, BLE_MEDIA_PAUSED = 1, BLE_MEDIA_PLAYING = 2 };
enum BleMediaAction : uint8_t { BLE_MEDIA_PLAYPAUSE = 1, BLE_MEDIA_NEXT = 2, BLE_MEDIA_PREV = 3 };

// MEDIA : état, appli (longueur + octets, 20 au plus), titre (longueur + octets, 48 au plus), artiste (jusqu'à la fin, 40)
struct BleMedia {
  uint8_t state = BLE_MEDIA_NONE;
  char app[21] = "";
  char title[49] = "";
  char artist[41] = "";
};

inline bool bleParseMedia(const uint8_t* p, size_t len, BleMedia& m) {
  if (len < 1 || p[0] > BLE_MEDIA_PLAYING) return false;
  m = BleMedia();
  m.state = p[0];
  if (m.state == BLE_MEDIA_NONE) return true;
  size_t pos = 1;
  if (!bleTakeField(p, len, pos, m.app, sizeof(m.app))) return false;
  if (!bleTakeField(p, len, pos, m.title, sizeof(m.title))) return false;
  bleCopyName(m.artist, sizeof(m.artist), p + pos, len - pos);
  return true;
}

// MEDIA_ACTION (Event) : 3 octets prêts à notifier
inline size_t bleBuildMediaAction(uint8_t* out, uint8_t action) {
  out[0] = BLE_EVT_MEDIA_ACTION;
  out[1] = 1;
  out[2] = action;
  return 3;
}

// --- v1.5 : météo -------------------------------------------------------------------------------------------

enum BleWeatherWhere : uint8_t { BLE_WX_HERE = 0, BLE_WX_DEST = 1 };

// WEATHER (11 octets) : lieu (0 ici, 1 destination), température (int16, 0,1 °C), code météo OMM (uint8),
// vent moyen (km/h), rafales (km/h), direction d'où vient le vent (uint16, °), probabilité de pluie max sur 3 h (%,
// 255 inconnue), pluie dans (heures : 0 maintenant, 1… ; 255 pas de pluie dans les 6 h).
struct BleWeather {
  uint8_t where = BLE_WX_HERE;
  float tempC = 0;
  uint8_t code = 0;
  uint8_t windKmh = 0, gustKmh = 0;
  uint16_t windFrom = 0;
  uint8_t rainProb = 255, rainInH = 255;
};

inline bool bleParseWeather(const uint8_t* p, size_t len, BleWeather& w) {
  if (len < 11 || p[0] > BLE_WX_DEST) return false;
  w.where = p[0];
  w.tempC = (int16_t)bleU16(p + 1) / 10.0f;
  w.code = p[3];
  w.windKmh = p[4];
  w.gustKmh = p[5];
  w.windFrom = bleU16(p + 6) % 360;
  w.rainProb = p[8];
  w.rainInH = p[9];
  // p[10] : réservé (0)
  return true;
}

// WEATHER_REQ (Event) : latitude, longitude (int32, 1e-7 °) ; 10 octets prêts à notifier
inline size_t bleBuildWeatherReq(uint8_t* out, double lat, double lon) {
  int32_t a = (int32_t)lround(lat * 1e7), b = (int32_t)lround(lon * 1e7);
  out[0] = BLE_EVT_WEATHER_REQ;
  out[1] = 8;
  for (int i = 0; i < 4; i++) {
    out[2 + i] = (uint8_t)(a >> (8 * i));
    out[6 + i] = (uint8_t)(b >> (8 * i));
  }
  return 10;
}

// Libellé court (français) d'un code météo OMM
inline const char* bleWeatherLabel(uint8_t c) {
  if (c == 0) return "clair";
  if (c <= 2) return "éclaircies";
  if (c == 3) return "couvert";
  if (c == 45 || c == 48) return "brouillard";
  if (c >= 51 && c <= 57) return "bruine";
  if (c >= 61 && c <= 67) return "pluie";
  if (c >= 71 && c <= 77) return "neige";
  if (c >= 80 && c <= 82) return "averses";
  if (c == 85 || c == 86) return "averses neige";
  if (c >= 95) return "orage";
  return "?";
}

// --- sécurité ---------------------------------------------------------------------------------------------
// WIFI_ACK : 0 réseau enregistré, 2 refusé (liaison non chiffrée : appairer le téléphone d'abord)
#define BLE_WIFI_ACK_OK 0
#define BLE_WIFI_ACK_NEED_PAIRING 2

inline size_t bleBuildPairRequired(uint8_t* out) {
  out[0] = BLE_EVT_PAIR_REQUIRED;
  out[1] = 0;
  return 2;
}

