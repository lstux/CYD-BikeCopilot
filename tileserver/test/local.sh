#!/bin/sh
# Essai complet sans Docker ni réseau : région inventée, faux pmtiles, TileServer GL installé par npm, gestionnaire.
#   sh tileserver/test/local.sh [DOSSIER]   (pip install mapbox-vector-tile pmtiles ; npm ; xvfb-run ; curl)
# Lance le gestionnaire sur http://localhost:8095, crée une zone (+ base mondiale), télécharge, récupère deux tuiles PNG.
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-/tmp/tileserver-test}
mkdir -p "$OUT/data" "$OUT/npm"
rm -f "$OUT/data/"*
python3 "$HERE/test/synth_pmtiles.py" "$OUT/synth.pmtiles"
(cd "$OUT/npm" && [ -d node_modules/tileserver-gl ] || npm install --silent tileserver-gl@5.8.0)
export SYNTH_PMTILES="$OUT/synth.pmtiles"
# libpng du système d'abord (sinon conflit entre maplibre-gl-native et canvas, hors de l'image Docker)
LD_PRELOAD=$(ls /lib/*/libpng16.so.16 2>/dev/null | head -1) PORT=8095 DATA_DIR="$OUT/data" APP_DIR="$HERE" \
  PMTILES_BIN="$HERE/test/fake_pmtiles.sh" SOURCE_URL=https://example.invalid/monde.pmtiles \
  TILESERVER_CMD="[\"$OUT/npm/node_modules/.bin/tileserver-gl\"]" \
  xvfb-run -a node "$HERE/manager/server.js" >"$OUT/server.log" 2>&1 &
PID=$!
trap 'kill $PID 2>/dev/null; pkill -f "$OUT/npm/node_modules/.bin/tileserver-gl" 2>/dev/null || true' EXIT
sleep 3
U=http://localhost:8095
curl -sf -X PUT -H 'Content-Type: application/json' \
  -d '{"zones":[{"name":"Essai","bbox":[-0.58,47.45,-0.52,47.49]}],"world":true}' $U/api/zones >/dev/null
curl -sf -X POST $U/api/build >/dev/null
for i in $(seq 1 60); do
  sleep 1
  S=$(curl -sf $U/api/state)
  echo "$S" | grep -q '"ready":true' && echo "$S" | grep -q '"state":"done"' && break
done
for t in dark light; do
  curl -sf -o "$OUT/$t.png" "$U/styles/bikecopilot-$t/15/16333/11462.png"
  echo "$OUT/$t.png"
done
