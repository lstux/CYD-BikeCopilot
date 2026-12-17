# BikeCopilot — CYD (ESP32-2432S028)

Compteur / tableau de bord de vélo sur une carte **ESP32-2432S028 (« Cheap Yellow Display »)** avec un module GPS et une boussole QMC5883 (tous deux optionnels), et/ou la position du téléphone en Bluetooth LE.

Le tableau de bord est commun avec l'[ONX2432G028](../ONX2432G028/README.md) : `common/src/touchdash.h`. Ce dossier ne contient plus que le matériel de la CYD (`config.h`, `main.cpp`, `touch_xpt2046.h`).

> État : prototype. Le câblage (GPS, I2C, boussole) est validé sur le matériel. La jauge, la boussole et la page carte (SD, tuiles) fonctionnent ; trajets, réglages et thème clair de la carte sont à valider.
>
> Ce dossier est la variante CYD du dépôt ; voir le [README racine](../README.md). Les commandes `python3 …` se lancent depuis la racine du dépôt, `pio` avec `-d CYD`.

## Fonctions

| Page | Contenu | État |
|---|---|---|
| 1. Compteur | jauge de vitesse à échelle adaptative, distance, temps roulant, moyenne, max, heure | codée |
| 2. Direction | boussole tournante (haut = sens de marche), flèche vers la destination, distance à vol d'oiseau | codée |
| 3. Carte | tuiles OSM depuis la carte SD (thème sombre / clair), centrée sur la position, trace GPX, prochain virage, distance restante | codée, testée |
| 4. Trajets | liste des trajets enregistrés, détail avec stats et courbes vitesse / altitude | codée, non testée |
| 5. Réglages | journal on/off, fin de trajet, fuseau horaire, échelle mini de la jauge, thème de la carte, source de la position, boussole, domicile | codée, non testée |

### Tactile

- **Glisser** gauche / droite : page suivante / précédente.
- **Page carte** : glisser pour déplacer la vue, boutons + / − pour le zoom, appui long = « Destination ici » / « Domicile ici » (voir plus bas).
- **Pages compteur et direction** : appui long (~1 s) = fenêtre « Remettre à zéro ? » (confirmation).
- **Page trajets** : toucher un trajet pour voir le détail (toucher l'en-tête ou glisser pour revenir) ; flèches ▲ ▼ pour défiler.
- **Page réglages** : toucher les boutons (journal, fuseau, échelle de la jauge, terminer le trajet, thème, position, boussole, domicile).
- **Calibration** : automatique au premier démarrage (toucher 3 croix : haut-gauche, haut-droite, bas-droite), mémorisée. Pour recommencer : appui de plus de 4 s sur BOOT.
- Le tactile (XPT2046, IO25/32/39/33/36) est lu en SPI logiciel, car l'écran et la SD occupent déjà les deux bus matériels.

Bouton BOOT : appui court = page suivante, appui long (> 1 s) = remise à zéro du trajet (sur la page carte : zoom suivant, parmi ceux présents sur la SD, 8 à 17).

### Position : GPS et/ou téléphone

Réglages → **Position** : *Auto* (GPS de la carte d'abord, le téléphone prend le relais sans fix), *GPS* ou *Tél.*
Le téléphone envoie sa position avec l'appli [BLE-Companion](../BLE-Companion/README.md) ; la CYD s'annonce sous le nom `BikeCopilot-CYD-XXXX`. En mode *GPS*, le Bluetooth n'est pas démarré (plus de mémoire libre).

Le GPS est optionnel et sa vitesse est trouvée toute seule (38400, 9600, 115200… bauds). Un GPS u-blox (BN-220, BN-180…) peut aussi être configuré au démarrage (38400 bauds, 5 Hz, trames RMC et GGA seulement) : il faut pour cela relier le RX du GPS à une broche libre de la CYD et la mettre dans `GPS_TX_PIN` (`config.h`), car IO35 est une entrée seule.

### Journal des trajets

Avec une carte SD, les trajets sont enregistrés automatiquement : le départ est détecté au mouvement (voir le filtrage de vitesse), un point est relevé toutes les 2 s, l'écriture sur la SD se fait toutes les 30 s. Un mouvement de moins de 30 s est jeté. Quand on s'arrête plus de 60 s l'enregistrement se met en pause, et après 5 min d'arrêt le trajet est terminé (ou via « Terminer » dans les réglages). Un trajet de moins de 100 m est supprimé. Un point rouge dans la barre du haut indique un trajet en cours.

```
/trips/AAAAMMJJ_HHMMSS.csv   t (epoch UTC), lat, lon, alt, km/h, satellites, hdop
/trips/index.csv             une ligne de statistiques par trajet terminé
```

Après une coupure de courant en plein trajet, le fichier est retrouvé et indexé au démarrage suivant. Pour exporter : `python3 CYD/tools/csv_to_gpx.py trips/xxx.csv` produit un GPX (Strava, Komoot…). Le dénivelé est calculé sur une altitude lissée avec un seuil de 3 m, car l'altitude GPS est bruitée.

### Filtrage de la vitesse

À l'arrêt, le GPS dérive et annonce parfois 2 à 4 km/h. La vitesse est donc mise à 0 tant qu'on n'a pas dépassé 5 km/h pendant 2 s avec un signal correct (≥ 4 satellites, HDOP ≤ 3) ; on repasse à l'arrêt sous 3 km/h. En mouvement, un lissage léger (~0,7 s) calme l'aiguille. La distance, le temps roulant et le max n'utilisent que cette vitesse filtrée. Réglages `SPEED_*` dans `config.h` ; l'environnement `dashboard-walk` utilise des seuils plus bas (2 / 1,2 km/h) pour la marche.

### Échelle de la jauge

L'échelle part de 15 km/h. Dès que la vitesse la dépasse, elle passe au palier de 5 au-dessus (20, 25, 30…). Elle ne redescend d'un cran qu'après 8 s nettement sous le palier inférieur (moins de 80 % de sa valeur), pour éviter les sauts. Réglages dans `src/dashboard/config.h` (`GAUGE_*`). Pour tester à pied : `pio run -d CYD -e dashboard-walk -t upload` (la jauge démarre à 5 km/h).

## Page carte : la carte SD

La carte microSD (FAT32) contient :

```
/tiles_dark/<zoom>/<x>/<y>.raw    tuiles du thème sombre, 256×256 en RGB565 (131072 octets), zooms 8 à 17 (ceux présents sur la SD)
/tiles_light/<zoom>/<x>/<y>.raw   les mêmes tuiles en thème clair (plein soleil)
/route.gpx                  trace à suivre (optionnelle) ; son dernier point devient la destination
```

Les tuiles se préparent avec les outils partagés du dossier [OSM-tiles](../OSM-tiles/README.md) (`python3 OSM-tiles/make_tiles.py …`, qui écrit `sd/tiles_dark` et `sd/tiles_light`) : copier ensuite le contenu de `sd/` à la racine de la carte. Sans `route.gpx`, la carte s'affiche quand même, centrée sur la position.

**Thème de la carte (Réglages : Auto / Sombre / Clair).** Le firmware lit `/tiles_dark` ou `/tiles_light` ; s'il n'y a qu'un des deux, il utilise celui-là, et à défaut l'ancien `/tiles`. En mode **Auto**, la photorésistance du CYD (IO34) choisit, avec hystérésis et une durée minimale (`LDR_*` dans `config.h`). Selon les cartes, le capteur est inversé, mal étalonné, ou éclairé par le rétroéclairage : la valeur lue (`lum.`) s'affiche dans Réglages en mode Auto, il suffit d'y régler `LDR_INVERT`, `LDR_LIGHT_ON` et `LDR_LIGHT_OFF` d'après ce qu'on y lit en plein jour et à l'ombre. Les éléments posés sur la carte (trace, échelle, destination) changent aussi de couleurs avec le thème.

**Destination** (page Direction : distance, cap et arrivée ; page Carte : trait rouge et distance restante). Par défaut (*automatique*) : fin de `route.gpx` s'il existe, sinon le domicile. On peut la changer de trois façons :
- en touchant la case **DEST** de la page Direction : menu Automatique / Domicile / Fin de la trace / Fin du dernier trajet ;
- par un **appui long sur la carte** : « Destination ici » ou « Domicile ici » ;
- dans le détail d'un trajet (page Trajets) : bouton **Destination** (fin de ce trajet).

Le domicile se définit dans Réglages → *Domicile* → *Définir ici* (fix GPS requis), ou par appui long sur la carte. Le choix est mémorisé en flash.

**Page carte** : glisser un doigt pour déplacer la vue (depuis les bords gauche/droit, un glissé change de page), bouton cible pour recentrer (retour automatique après 20 s), boutons + / − pour le zoom (8 à 17 ; les niveaux dont les tuiles manquent sur la SD sont sautés). Sans fix GPS, la carte se centre sur la dernière position connue (en RAM, perdue au redémarrage), puis sur le domicile, le milieu de la trace ou le centre des tuiles présentes. Pour dézoomer plus loin, générer des niveaux supplémentaires : `--zoom 8 9 10 11 12` (vue d'ensemble, peu de tuiles).

La SD est sur le bus VSPI (IO5/18/19/23), l'écran sur HSPI (`-DUSE_HSPI_PORT`).

### Mode Préparation : les tuiles par le Wi-Fi, sans ordinateur

Page Système (dernière page) → ligne *Réseau* → **Préparer**. La carte se connecte au réseau enregistré (à la maison, ou le partage de connexion du téléphone), le Bluetooth est arrêté, et la page carte s'ouvre avec un bandeau en bas :

<img src="../docs/map-prep.png" width="480" alt="Page carte en mode Préparation">

- **D'abord, un serveur de tuiles** : les serveurs d'OpenStreetMap interdisent de garder leurs tuiles hors ligne (ils bloquent la carte). Monte le tien sur un PC de la maison avec [tileserver/](../tileserver/README.md) (Docker, une commande, puis choix des zones dans une page web), puis écris son adresse dans un fichier `/tiles.url` à la racine de la SD, par exemple `http://192.168.1.20:8080`. Sans ce fichier, *Préparer* l'indique et ne lance pas le Wi-Fi.
- **Déplacer la carte et changer de zoom** jusqu'au parcours : chaque tuile affichée qui manque sur la SD est téléchargée depuis ton serveur, déjà au thème affiché (sombre ou clair), et rangée dans `/tiles_dark` ou `/tiles_light`. Le bandeau compte les tuiles gardées et celles en file, et donne la raison du dernier échec.
- La carte part de la **destination** (sinon de la position, du domicile, de la trace) et ne revient pas toute seule sur la position ; tous les zooms (8 à 17) sont permis. Un appui long sur la carte reste possible (« Destination ici »).
- Passer sur le parcours **à chaque zoom** utile. Compter une à deux secondes par tuile (téléchargement, puis conversion depuis la SD).
- **Terminer** (sur la carte, ou le même bouton de la page Système) : Wi-Fi coupé ; la carte redémarre si le Bluetooth avait été arrêté (comme après *Transfert*).
- Pour une grande zone d'un coup : `make_tiles.py --server http://<ip>:8080 … --upload` depuis le PC (voir [tileserver/](../tileserver/README.md)).
- `/tiles.url` peut aussi contenir un modèle `…/{z}/{x}/{y}.png` (avec `{theme}` → `dark` / `light`) ; sans `{theme}`, les tuiles sont supposées aux couleurs OSM et recolorées sur la carte (très proche de `make_tiles.py`). Les adresses des serveurs d'OpenStreetMap sont refusées. Une tuile déjà présente n'est jamais retéléchargée.
- Sur la CYD (pas de PSRAM), le mode réserve environ 75 Ko (décodeur PNG, recoloration, tâche) en plus du Wi-Fi : c'est pour cela que le Bluetooth est arrêté. Si la page Système affiche « Mémoire insuffisante », le journal série donne la mémoire libre.

## Interface, polices et simulateur

L'interface est dessinée par une petite couche graphique maison (`common/src/gfx.h`, partagée avec les autres cartes) au-dessus de TFT_eSPI : cercles, arcs, lignes et polygones anticrénelés, texte en niveaux de gris. Les pages dynamiques (jauge, boussole, carte) sont composées dans un sprite partiel, car la mémoire ne permet pas un tampon plein écran.

- **Polices** : Inter (Bold / SemiBold / Medium), générées en bitmaps par `common/tools/make_fonts.py` (Pillow) dans `common/src/fonts_data.h`. Inter est sous licence SIL OFL 1.1 (https://rsms.me/inter/).
- **Simulateur** : `CYD/tools/sim/build.sh <dossier>` compile les pages sur PC avec de fausses données et écrit des PNG (compteur, direction, carte, trajets, détail, réglages), pratique pour régler la mise en page sans carte.

## Matériel

- ESP32-2432S028 (ESP32-WROOM-32, écran ILI9341 320×240, lecteur microSD)
- Module GPS (type « Cyclone » AliExpress, trames NMEA à 38400 bauds)
- Boussole QMC5883P (`0x2C`, le QMC5883L en `0x0D` est aussi géré)

### Câblage

| Signal | GPIO | Remarque |
|---|---|---|
| GPS TX → carte | IO35 | entrée seule, connecteur P3 |
| QMC5883 SDA | IO27 | connecteur CN1 |
| QMC5883 SCL | IO22 | connecteur CN1 |
| 3V3 / GND | | communs |

IO21 est le rétroéclairage de l'écran, à ne pas réutiliser.

## Utilisation

Avec [PlatformIO](https://platformio.org/) :

```
pio run -d CYD -e dashboard -t upload
pio device monitor
```

Réglages dans `src/dashboard/config.h` : destination (`DEST_LAT`, `DEST_LON`), fuseau horaire (`TZ_OFFSET_H`, 2 en été et 1 en hiver), orientation de la boussole.

### Tests de câblage

- `pio run -d CYD -e i2cscan -t upload` : scanne le bus I2C (SDA=27 / SCL=22, puis l'inverse). Attendu : `0x0D` ou `0x2C`.
- `pio run -d CYD -e nmea -t upload` : recopie les trames NMEA reçues sur IO35 (essaie 38400, 9600, 115200, 4800 bauds).

## Limites connues

- Boussole : calibration à chaud (tourner la carte sur elle-même), non sauvegardée, cap à plat sans compensation d'inclinaison.
- Initialisation du QMC5883P écrite d'après la datasheet : le module répond en `0x2C`, mais la lecture du cap reste à valider.
- IO35 est en entrée seule : la configuration automatique du GPS demande un fil vers une autre broche (`GPS_TX_PIN`).
- Bluetooth et cartes en mémoire : la CYD n'a pas de PSRAM. Si une page affiche « Mémoire insuffisante » en mode *Auto* ou *Tél.*, choisir *GPS* et redémarrer.

## Licence

GPL-3.0, voir [LICENSE](../LICENSE).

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
