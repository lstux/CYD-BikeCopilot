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

## Mise à jour depuis la carte

Dernière page (**Système**, après les Réglages) : version installée, version publiée sur le site, réseau Wi-Fi.

- **Le Wi-Fi est éteint par défaut**. Il ne s'allume que pour *Vérifier* ou *Installer*, et s'éteint en quittant la page (ou tout de suite si la carte est déjà à jour).
- **Premier usage : *Configurer***. La carte crée le réseau `BikeCopilot-ONX-XXXX` (mot de passe `bikecopilot`) et affiche un QR code. Scanne-le avec le téléphone, ou rejoins ce réseau : une page s'ouvre (sinon http://192.168.4.1), choisis ton réseau Wi-Fi et saisis son mot de passe. La carte s'y connecte et vérifie aussitôt s'il y a une mise à jour.
- ***Installer*** télécharge `firmware.bin` depuis le site (HTTPS vérifié, taille et empreinte md5 contrôlées) dans le second emplacement de la flash, puis redémarre. Les réglages sont conservés.
- **Retour arrière** : le nouveau firmware n'est gardé qu'après 30 s de fonctionnement. S'il plante avant, la carte revient à la version précédente et la page Système le signale.
- Version : la CI inscrit la date et le commit (ex. `2026.12.12-746af61`), la même valeur que dans le manifest du site. Une compilation locale s'appelle `dev` et voit donc toujours une version « publiée » différente.
- L'adresse du site est `UPDATE_URL` dans `config.h` : à changer si le dépôt est renommé.

## Lancer BikeCopilot depuis EspOS

L'environnement `espos` produit la même appli, à lancer depuis [EspOS](https://github.com/lstux/EspOS) installé sur la carte :
1. `pio run -d ONX2432G028 -e espos` (ou l'artefact `firmware-onx2432g028-espos` de la CI), puis copier `firmware.bin` sur la SD sous le nom `/bin/bikecopilot.bin`.
2. Dans EspOS, ouvrir l'app `bikecopilot` (ou `app run /sd/bin/bikecopilot.bin`). La carte redémarre sur BikeCopilot.

Différences avec le firmware normal (code dans `common/src/espos.h`) :
- **Retour à EspOS** : page Système → *Quitter*, ou n'importe quel reset ou coupure de courant. Le trajet en cours est enregistré par *Quitter*.
- **Pas de mise à jour par le site** : elle écrirait par-dessus EspOS. Pour mettre à jour, remplacer le `.bin` sur la SD.
- Après *Transfert* ou *Préparer*, la carte redémarre dans BikeCopilot, comme avant.
- Les téléphones appairés sont rangés à part des claviers et manettes d'EspOS.

**Ne pas lancer le `.bin` normal depuis EspOS** : un reset n'y ramènerait pas, et *Installer* effacerait EspOS.

## Mode Transfert : la carte SD par le Wi-Fi

Page Système → ligne *Réseau* → **Transfert**. La carte se connecte au réseau enregistré (ou crée son propre point d'accès `BikeCopilot-ONX-XXXX` s'il n'y en a pas, ou s'il est absent) et affiche son adresse et un QR code.
- **Depuis un navigateur** (`http://bikecopilot-onx.local` ou l'adresse IP affichée) : parcourir la SD, télécharger, supprimer, créer un dossier, et **envoyer des fichiers ou des dossiers entiers** (bouton ou glisser-déposer), par exemple `tiles_dark/` ou des traces dans `routes/`. Les fichiers déjà présents avec la même taille sont sautés (case à décocher pour remplacer des tuiles regénérées : elles font toutes 128 Ko).
- **Depuis l'ordinateur** : `python3 OSM-tiles/make_tiles.py … --upload bikecopilot-onx.local` génère les tuiles et envoie celles qui manquent (voir [OSM-tiles](../OSM-tiles/README.md)) ; `python3 OSM-tiles/sd_upload.py bikecopilot-onx.local DOSSIER` envoie un dossier quelconque.
- **Arrêter** (ou quitter la page) coupe le serveur et le Wi-Fi.
- Débit attendu : quelques centaines de Ko/s (limité par l'écriture sur la SD) ; compter quelques minutes pour une ville.

**Réseau Wi-Fi depuis le téléphone** : appli BLE-Companion → *Wi-Fi du compteur* (nom pré-rempli avec celui du téléphone). Le portail avec QR code (*Configurer*) reste disponible.

## Mode Préparation : les tuiles par le Wi-Fi, sans ordinateur

Page Système → ligne *Réseau* → **Préparer**. La carte se connecte au réseau enregistré (à la maison, ou le partage de connexion du téléphone), le Bluetooth est arrêté, et la page carte s'ouvre avec un bandeau en bas :

<img src="../docs/map-prep.png" width="480" alt="Page carte en mode Préparation">

- **D'abord, un serveur de tuiles** : les serveurs d'OpenStreetMap interdisent de garder leurs tuiles hors ligne (ils bloquent la carte). Monte le tien sur un PC de la maison avec [tileserver/](../tileserver/README.md) (Docker, une commande, puis choix des zones dans une page web), puis écris son adresse dans un fichier `/tiles.url` à la racine de la SD, par exemple `http://192.168.1.20:8080`. Sans ce fichier, *Préparer* l'indique et ne lance pas le Wi-Fi.
- **Déplacer la carte et changer de zoom** jusqu'au parcours : chaque tuile affichée qui manque sur la SD est téléchargée depuis ton serveur, déjà au thème affiché (sombre ou clair), et rangée dans `/tiles_dark` ou `/tiles_light`. Le bandeau compte les tuiles gardées et celles en file, et donne la raison du dernier échec.
- La carte part de la **destination** (sinon de la position, du domicile, de la trace) et ne revient pas toute seule sur la position ; tous les zooms (8 à 17) sont permis. Un appui long sur la carte reste possible (« Destination ici »).
- Passer sur le parcours **à chaque zoom** utile. Compter une à deux secondes par tuile (téléchargement, puis conversion depuis la SD).
- **Terminer** (sur la carte, ou le même bouton de la page Système) : Wi-Fi coupé ; la carte redémarre si le Bluetooth avait été arrêté (comme après *Transfert*).
- Pour une grande zone d'un coup : `make_tiles.py --server http://<ip>:8080 … --upload` depuis le PC (voir [tileserver/](../tileserver/README.md)).
- `/tiles.url` peut aussi contenir un modèle `…/{z}/{x}/{y}.png` (avec `{theme}` → `dark` / `light`) ; sans `{theme}`, les tuiles sont supposées aux couleurs OSM et recolorées sur la carte (très proche de `make_tiles.py`). Les adresses des serveurs d'OpenStreetMap sont refusées. Une tuile déjà présente n'est jamais retéléchargée.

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
- **Pages** (glisser à gauche / droite) : compteur, direction, carte, trajets, réglages, système. Le détail des pages est dans le [README de la CYD](../CYD/README.md).
- **Bouton BOOT** : appui court = page suivante, long (> 1 s) = remise à zéro du trajet (zoom sur la carte), très long (> 4 s) = étalonnage du tactile.
- **Carte SD** : tuiles et trace GPX comme sur la CYD (voir [OSM-tiles](../OSM-tiles/README.md)).
- `dashboard-walk` : variante pour tester à pied (jauge dès 5 km/h).

## À vérifier au premier essai

Ces réglages n'ont pas pu être testés sans la carte :

- **Image en négatif** : enlever `-DTFT_INVERSION_OFF` dans `platformio.ini`.
- **Rouge et bleu échangés** : `-DTFT_RGB_ORDER=TFT_BGR` dans `platformio.ini`.
- **Orientation de l'écran** : la dalle est en miroir avec l'orientation standard de TFT_eSPI ; la valeur utilisée par défaut est MADCTL 0x60 (orientation 4/4). Pour un montage tête en bas : page Système → Écran → *Changer* (4 orientations, l'étalonnage du tactile est relancé à chaque fois, le choix est mémorisé).
- **Écran noir ou plantage au démarrage** : remplacer `-DSPI_FREQUENCY=80000000` par `40000000`.
- **Batterie** : pourcentage linéaire entre 3,3 et 4,2 V, à affiner. Sans batterie branchée, la tension lue peut faire croire à une batterie pleine.
- **Mise à jour** : le QR code et le retour arrière automatique (qui dépend de la configuration du framework) sont à vérifier sur la carte.

Le tactile, lui, s'adapte à n'importe quelle orientation grâce à l'étalonnage.

## Organisation

```
ONX2432G028/
  platformio.ini        ESP32-S3, PSRAM octale, 16 Mo ; écran (TFT_eSPI) ; NimBLE ; TinyGPSPlus
  src/dashboard/
    config.h            broches et réglages de la carte
    main.cpp            PCF8574 (reset écran), tactile CST826, SD_MMC, batterie, puis touchdash.h
```

Mise à jour : `common/src/syspage.h` (page Système), `wifinet.h` (Wi-Fi à la demande, portail), `fwupdate.h` (téléchargement, retour arrière), `rootcas.h` (autorités HTTPS). Transfert : `sdweb.h` (serveur) et `sdweb_page.h` (page web).

Tout le reste est dans [`common/`](../common/README.md) : tableau de bord, pages, GPS (`gpsport.h`), Bluetooth (`blelink.h`), choix de la source (`possrc.h`).

## Destinations et traces depuis le téléphone

Avec l'appli [BLE-Companion](../BLE-Companion/README.md) (protocole v1.1) :
- **Destination** : partager un lieu depuis Google Maps (ou autre) vers l'appli → *Y aller* : la carte affiche la page Direction vers ce lieu.
- **Lieux** : la liste de l'appli est copiée dans la carte et reste disponible sans téléphone.
- **Traces GPX** : envoyées sur la carte SD (`/routes/`), suivies tout de suite (page Carte).
- Page Direction → case **DEST** : liste *Destination* (automatique, domicile, fin du dernier trajet, lieux du téléphone, traces de `/routes/` et `/route.gpx`). Glisser pour faire défiler, toucher pour choisir.

## Notifications et appels (protocole v1.2)

Avec l'appli BLE-Companion (écran **Téléphone** : accès aux notifications, permissions d'appel, favoris) :
- **Notifications** : bandeau 7 s en haut de l'écran (appli, expéditeur, début du texte) ; pastille « non lues » dans la barre d'état. Toucher le bandeau ouvre la liste *Téléphone*.
- **Appel entrant** : écran d'appel avec *Refuser* / *Décrocher* ; en ligne : durée, *Raccrocher* / *Masquer* (pastille verte « APPEL » dans la barre d'état, la toucher rouvre l'écran d'appel). Le son passe par le téléphone ou le casque.
- **Liste Téléphone** (toucher la barre d'état) : favoris (toucher deux fois pour appeler) et 10 dernières notifications.

## Guidage et batterie du téléphone (protocole v1.3)

- **Guidage Google Maps** : pendant une navigation sur le téléphone, la page Direction devient la page de **guidage** (grande flèche reçue du téléphone, distance du prochain virage, consigne, ligne d'arrivée). Depuis la page compteur, la carte y passe toute seule au début du guidage ; ailleurs, flèche et distance s'affichent dans la barre d'état. Le guidage s'arrête avec celui du téléphone ou si le téléphone se déconnecte.
- **Batterie du téléphone** : petit téléphone + pourcentage dans la barre d'état (vert en charge).

## Musique (protocole v1.4)

Toucher la barre d'état → liste *Téléphone* → ligne **MUSIQUE** : titre, artiste et appli du lecteur du téléphone (Spotify, YouTube Music, podcasts…), boutons *précédent*, *lecture/pause*, *suivant*. Le son reste sur le téléphone ou le casque.

## Météo et vent (protocole v1.5)

Page Direction, seconde rangée de tuiles (prévisions Open-Meteo par le téléphone) :
- **MÉTÉO** : température, ciel, pluie à venir (« pluie ~1 h », « sec 6 h »). Avec une destination, la carte demande aussi la météo là-bas : toucher la tuile pour passer de *ici* à *à dest.* (« MÉTÉO › » quand elle est disponible).
- **VENT** : vitesse et rafales, et d'où il vient par rapport à ton cap (*de face*, *dans le dos*, *de droite*, *de gauche*) ; triangle ambre sur la rose, du côté d'où vient le vent.

## Appairage Bluetooth

Au premier contact, la carte affiche un code à 6 chiffres à taper dans la demande d'appairage du téléphone ; ensuite la liaison est chiffrée sans rien demander. Liste *Téléphone* (toucher la barre d'état) → **BLUETOOTH** : état de la liaison, **Appairage obligatoire** (oui/non : sans appairage, la carte n'accepte plus rien du téléphone), **Oublier les téléphones appairés** (2 appuis ; oublier aussi la carte dans les réglages Bluetooth du téléphone). Le réseau Wi-Fi n'est accepté que d'un téléphone appairé.
