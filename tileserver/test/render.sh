#!/bin/sh
# Essai des styles sans Docker ni vraie carte : région inventée, TileServer GL (npm), quelques tuiles.
#   sh tileserver/test/render.sh DOSSIER     (pip install mapbox-vector-tile pmtiles ; npm, xvfb-run)
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-/tmp/tileserver-test}
mkdir -p "$OUT/data" "$OUT/npm"
python3 "$HERE/test/synth_pmtiles.py" "$OUT/data/region.pmtiles"
cp -r "$HERE/styles" "$HERE/fonts" "$OUT/"
(cd "$OUT/npm" && [ -d node_modules/tileserver-gl ] || npm install --silent tileserver-gl@5.7.0)
python3 - "$HERE/config.json" "$OUT" <<'PY'
import json, sys
c = json.load(open(sys.argv[1])); out = sys.argv[2]
c["options"]["paths"]["root"] = out
json.dump(c, open(out + "/config.json", "w"), indent=1)
PY
# libpng : celle du système d'abord (sinon conflit entre maplibre-gl-native et canvas)
LD_PRELOAD=$(ls /lib/*/libpng16.so.16 2>/dev/null | head -1) xvfb-run -a \
  "$OUT/npm/node_modules/.bin/tileserver-gl" -c "$OUT/config.json" -p 8091 >"$OUT/server.log" 2>&1 &
PID=$!
sleep 15
for t in dark light; do
  curl -sf -o "$OUT/$t.png" "http://localhost:8091/styles/bikecopilot-$t/15/16333/11462.png"
  echo "$OUT/$t.png"
done
kill $PID 2>/dev/null || true
