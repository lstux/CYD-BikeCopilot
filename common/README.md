# common — code partagé entre les cartes

Code C++ (en-têtes) sans dépendance matérielle directe, utilisé par toutes les variantes (CYD, ONX2432G028, T4…).
Chaque projet PlatformIO l'ajoute à son chemin d'inclusion (`-I$PROJECT_DIR/../common/src`).

## `src/`
| Fichier | Rôle |
|---|---|
| `gfx.h`, `fonts_data.h` | couche de dessin anticrénelé au-dessus de TFT_eSPI, polices Inter en bitmaps |
| `theme.h` | couleurs |
| `hud.h`, `page_gauge.h`, `page_compass.h`, `page_map.h`, `page_trips.h` | pages : dessin pur à partir de données |
| `fix.h` | struct `Fix` : position, vitesse, cap, altitude, satellites, heure… indépendante de la source |
| `ble_proto.h` | protocole BLE avec l'appli [BLE-Companion](../BLE-Companion/README.md) : UUID, décodage du message GPS → `Fix` (spécification : [`ble/PROTOCOL.md`](ble/PROTOCOL.md)) |
| `geo.h` | projection Web Mercator, distance et cap entre deux points |
| `touchdash.h` | **tableau de bord tactile complet** (pages, gestes, boucle), commun à la CYD et à l'ONX2432G028 : le `main.cpp` de la carte définit ses fonctions `board…()` puis l'inclut (voir l'en-tête du fichier) |
| `touch.h` | gestes et étalonnage du tactile ; la lecture brute vient de la carte (`touch_xpt2046.h`, CST826…) |
| `settingspage.h`, `histtouch.h`, `ui.h` | page Réglages, tactile de la page Trajets, anciennes primitives de dessin |
| `gpsport.h` | GPS série optionnel : détection de la vitesse, configuration d'un u-blox (BN-220…) au démarrage |
| `gpsfix.h` | TinyGPSPlus → `Fix` |
| `phonefix.h`, `blesample.h`, `blelink.h` | position du téléphone → `Fix` ; liaison Bluetooth LE avec BLE-Companion (NimBLE) |
| `possrc.h` | choix de la source de position : Auto (GPS de la carte, téléphone en secours), GPS ou téléphone |
| `compass.h`, `maptheme.h` | boussole QMC5883L/P en I2C (optionnelle) ; thème de la carte (photorésistance optionnelle) |
| `syspage.h`, `wifinet.h`, `fwupdate.h`, `rootcas.h` | page Système (cartes avec `BOARD_HAS_OTA`) : Wi-Fi à la demande avec portail et QR code, mise à jour depuis le site avec retour arrière |
| `sdfs.h` | système de fichiers de la SD : `SD` (SPI) par défaut, `SD_MMC` avec `-DSDFS_MMC=1` |
| `tiles.h` | cache de tuiles `.raw` sur SD (`<dossier>/<z>/<x>/<y>.raw`) |
| `tileprep.h`, `tilecolor.h` | mode Préparation, sans matériel : tuiles visibles, file de téléchargement, adresse des tuiles (`/tiles.url`, serveurs OSM refusés) ; recoloration d'une tuile aux couleurs OSM vers les thèmes de `make_tiles.py`, ligne par ligne |
| `tiledl.h`, `prepmode.h` | mode Préparation sur la carte (`BOARD_HAS_OTA`) : tâche de téléchargement HTTP(S) → SD → PNGdec → `.raw` ; bouton Préparer / Terminer, Wi-Fi, lien avec la carte |
| `track.h` | trace GPX/CSV sur SD |
| `trips.h`, `tripdata.h` | enregistrement et statistiques des sorties |
| `settings.h` | réglages mémorisés en flash (`Preferences`) ; lit `TZ_OFFSET_H` et `GAUGE_MIN_MAX` dans le `config.h` de la carte |
| `mappage.h` | page carte : tuiles, trace, position, guidage, zoom/déplacement (`mapSetZoom`, `mapZoomStep`, `mapDrag`, `mapRecenter`…) |
| `histpage.h` | page Trajets : liste, détail, courbes, actions (`histOpen`, `histBack`, `histScroll`, `histAskDelete`, `histAnswerDelete`, `histSetDestFromTrip`) |

## Pages « à inclure »
`mappage.h` et `histpage.h` sont inclus par le `main.cpp` de la carte, qui doit avoir défini avant :
`tft`, `spr`, `fix`, `cfg`, `trip`, `compass` (si présente), `sdOk` (SD montée), `mapLight`, `destLat/destLon`,
`currentKmh()`, `pollGps()`, `chooseDest()`, `scr()`. Elles ne lisent aucune entrée : le tactile ou les boutons
appellent leurs fonctions d'action (voir `histtouch.h` pour un exemple).

## Tests sur PC
- `test/run.sh` : choix de la source de position (`possrc.h`), file du mode Préparation (`tileprep.h`), recoloration sur la carte comparée à `make_tiles.py` (`tilecolor.h`, si Pillow et numpy sont installés).

## `tools/`
- `make_fonts.py` : régénère `src/fonts_data.h` (`python3 common/tools/make_fonts.py`).
- `ble_proto_test.cpp` : test sur PC du décodeur BLE (`g++ -std=c++17 -I common/src common/tools/ble_proto_test.cpp -o /tmp/ble_proto_test && /tmp/ble_proto_test`).

## Hors de `common/` (propre à chaque carte)
Broches et réglages (`config.h`), et dans `main.cpp` : écran (reset), carte SD, lecture brute du tactile, batterie.
- CYD : `CYD/src/dashboard/main.cpp` + `touch_xpt2046.h`
- ONX2432G028 : `ONX2432G028/src/dashboard/main.cpp` (PCF8574, CST826, SD_MMC)
- T4 : son propre `main.cpp` (3 boutons, pas de tactile), qui réutilise pages, carte, `phonefix.h` et `blelink.h`.
