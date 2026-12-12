# Installer le firmware

## En ligne, sans rien installer

**[Ouvrir la page de flash](flash/index.html)** depuis Chrome ou Edge sur un ordinateur
(Web Serial ; ni Firefox, ni Safari, ni téléphone).

1. Branche la carte en USB avec un câble de données et ferme tout moniteur série.
2. Choisis la carte, clique sur « Installer le firmware », puis choisis le port.
3. Première installation : coche « Erase device ». Mise à jour : laisse-la décochée pour garder
   les réglages (domicile, étalonnage du tactile, réseau Wi-Fi de la T4…).

Si le port n'apparaît pas ou que la connexion échoue : maintiens **BOOT**, appuie sur **RST**,
relâche **RST** puis **BOOT**, et recommence. À la fin, appuie sur **RST**.

Les firmwares proposés sont compilés par GitHub Actions à chaque modification de la branche `main`
(workflow « Site »). Chaque compilation est aussi disponible en artefact dans l'onglet Actions
(workflow « Firmware »).

| Carte | Position | Page |
|---|---|---|
| Open Nextion ONX2432G028 | GPS BN-220 (optionnel) et/ou téléphone en Bluetooth LE | [ONX2432G028](../ONX2432G028/README.md) |
| CYD ESP32-2432S028 | GPS série (optionnel) et/ou téléphone en Bluetooth LE | [CYD](../CYD/README.md) |
| LilyGO T4 V1.3 | téléphone, en Bluetooth LE ou en Wi-Fi | [T4](../Lilygo-T4/README.md) |

## Premier démarrage (cartes tactiles)

- Touche les trois croix pour étalonner le tactile (à refaire à tout moment : **BOOT** maintenu 4 s).
- Réglages (dernière page) → **Position** : *Auto* (GPS de la carte, téléphone en secours), *GPS* ou *Tél.*
- Téléphone : installe l'appli [BLE-Companion](../BLE-Companion/README.md) ; la carte s'annonce sous le
  nom `BikeCopilot-ONX-XXXX` ou `BikeCopilot-CYD-XXXX`.
- Carte SD : tuiles de carte et trace GPX, voir [Tuiles OSM](../OSM-tiles/README.md).

## Mise à jour depuis la carte (ONX2432G028)

Une fois installée, l'ONX2432G028 se met à jour toute seule depuis ce site : page **Système** (la dernière),
*Configurer* le Wi-Fi une fois (QR code à scanner avec le téléphone), puis *Vérifier* / *Installer*.
Voir [ONX2432G028](../ONX2432G028/README.md#mise-à-jour-depuis-la-carte).

## Depuis les sources (PlatformIO)

```sh
pio run -d ONX2432G028 -e dashboard -t upload
pio run -d CYD -e dashboard -t upload
pio run -d Lilygo-T4 -e dashboard-ble -t upload   # ou -e dashboard (Wi-Fi)
pio device monitor
```
