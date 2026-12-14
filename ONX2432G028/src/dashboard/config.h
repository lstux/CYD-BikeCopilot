#pragma once
// Configuration de l'Open Nextion ONX2432G028 (brochage : voir ../../README.md).
// Écran et SPI : platformio.ini (TFT_eSPI). Tout le reste ici.

// --- Écran : paysage 320x240 ---
#define TFT_ROTATION   1      // mettre 3 si l'image est à l'envers
// Registre MADCTL du ST7789 : la dalle de l'ONX est en miroir avec l'orientation standard de TFT_eSPI (0x60).
// Orientations proposées par le bouton « Changer » de la page Système ; DISP_MADCTL_DEFAULT = position
// (à partir de 0) de celle utilisée tant qu'aucune n'a été choisie : 0x60 (4/4), choisie par l'utilisateur.
#define DISP_MADCTL_LIST    {0x20, 0xA0, 0xE0, 0x60}
#define DISP_MADCTL_DEFAULT 3

// --- Bus I2C interne (connecteur Grove aussi) : expandeur PCF8574, tactile CST826, RTC, boussole optionnelle ---
#define I2C_SDA_PIN    8
#define I2C_SCL_PIN    7
#define PCF8574_ADDR   0x38
#define PCF_LCD_RST    6      // sortie P6 du PCF8574 : reset de l'écran
#define PCF_SD_CS      7      // sortie P7 : CS de la SD, à garder haut (la SD est lue en SDMMC)
#define CST826_ADDR    0x15

// --- Carte SD : SDMMC 1 bit ---
#define SD_CLK_PIN     11
#define SD_CMD_PIN     10
#define SD_D0_PIN      9
#define GPX_PATH       "/route.gpx"   // trace à suivre (dernier point = destination)

// --- GPS (optionnel) sur le connecteur UART1 : BN-220 TX -> IO12, BN-220 RX -> IO13, 3V3 (ou 5V), GND ---
// Vitesse trouvée toute seule ; un u-blox (BN-220) est configuré à GPS_BAUD et GPS_RATE_HZ au démarrage.
#define GPS_SERIAL     Serial1
#define GPS_RX_PIN     12
#define GPS_TX_PIN     13
#define GPS_BAUD       38400
#define GPS_RATE_HZ    5

// --- Téléphone (appli BLE-Companion) : nom annoncé BikeCopilot-ONX-XXXX ---
#define BLE_NAME_PREFIX "BikeCopilot-ONX"
#define BLE_SECURE 1  // appairage chiffré (code affiché par la carte), voir common/src/blelink.h
#define BLE_BOARD_ID    BLE_BOARD_ONX2432G028
#define POS_MODE_DEFAULT 0    // source de la position au premier démarrage : 0 auto, 1 GPS, 2 téléphone

// --- Mise à jour du firmware depuis la carte (page Système) : Wi-Fi allumé à la demande ---
#define BOARD_HAS_OTA  1
#define UPDATE_URL     "https://lstux.github.io/CYD-BikeCopilot/flash/onx2432g028/"  // à changer si le dépôt est renommé
#define WIFI_AP_PASS   "bikecopilot"   // point d'accès du portail de configuration (8 caractères minimum)

// --- Bouton BOOT : appui court = page suivante, long = remise à zéro, très long (4 s) = étalonner le tactile ---
#define BUTTON_PIN     0

// --- Batterie : IO4 lit VBAT par un pont 1,05 MΩ / 2,15 MΩ ---
#define BATT_ADC_PIN   4
#define BATT_R_UPPER   1050
#define BATT_R_LOWER   2150
#define BATT_EMPTY_MV  3300
#define BATT_FULL_MV   4200

// --- Heure locale (France : 1 en hiver, 2 en été) ---
#define TZ_OFFSET_H    1

// Pas de photorésistance : thème de la carte « Auto » = sombre (pas de LDR_PIN).

// --- Trajet ---
// Filtrage de la vitesse (le GPS « dérive » à l'arrêt et annonce 2-4 km/h)
#ifndef SPEED_START_KMH
#define SPEED_START_KMH  5.0    // au dessus (pendant SPEED_START_MS) : on passe « en mouvement »
#endif
#ifndef SPEED_STOP_KMH
#define SPEED_STOP_KMH   3.0    // en dessous : retour « à l'arrêt » (vitesse affichée = 0)
#endif
#define SPEED_START_MS   2000   // durée au dessus du seuil de départ
#define SPEED_HDOP_MAX   3.0    // pour démarrer : précision GPS suffisante (HDOP)
#define SPEED_MIN_SATS   4      // pour démarrer : nombre de satellites minimum
#define SPEED_ACC_MAX_M  25.0   // pour démarrer (position du téléphone) : précision suffisante en mètres
#define SPEED_TAU_MS     700    // lissage de la vitesse en mouvement
#define MIN_STEP_M       2.0    // ignore les micro-déplacements (bruit GPS)
#define COURSE_MIN_KMH   6.0    // au dessus : cap GPS plutôt que boussole

// --- Boussole QMC5883 (optionnelle, sur le connecteur Grove) ---
#define COMPASS_OFFSET_DEG  0.0   // boussole optionnelle (connecteur Grove) : décalage de montage
#define COMPASS_INVERT      0   // 1 si le sens de rotation est inversé

// --- Jauge de vitesse (échelle adaptative) ---
#ifndef GAUGE_MIN_MAX
#define GAUGE_MIN_MAX     15    // échelle de départ (km/h)
#endif
#define GAUGE_STEP        5     // pas entre deux paliers
#define GAUGE_DOWN_MS     8000  // durée sous le palier inférieur avant de redescendre d'un cran
#define GAUGE_DOWN_RATIO  0.8   // "nettement sous" = moins de 80 % du palier inférieur
