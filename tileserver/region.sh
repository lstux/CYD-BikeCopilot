#!/bin/sh
# Découpe une région de la carte du monde Protomaps (données OpenStreetMap, ODbL) dans data/region.pmtiles.
#   ./region.sh LON_MIN,LAT_MIN,LON_MAX,LAT_MAX [ZOOM_MAX]     exemple (Angers) : ./region.sh -0.75,47.35,-0.35,47.6
# Ne télécharge que la région (requêtes partielles sur le fichier du monde), une fois. Zoom max 15 (au-delà,
# TileServer GL agrandit le zoom 15 : les zooms 16 et 17 de la carte restent nets).
# Besoin : Docker (image protomaps/go-pmtiles), ou la commande « pmtiles » installée.
set -e
BBOX="$1"
MAXZ="${2:-15}"
[ -n "$BBOX" ] || { sed -n '2,6p' "$0"; exit 1; }
cd "$(dirname "$0")"
mkdir -p data
if command -v pmtiles >/dev/null 2>&1; then
  PM="pmtiles"
  OUT="data/region.pmtiles"
else
  PM="docker run --rm -v $(pwd)/data:/data protomaps/go-pmtiles"
  OUT="/data/region.pmtiles"
fi
# Les constructions quotidiennes restent une semaine : on prend la plus récente qui répond.
i=1
while [ $i -le 8 ]; do
  D=$(date -u -d "-$i day" +%Y%m%d 2>/dev/null || date -u -v-${i}d +%Y%m%d)
  URL="https://build.protomaps.com/$D.pmtiles"
  echo "Carte du monde du $D…"
  if $PM extract "$URL" "$OUT" --bbox="$BBOX" --maxzoom="$MAXZ"; then
    echo "OK : data/region.pmtiles. Puis : docker compose up -d (ou docker compose restart)"
    exit 0
  fi
  i=$((i + 1))
done
echo "Aucune construction trouvée : voir https://docs.protomaps.com/basemaps/downloads" >&2
exit 1
