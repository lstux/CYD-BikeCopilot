# tileserver — ton serveur de tuiles pour BikeCopilot

Les serveurs d'OpenStreetMap interdisent de garder leurs tuiles pour s'en servir hors ligne ([règlement](https://operations.osmfoundation.org/policies/tiles/)) : le mode Préparation des cartes (CYD, ONX2432G028, et la T-HMI de FPVTools) et `make_tiles.py --server` téléchargent donc depuis **ton** serveur, sur un PC (ou un Raspberry Pi 4/5 en 64 bits) à la maison.

Tout est dans une image Docker, avec une interface web :

```sh
cd tileserver
docker compose up -d --build
```

puis, dans un navigateur : **`http://<ip-du-PC>:8080`**.

<img src="../docs/tileserver-ui.png" width="720" alt="Interface du serveur de tuiles">

1. **Zones** : trace un rectangle sur la carte (✏️ *Tracer une zone*, puis glisser), ou prends la vue affichée. Nomme-les, supprime-les ; elles sont gardées.
2. **Estimer la taille** (facultatif), puis **Télécharger** : les zones sont découpées dans la carte du monde [Protomaps](https://docs.protomaps.com/basemaps/downloads) du jour (données OpenStreetMap, licence ODbL ; seules tes zones sont téléchargées, quelques Mo à quelques dizaines de Mo par agglomération), puis le serveur de tuiles redémarre sur la nouvelle carte. La progression s'affiche.
3. **Aperçu** : les tuiles sombres ou claires par-dessus la carte, telles que les cartes les recevront.
4. **Pour les cartes** : l'adresse à mettre dans `/tiles.url` à la racine de la SD (bouton *Copier*). Ouvre la page avec l'adresse IP du PC, pas `localhost`.

Après un ajout ou une suppression de zone : **Mettre à jour la carte** (la page le signale). Même bouton pour reprendre les données du jour.

## Ce que font les cartes avec

- **Mode Préparation** (CYD, ONX2432G028, T-HMI) : `/tiles.url` contient `http://<ip-du-PC>:8080` ; les tuiles regardées sur la carte sont téléchargées, déjà au thème. La carte doit être sur le même réseau que le PC.
- **Depuis l'ordinateur** : `python3 OSM-tiles/make_tiles.py --gpx route.gpx --zoom 13 14 15 16 17 --server http://<ip>:8080` écrit `sd/tiles_dark` et `sd/tiles_light` (sans limite ni délai), `--upload` les envoie à la carte.
- Adresses des tuiles : `http://<ip>:8080/styles/bikecopilot-dark/{z}/{x}/{y}.png` (et `bikecopilot-light`), 256 × 256. Les données vont jusqu'au zoom 15 ; au-delà, le serveur dessine à partir du zoom 15 (zooms 16 et 17 nets).

## Docker, mise à jour, sauvegarde

- Les zones et la carte téléchargée sont dans le volume Docker `tiles` : elles restent quand on reconstruit l'image (`git pull && docker compose up -d --build`).
- `docker compose logs -f` : journal (téléchargement, serveur de tuiles).
- Images de base : `maptiler/tileserver-gl` (amd64, arm64) et `pmtiles` compilé pendant la construction. Il faut Internet pour construire l'image et pour télécharger les zones ; ensuite les tuiles sont servies sans réseau extérieur (le fond de carte de l'interface, lui, vient d'OpenStreetMap, pour choisir les zones).

## Fichiers

| Fichier | Rôle |
|---|---|
| `Dockerfile`, `docker-compose.yml` | l'image : TileServer GL + `pmtiles` + le gestionnaire |
| `manager/server.js` | gestionnaire (Node, sans dépendance) : interface, API (`/api/state`, `/api/zones`, `/api/estimate`, `/api/build`), lance `pmtiles extract` et TileServer GL, relaie les tuiles sur le même port |
| `manager/public/` | interface web (Leaflet 1.9.4 inclus, licence BSD-2) |
| `styles/*.json` | styles MapLibre générés par `make_styles.mjs` (couleurs des thèmes de `make_tiles.py`, traits épaissis pour l'écran de 2,8″, pas d'icônes, noms en français) |
| `make_styles.mjs` | `npm install && node make_styles.mjs` pour changer les couleurs (style de base : `@protomaps/basemaps`), puis reconstruire l'image |
| `fonts/` | glyphes Noto Sans Regular (latin), licence OFL |
| `test/local.sh` | essai complet sans Docker ni réseau (région inventée, faux `pmtiles`, TileServer GL par npm) ; la CI construit l'image et fait un vrai téléchargement d'une petite zone |

Attribution : © OpenStreetMap (les cartes l'affichent déjà), Protomaps.
