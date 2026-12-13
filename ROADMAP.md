# Feuille de route

Ce qui est prévu et pas encore fait, dans l'ordre envisagé. Mis à jour à chaque étape.

## Prévu

### Appli BLE-Companion et cartes tactiles (CYD, ONX2432G028)
- [ ] **Guidage** : lire la notification de navigation de Google Maps (« dans 200 m, tournez à droite ») et l'afficher avec une flèche.
- [ ] **Musique** : titre en cours, lecture / pause, suivant.
- [ ] **Batterie du téléphone** dans la barre d'état.
- [ ] **Météo et vent** à destination.
- [ ] **Export des trajets** vers le téléphone (GPX, pour Strava…).
- [ ] **Appairage Bluetooth (chiffrement)** : protège le mot de passe Wi-Fi envoyé par l'appli.

### Cartes
- [ ] **CYD** : mise à jour depuis la carte (table de partitions à deux emplacements, un flash complet une fois) et mode Transfert (mémoire serrée sans PSRAM).
- [ ] **Notifications et appels** : à essayer pour de vrai (bandeau, écran d'appel, favoris ; décrocher/raccrocher selon les téléphones).
- [ ] **ONX2432G028** : à vérifier sur la carte : mode Transfert (débit réel), portail Wi-Fi, mise à jour, batterie, GPS BN-220.
- [ ] **T4** : tests sur la carte (écrite, jamais essayée).

## Fait récemment
- Notifications, appels (décrocher, refuser, raccrocher) et favoris appelables depuis le compteur (protocole BLE v1.2, CYD et ONX2432G028).
- Mode Transfert (serveur web de la carte SD, envoi de dossiers), `make_tiles.py --upload`, `sd_upload.py`, réseau Wi-Fi par l'appli (ONX2432G028).
- Destinations, lieux et traces GPX depuis le téléphone (protocole BLE v1.1).
- ONX2432G028 : firmware, orientation de l'écran, mise à jour depuis la carte, flash en ligne.
