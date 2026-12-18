# Feuille de route

Ce qui est prévu et pas encore fait, dans l'ordre envisagé. Mis à jour à chaque étape.

## Prévu

### Appli BLE-Companion et cartes tactiles (CYD, ONX2432G028)
- [ ] **Export des trajets** vers le téléphone (GPX, pour Strava…).

### Cartes
- [ ] **CYD** : mise à jour depuis la carte et mode Transfert sont dans le firmware (deux emplacements de 1,75 Mo, Bluetooth arrêté pendant le Wi-Fi) ; à essayer sur la carte (flash complet par USB une fois, mémoire libre dans le journal série, firmware à 88 % de l'emplacement).
- [ ] **Notifications, appels, guidage** : à essayer pour de vrai (bandeau, écran d'appel, favoris, décrocher/raccrocher selon les téléphones ; flèches de Google Maps, notification de Maps selon les versions ; musique ; météo ; appairage Bluetooth).
- [ ] **ONX2432G028** : à vérifier sur la carte : mode Transfert (débit réel, Bluetooth coupé pendant le Wi-Fi), portail Wi-Fi, batterie. Mise à jour depuis la carte : vérifiée. GPS BN-220 : sans signe de vie (aucune LED), module probablement HS ; sinon position par le téléphone en BLE.
- [ ] **T4** : tests sur la carte (écrite, jamais essayée).
- [ ] **Mode Préparation** (CYD, ONX2432G028) : à essayer avec le serveur `tileserver/` : mémoire libre sur la CYD, vitesse par tuile, rendu des styles sur l'écran.

## Fait récemment
- Vérification des tuiles à destination (zooms 12, 14, 16, rayon 1,5 km) et sur la route (zooms 12 et 14, couloir de 1 km) quand on choisit une destination ou une trace : bilan en pastille, manquantes proposées au mode Préparation (`common/src/tilecheck.h`, `routecheck.h`). À essayer sur les cartes.
- Serveur de tuiles perso (`tileserver/` : Protomaps + TileServer GL, styles aux couleurs des thèmes) : source du mode Préparation (`/tiles.url`) et de `make_tiles.py --server`. Les serveurs d'OpenStreetMap, qui interdisent l'usage hors ligne, ne sont plus utilisés par les cartes.
- Mode Préparation : tuiles OSM téléchargées par la carte en Wi-Fi pendant qu'on regarde la carte, recolorées au thème (CYD, ONX2432G028).
- Appairage Bluetooth chiffré (code affiché par la carte, option « appairage obligatoire ») ; Wi-Fi accepté seulement chiffré.
- Icône de l'appli BLE-Companion.
- Météo et vent (ici et à destination, vent par rapport au cap) sur la page Direction (protocole BLE v1.5, Open-Meteo).
- Musique : morceau en cours, lecture/pause, suivant, précédent depuis le compteur (protocole BLE v1.4).
- Guidage Google Maps (flèche, distance, consigne) et batterie du téléphone sur le compteur (protocole BLE v1.3).
- Notifications, appels (décrocher, refuser, raccrocher) et favoris appelables depuis le compteur (protocole BLE v1.2, CYD et ONX2432G028).
- Mode Transfert (serveur web de la carte SD, envoi de dossiers), `make_tiles.py --upload`, `sd_upload.py`, réseau Wi-Fi par l'appli (ONX2432G028).
- Destinations, lieux et traces GPX depuis le téléphone (protocole BLE v1.1).
- ONX2432G028 : firmware, orientation de l'écran, mise à jour depuis la carte, flash en ligne.
