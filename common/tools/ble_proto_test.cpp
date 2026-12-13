// Test hôte du décodeur BLE. Depuis la racine du dépôt :
//   g++ -std=c++17 -Wall -Wextra -I common/src common/tools/ble_proto_test.cpp -o /tmp/ble_proto_test && /tmp/ble_proto_test
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ble_proto.h"

static int fails = 0;
#define CHECK(c)                                              \
  do {                                                        \
    if (!(c)) {                                               \
      printf("ECHEC ligne %d : %s\n", __LINE__, #c);          \
      fails++;                                                \
    }                                                         \
  } while (0)
static bool near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) < eps; }

// Vecteurs de common/ble/PROTOCOL.md
static const uint8_t FULL[] = {0x01, 0x14, 0xf0, 0xec, 0x1e, 0x1d, 0xd0, 0xea, 0x66, 0x01, 0xea,
                               0x00, 0x53, 0x07, 0x23, 0x00, 0x06, 0x0c, 0x5b, 0x95, 0xd8, 0x6a};
static const uint8_t UNKNOWN[] = {0x01, 0x14, 0xf0, 0xec, 0x1e, 0x1d, 0xd0, 0xea, 0x66, 0x01, 0xff,
                                  0xff, 0xff, 0xff, 0x00, 0x80, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00};

int main() {
  // Message complet
  {
    Fix f;
    CHECK(bleHandleFeedWrite(FULL, sizeof FULL, f));
    CHECK(f.valid && f.seq == 1);
    CHECK(near(f.lat, 48.8566) && near(f.lon, 2.3522));
    CHECK(f.speedValid && near(f.kmh, 23.4, 1e-4));
    CHECK(f.courseValid && near(f.course, 187.5, 1e-4));
    CHECK(f.altValid && near(f.alt, 35));
    CHECK(f.hdopValid && near(f.hdop, 1.2, 1e-4));
    CHECK(f.sats == 12);
    CHECK(f.timeValid && f.dateValid);
    CHECK(f.year == 2026 && f.month == 10 && f.day == 21);
    CHECK(f.hour == 10 && f.minute == 35 && f.second == 7);
    CHECK(bleHandleFeedWrite(FULL, sizeof FULL, f) && f.seq == 2);  // seq s'incrémente
  }
  // Tout inconnu sauf la position
  {
    Fix f;
    CHECK(bleHandleFeedWrite(UNKNOWN, sizeof UNKNOWN, f));
    CHECK(near(f.lat, 48.8566) && near(f.lon, 2.3522));
    CHECK(!f.speedValid && !f.courseValid && !f.altValid && !f.hdopValid);
    CHECK(!f.timeValid && !f.dateValid && f.sats == 0);
  }
  // Ancienne appli : charge utile plus courte (lat+lon+vitesse seulement), octets en trop ignorés
  {
    Fix f;
    uint8_t shortMsg[2 + 10];
    memcpy(shortMsg, FULL, sizeof shortMsg);
    shortMsg[1] = 10;
    CHECK(bleHandleFeedWrite(shortMsg, sizeof shortMsg, f));
    CHECK(f.speedValid && near(f.kmh, 23.4, 1e-4) && !f.courseValid && !f.altValid && !f.timeValid);

    uint8_t longMsg[2 + 24] = {};
    memcpy(longMsg, FULL, sizeof FULL);
    longMsg[1] = 24;  // futurs champs ajoutés à la fin
    Fix g;
    CHECK(bleHandleFeedWrite(longMsg, sizeof longMsg, g) && g.sats == 12);
  }
  // Rejets
  {
    Fix f;
    CHECK(!bleHandleFeedWrite(FULL, 1, f));       // trop court
    CHECK(!bleHandleFeedWrite(FULL, 10, f));      // len annoncée (20) > reçu (8)
    const uint8_t unknownType[] = {0x7e, 0x02, 0xaa, 0xbb};
    CHECK(!bleHandleFeedWrite(unknownType, sizeof unknownType, f));
    const uint8_t tooFew[] = {0x01, 0x04, 1, 2, 3, 4};  // moins de lat+lon
    CHECK(!bleHandleFeedWrite(tooFew, sizeof tooFew, f));
    CHECK(!f.valid && f.seq == 0);
  }
  // Péremption (avec débordement du compteur millis)
  {
    Fix f;
    bleHandleFeedWrite(FULL, sizeof FULL, f);
    bleExpireFix(f, 1000 + 4999, 1000);
    CHECK(f.valid);
    bleExpireFix(f, 1000 + 5001, 1000);
    CHECK(!f.valid);
    Fix g;
    bleHandleFeedWrite(FULL, sizeof FULL, g);
    bleExpireFix(g, 100, 0xFFFFFF00u);  // wrap : 356 ms écoulées
    CHECK(g.valid);
  }
  // Dates : 1970-01-01, 2000-02-29, 2038-01-19 03:14:08 (au-delà de int32 signé)
  {
    uint16_t y; uint8_t m, d;
    bleCivilFromDays(0, y, m, d);
    CHECK(y == 1970 && m == 1 && d == 1);
    bleCivilFromDays(11016, y, m, d);  // 2000-02-29
    CHECK(y == 2000 && m == 2 && d == 29);
    bleCivilFromDays(2147483648u / 86400, y, m, d);
    CHECK(y == 2038 && m == 1 && d == 19);
  }
  // Décodage « brut » (BleGps)
  {
    BleGps g;
    CHECK(bleParseGpsFeed(FULL, sizeof FULL, g));
    CHECK(near(g.lat, 48.8566) && near(g.lon, 2.3522));
    CHECK(g.speedValid && near(g.kmh, 23.4, 1e-4) && g.courseValid && near(g.course, 187.5, 1e-4));
    CHECK(g.altValid && near(g.alt, 35) && g.accValid && near(g.accM, 6) && g.sats == 12);
    CHECK(g.utc == 1792578907u);
    CHECK(bleParseGpsFeed(UNKNOWN, sizeof UNKNOWN, g) && !g.speedValid && !g.altValid && !g.accValid && g.utc == 0);
    CHECK(!bleParseGpsFeed(FULL, 10, g));
    const uint8_t other[] = {0x02, 0x00};
    CHECK(!bleParseGpsFeed(other, sizeof other, g));
  }
  // Device Info
  {
    uint8_t buf[8];
    const uint8_t types[] = {BLE_MSG_GPS_FIX};
    const size_t n = bleBuildDeviceInfo(buf, BLE_BOARD_LILYGO_T4, types, 1);
    CHECK(n == 5 && buf[0] == 1 && buf[1] == BLE_PROTO_MINOR && buf[2] == 2 && buf[3] == 1 && buf[4] == 1);
  }
  // v1.1 : DEST (vecteur de PROTOCOL.md)
  {
    const uint8_t dest[] = {0x02, 0x13, 0xf0, 0xec, 0x1e, 0x1d, 0xd0, 0xea, 0x66, 0x01,
                            'T', 'o', 'u', 'r', ' ', 'E', 'i', 'f', 'f', 'e', 'l'};
    BleDest d;
    CHECK(bleParseDest(dest + 2, dest[1], d) && near(d.lat, 48.8566) && near(d.lon, 2.3522) && strcmp(d.name, "Tour Eiffel") == 0);
    CHECK(bleParseDest(dest + 2, 8, d) && d.name[0] == 0);  // sans nom
    CHECK(!bleParseDest(dest + 2, 7, d));
    // nom trop long : coupé sans casser un caractère accentué (é = 2 octets)
    uint8_t lng[8 + 40];
    memcpy(lng, dest + 2, 8);
    for (int i = 0; i < 40; i += 2) { lng[8 + i] = 0xC3; lng[9 + i] = 0xA9; }
    CHECK(bleParseDest(lng, sizeof lng, d) && strlen(d.name) == 32);
  }
  // PLACE
  {
    const uint8_t pl[] = {0x01, 0x03, 0xf0, 0xec, 0x1e, 0x1d, 0xd0, 0xea, 0x66, 0x01, 'B', 'o', 'u', 'l', 'o', 't'};
    BlePlace p;
    CHECK(bleParsePlace(pl, sizeof pl, p) && p.index == 1 && p.count == 3 && strcmp(p.dest.name, "Boulot") == 0);
    const uint8_t clr[] = {0x00, 0x00};
    CHECK(bleParsePlace(clr, 2, p) && p.count == 0);
    const uint8_t bad[] = {0x03, 0x03, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(!bleParsePlace(bad, sizeof bad, p));
  }
  // FILE_BEGIN / FILE_DATA / FILE_ACK / CRC-32
  {
    const uint8_t fb[] = {0x07, 0x01, 0x10, 0x27, 0x00, 0x00, 0x26, 0x39, 0xf4, 0xcb,
                          'L', 'o', 'i', 'r', 'e', ' ', 0xC3, 0xA0, ' ', 'v', 0xC3, 0xA9, 'l', 'o', '.', 'G', 'P', 'X'};
    BleFileBegin f;
    CHECK(bleParseFileBegin(fb, sizeof fb, f) && f.id == 7 && f.kind == BLE_FILE_ROUTE && f.size == 10000 && f.crc == 0xCBF43926u);
    CHECK(strcmp(f.name, "Loire___v_lo") == 0);
    const uint8_t fd[] = {0x07, 0x10, 0x00, 0x00, 0x00, 'a', 'b', 'c'};
    uint8_t id; uint32_t off; const uint8_t* data; size_t n;
    CHECK(bleParseFileData(fd, sizeof fd, id, off, data, n) && id == 7 && off == 16 && n == 3 && data[0] == 'a');
    uint8_t ack[4];
    CHECK(bleBuildFileAck(ack, 7, BLE_FILE_BAD_CRC) == 4 && ack[0] == 0x40 && ack[1] == 2 && ack[2] == 7 && ack[3] == 2);
    const uint8_t s[] = "123456789";
    CHECK(bleCrc32(0, s, 9) == 0xCBF43926u);
    CHECK(bleCrc32(bleCrc32(0, s, 4), s + 4, 5) == 0xCBF43926u);  // par morceaux
  }
  // WIFI
  {
    const uint8_t w[] = {0x04, 'M', 'a', 'i', 's', 's', 'e', 'c', 'r', 'e', 't'};
    BleWifi x;
    CHECK(bleParseWifi(w, sizeof w, x) && strcmp(x.ssid, "Mais") == 0 && strcmp(x.pass, "secret") == 0);
    const uint8_t open_[] = {0x03, 'B', 'o', 'x'};
    CHECK(bleParseWifi(open_, sizeof open_, x) && strcmp(x.ssid, "Box") == 0 && x.pass[0] == 0);
    const uint8_t bad[] = {0x05, 'a', 'b'};
    CHECK(!bleParseWifi(bad, sizeof bad, x));
    uint8_t ack[3];
    CHECK(bleBuildWifiAck(ack, 0) == 3 && ack[0] == 0x41 && ack[1] == 1 && ack[2] == 0);
  }
  // v1.2 : NOTIFY, CALL, CONTACT, CALL_ACTION (vecteurs de PROTOCOL.md)
  {
    // NOTIFY id 0x1234, message, « Messages », « Léa », « On se retrouve à 18h ? »
    const uint8_t nt[] = {0x34, 0x12, 0x01, 0x08, 'M', 'e', 's', 's', 'a', 'g', 'e', 's', 0x04, 'L', 0xC3, 0xA9, 'a',
                          'O', 'n', ' ', 's', 'e', ' ', 'r', 'e', 't', 'r', 'o', 'u', 'v', 'e', ' ', 0xC3, 0xA0, ' ', '1', '8', 'h', ' ', '?'};
    BleNotify n;
    CHECK(bleParseNotify(nt, sizeof nt, n) && n.id == 0x1234 && n.kind == BLE_NOTIF_MESSAGE);
    CHECK(strcmp(n.app, "Messages") == 0 && strcmp(n.title, "L\xC3\xA9" "a") == 0 && strcmp(n.text, "On se retrouve \xC3\xA0 18h ?") == 0);
    CHECK(!bleParseNotify(nt, 10, n));  // expéditeur tronqué
    const uint8_t call[] = {0x01, 'L', 0xC3, 0xA9, 'a'};
    BleCall c;
    CHECK(bleParseCall(call, sizeof call, c) && c.state == BLE_CALL_RINGING && strcmp(c.name, "L\xC3\xA9" "a") == 0);
    const uint8_t idle[] = {0x00};
    CHECK(bleParseCall(idle, 1, c) && c.state == BLE_CALL_IDLE && c.name[0] == 0);
    const uint8_t badc[] = {0x07};
    CHECK(!bleParseCall(badc, 1, c));
    const uint8_t ct[] = {0x00, 0x02, 0x05, 'M', 'a', 'm', 'a', 'n', '+', '3', '3', '6', '1', '2', '3', '4', '5', '6', '7', '8'};
    BleContact k;
    CHECK(bleParseContact(ct, sizeof ct, k) && k.index == 0 && k.count == 2 && strcmp(k.name, "Maman") == 0 && strcmp(k.number, "+33612345678") == 0);
    const uint8_t clr[] = {0x00, 0x00};
    CHECK(bleParseContact(clr, 2, k) && k.count == 0);
    uint8_t a[4];
    CHECK(bleBuildCallAction(a, BLE_ACT_DIAL, 1) == 4 && a[0] == 0x42 && a[1] == 2 && a[2] == 3 && a[3] == 1);
  }
  // v1.3 : NAV, NAV_ICON, PHONE_STATUS (vecteurs de PROTOCOL.md)
  {
    // NAV en cours, icône 0x0102, « 200 m », « Rue Haute », « 22:30 »
    const uint8_t nv[] = {0x01, 0x02, 0x01, 0x05, '2', '0', '0', ' ', 'm', 0x09, 'R', 'u', 'e', ' ', 'H', 'a', 'u', 't', 'e',
                          '2', '2', ':', '3', '0'};
    BleNav n;
    CHECK(bleParseNav(nv, sizeof nv, n) && n.active && n.iconId == 0x0102);
    CHECK(strcmp(n.dist, "200 m") == 0 && strcmp(n.instr, "Rue Haute") == 0 && strcmp(n.info, "22:30") == 0);
    const uint8_t stop[] = {0x00};
    CHECK(bleParseNav(stop, 1, n) && !n.active);
    CHECK(!bleParseNav(nv, 7, n));  // distance tronquée
    uint8_t ic[3 + BLE_NAV_ICON_BYTES] = {0x02, 0x01, 32};
    ic[3] = 0x80;  // point en haut à gauche
    uint8_t bits[BLE_NAV_ICON_BYTES];
    uint16_t id = 0;
    CHECK(bleParseNavIcon(ic, sizeof ic, id, bits) && id == 0x0102 && bits[0] == 0x80);
    CHECK(!bleParseNavIcon(ic, sizeof ic - 1, id, bits));
    const uint8_t ps[] = {54, 1};
    BlePhoneStatus st;
    CHECK(bleParsePhoneStatus(ps, 2, st) && st.battery == 54 && st.charging);
    const uint8_t bad[] = {150, 0};
    CHECK(!bleParsePhoneStatus(bad, 2, st));
  }
  // v1.4 : MEDIA, MEDIA_ACTION (vecteurs de PROTOCOL.md)
  {
    // lecture, « Spotify », « Hey Jude », « The Beatles »
    const uint8_t md[] = {0x02, 0x07, 'S', 'p', 'o', 't', 'i', 'f', 'y', 0x08, 'H', 'e', 'y', ' ', 'J', 'u', 'd', 'e',
                          'T', 'h', 'e', ' ', 'B', 'e', 'a', 't', 'l', 'e', 's'};
    BleMedia m;
    CHECK(bleParseMedia(md, sizeof md, m) && m.state == BLE_MEDIA_PLAYING && strcmp(m.app, "Spotify") == 0);
    CHECK(strcmp(m.title, "Hey Jude") == 0 && strcmp(m.artist, "The Beatles") == 0);
    const uint8_t none[] = {0x00};
    CHECK(bleParseMedia(none, 1, m) && m.state == BLE_MEDIA_NONE);
    const uint8_t bad[] = {0x05};
    CHECK(!bleParseMedia(bad, 1, m));
    uint8_t a[3];
    CHECK(bleBuildMediaAction(a, BLE_MEDIA_NEXT) == 3 && a[0] == 0x43 && a[1] == 1 && a[2] == 2);
  }
  // v1.5 : WEATHER, WEATHER_REQ (vecteurs de PROTOCOL.md)
  {
    // ici, -2,5 °C, code 61 (pluie), vent 18 km/h, rafales 32, venant de 225°, pluie 80 %, dans 1 h
    const uint8_t wxm[] = {0x00, 0xe7, 0xff, 61, 18, 32, 0xe1, 0x00, 80, 1, 0};
    BleWeather w;
    CHECK(bleParseWeather(wxm, sizeof wxm, w) && w.where == BLE_WX_HERE && fabsf(w.tempC + 2.5f) < 0.01f);
    CHECK(w.code == 61 && w.windKmh == 18 && w.gustKmh == 32 && w.windFrom == 225 && w.rainProb == 80 && w.rainInH == 1);
    CHECK(strcmp(bleWeatherLabel(w.code), "pluie") == 0);
    CHECK(!bleParseWeather(wxm, 10, w));
    uint8_t r[10];
    CHECK(bleBuildWeatherReq(r, 48.8566, 2.3522) == 10 && r[0] == 0x44 && r[1] == 8);
    CHECK(r[2] == 0xf0 && r[3] == 0xec && r[4] == 0x1e && r[5] == 0x1d && r[6] == 0xd0 && r[7] == 0xea && r[8] == 0x66 && r[9] == 0x01);
  }
  printf(fails ? "%d échec(s)\n" : "OK\n", fails);
  return fails ? 1 : 0;
}
