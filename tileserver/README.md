# tileserver — ton serveur de tuiles pour BikeCopilot

Les serveurs d'OpenStreetMap interdisent de garder leurs tuiles pour s'en servir hors ligne ([règlement](https://operations.osmfoundation.org/policies/tiles/)) : le mode Préparation des cartes et `make_tiles.py --server` téléchargent donc depuis **ton** serveur, sur un PC (ou un Pi 4/5) à la maison.

Les tuiles ne se téléchargent pas toutes faites : on part des **données** OpenStreetMap (libres, licence ODbL), prédécoupées en tuiles vectorielles par [Protomaps](https://docs.protomaps.com/basemaps/downloads), et [TileServer GL](https://github.com/maptiler/tileserver-gl) les dessine en PNG 256 × 256, directement aux couleurs des thèmes sombre et clair des cartes (pas de recoloration sur la carte).

## Mise en route (Docker)

```sh
cd tileserver
./region.sh -0.75,47.35,-0.35,47.6      # ta région : LON_MIN,LAT_MIN,LON_MAX,LAT_MAX (ici Angers)
docker compose up -d
```

- `region.sh` découpe la région dans la carte du monde Protomaps du jour (seule la région est téléchargée, quelques dizaines de Mo pour une agglomération, zooms 0 à 15) et l'écrit dans `data/region.pmtiles`. Pour un département, une région : plus grand rectangle, même commande. Pour mettre à jour : relancer, puis `docker compose restart`.
- Aperçu : `http://<ip-du-PC>:8080` dans un navigateur.
- Tuiles : `http://<ip>:8080/styles/bikecopilot-dark/{z}/{x}/{y}.png` et `…/bikecopilot-light/…`. Au-delà du zoom 15, TileServer GL dessine à partir des données du zoom 15 : les zooms 16 et 17 restent nets.

## Côté cartes

- **Mode Préparation** (CYD, ONX2432G028) : un fichier `/tiles.url` à la racine de la SD, une ligne avec l'adresse du serveur, par exemple `http://192.168.1.20:8080`. La carte doit être sur le même réseau que le PC (ou le serveur joignable depuis le partage de connexion du téléphone). Voir le README de chaque carte.
- **Depuis l'ordinateur** : `python3 OSM-tiles/make_tiles.py --gpx route.gpx --zoom 13 14 15 16 17 --server http://localhost:8080` écrit `sd/tiles_dark` et `sd/tiles_light` (sans limite ni délai : c'est ton serveur), `--upload` les envoie à la carte comme d'habitude.
- `/tiles.url` accepte aussi un modèle complet : `{theme}` y est remplacé par `dark` ou `light` (tuiles déjà au thème) ; sans `{theme}`, les tuiles sont supposées aux couleurs OSM et recolorées sur la carte (pour un fournisseur qui autorise l'usage hors ligne). Les serveurs d'OpenStreetMap sont refusés.

## Fichiers

| Fichier | Rôle |
|---|---|
| `docker-compose.yml`, `config.json` | TileServer GL : styles `bikecopilot-dark` / `-light`, données `data/region.pmtiles` |
| `styles/*.json` | styles MapLibre générés par `make_styles.mjs` (couleurs des thèmes de `make_tiles.py`, traits épaissis pour l'écran de 2,8″, pas d'icônes, noms en français) |
| `make_styles.mjs` | `npm install && node make_styles.mjs` pour changer les couleurs (style de base : `@protomaps/basemaps`) |
| `fonts/` | glyphes Noto Sans Regular (latin), licence OFL |
| `region.sh` | découpe d'une région (commande `pmtiles`, ou son image Docker) |
| `test/` | essai sans Docker ni vraie carte : `sh tileserver/test/render.sh` (région inventée, TileServer GL par npm) |

Attribution à afficher : © OpenStreetMap (les cartes l'affichent déjà), Protomaps.
