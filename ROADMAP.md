# Feuille de route

Ce qui est prévu et pas encore fait, dans l'ordre envisagé. Mis à jour à chaque étape.

## Prévu

### Appli BLE-Companion et cartes tactiles (CYD, ONX2432G028)
- [ ] **Export des trajets** vers le téléphone (GPX, pour Strava…).

### Cartes
- [ ] **CYD** : mise à jour depuis la carte (table de partitions à deux emplacements, un flash complet une fois) et mode Transfert (mémoire serrée sans PSRAM).
- [ ] **Notifications, appels, guidage** : à essayer pour de vrai (bandeau, écran d'appel, favoris, décrocher/raccrocher selon les téléphones ; flèches de Google Maps, notification de Maps selon les versions ; musique ; météo ; appairage Bluetooth).
- [ ] **ONX2432G028** : à vérifier sur la carte : mode Transfert (débit réel), portail Wi-Fi, mise à jour, batterie, GPS BN-220.
- [ ] **T4** : tests sur la carte (écrite, jamais essayée).

## Fait récemment
- Appairage Bluetooth chiffré (code affiché par la carte, option « appairage obligatoire ») ; Wi-Fi accepté seulement chiffré.
- Icône de l'appli BLE-Companion.
- Météo et vent (ici et à destination, vent par rapport au cap) sur la page Direction (protocole BLE v1.5, Open-Meteo).
- Musique : morceau en cours, lecture/pause, suivant, précédent depuis le compteur (protocole BLE v1.4).
- Guidage Google Maps (flèche, distance, consigne) et batterie du téléphone sur le compteur (protocole BLE v1.3).
- Notifications, appels (décrocher, refuser, raccrocher) et favoris appelables depuis le compteur (protocole BLE v1.2, CYD et ONX2432G028).
- Mode Transfert (serveur web de la carte SD, envoi de dossiers), `make_tiles.py --upload`, `sd_upload.py`, réseau Wi-Fi par l'appli (ONX2432G028).
- Destinations, lieux et traces GPX depuis le téléphone (protocole BLE v1.1).
- ONX2432G028 : firmware, orientation de l'écran, mise à jour depuis la carte, flash en ligne.
