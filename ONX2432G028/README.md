# BikeCopilot — Open Nextion ONX2432G028

Compteur / tableau de bord de vélo sur l'**ONX2432G028** d'ITEAD (Open Nextion, gamme Genius) : ESP32-S3, écran tactile capacitif 2,8″, SD, batterie.
Même interface que la [CYD](../CYD/README.md) : le tableau de bord est commun (`common/src/touchdash.h`), seul le matériel change.

> État : écrit, compile en CI, **pas encore testé sur la carte**. Les points à vérifier au premier essai sont listés plus bas.

## Position : GPS et/ou téléphone

| Réglage (Réglages → *Position*) | Comportement |
|---|---|
| **Auto** (défaut) | GPS de la carte d'abord ; le téléphone prend le relais si le GPS n'a pas de position (absent, pas encore de fix, tunnel). Retour au GPS après 3 s de fix stable. |
| **GPS** | GPS de la carte seulement (le Bluetooth n'est pas démarré au boot). |
| **Tél.** | Position du téléphone seulement, envoyée par l'appli [BLE-Companion](../BLE-Companion/README.md). |

- **GPS optionnel** : le firmware cherche tout seul la vitesse du GPS (38400, 9600, 115200… bauds), qu'il soit branché avant ou après le démarrage.
- **BN-220 configuré au démarrage** : 38400 bauds, 5 positions par seconde, seules les trames utiles (RMC, GGA), configuration enregistrée dans le GPS. Réglages `GPS_BAUD` et `GPS_RATE_HZ` dans `src/dashboard/config.h`.
- **Téléphone** : la carte s'annonce en Bluetooth LE sous le nom `BikeCopilot-ONX-XXXX` (protocole : [`common/ble/PROTOCOL.md`](../common/ble/PROTOCOL.md)).
- La barre d'état montre la source : « 9 sat » pour le GPS, « tél. 6 m » (précision) pour le téléphone, et la charge de la batterie.

## Câblage du BN-220

Sur le connecteur **UART1** de la carte :

| BN-220 | ONX2432G028 |
|---|---|
| TX | IO12 (RXD UART1) |
| RX | IO13 (TXD UART1) — sert à configurer le GPS |
| VCC | 3V3 ou 5V |
| GND | GND |

Une boussole QMC5883L / QMC5883P peut se brancher sur le connecteur **I2C (Grove)** : elle est détectée au démarrage.

## Brochage de la carte

D'après les exemples officiels d'ITEAD ([OpenNextion-SKU-ONX2432G028](https://github.com/OpenNextion/OpenNextion-SKU-ONX2432G028)).

| Fonction | Broches |
|---|---|
| Écran ST7789 240×320 (SPI) | SCLK IO5, MOSI IO1, CS IO2, DC IO3, rétroéclairage IO6, reset par le PCF8574 (P6) |
| Tactile CST826 | I2C 0x15 (SDA IO8, SCL IO7) |
| Expandeur PCF8574 | I2C 0x38 : P6 reset écran, P7 CS de la SD, P3 charge, P0 ampli audio |
| Carte SD | SDMMC 1 bit : CLK IO11, CMD IO10, D0 IO9 |
| UART1 (GPS) | RX IO12, TX IO13 |
| Batterie | IO4, pont 1,05 MΩ / 2,15 MΩ |
| Bouton BOOT | IO0 |

Puce : ESP32-S3R8 (8 Mo de PSRAM octale), 16 Mo de flash. Pas de photorésistance : le thème « Auto » de la carte reste sombre.

## Utilisation

- **Flasher** : depuis le navigateur, voir [Installer](../docs/installer.md), ou `pio run -d ONX2432G028 -e dashboard -t upload`.
- **Premier démarrage** : toucher les trois croix pour étalonner le tactile. Pour recommencer : **BOOT** maintenu 4 s.
- **Pages** (glisser à gauche / droite) : compteur, direction, carte, trajets, réglages. Le détail des pages est dans le [README de la CYD](../CYD/README.md).
- **Bouton BOOT** : appui court = page suivante, long (> 1 s) = remise à zéro du trajet (zoom sur la carte), très long (> 4 s) = étalonnage du tactile.
- **Carte SD** : tuiles et trace GPX comme sur la CYD (voir [OSM-tiles](../OSM-tiles/README.md)).
- `dashboard-walk` : variante pour tester à pied (jauge dès 5 km/h).

## À vérifier au premier essai

Ces réglages n'ont pas pu être testés sans la carte :

- **Image en négatif** : enlever `-DTFT_INVERSION_OFF` dans `platformio.ini`.
- **Rouge et bleu échangés** : `-DTFT_RGB_ORDER=TFT_BGR` dans `platformio.ini`.
- **Image à l'envers** : `TFT_ROTATION 3` dans `config.h`.
- **Image en miroir** : décommenter `TFT_MADCTL` dans `config.h` (essayer `0xE0`, puis `0x20`).
- **Écran noir ou plantage au démarrage** : remplacer `-DSPI_FREQUENCY=80000000` par `40000000`.
- **Batterie** : pourcentage linéaire entre 3,3 et 4,2 V, à affiner. Sans batterie branchée, la tension lue peut faire croire à une batterie pleine.

Le tactile, lui, s'adapte à n'importe quelle orientation grâce à l'étalonnage.

## Organisation

```
ONX2432G028/
  platformio.ini        ESP32-S3, PSRAM octale, 16 Mo ; écran (TFT_eSPI) ; NimBLE ; TinyGPSPlus
  src/dashboard/
    config.h            broches et réglages de la carte
    main.cpp            PCF8574 (reset écran), tactile CST826, SD_MMC, batterie, puis touchdash.h
```

Tout le reste est dans [`common/`](../common/README.md) : tableau de bord, pages, GPS (`gpsport.h`), Bluetooth (`blelink.h`), choix de la source (`possrc.h`).
