#!/bin/sh
# Tests sur PC de la logique commune (sans matériel ni bibliothèque Arduino). Usage : common/test/run.sh
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${TMPDIR:-/tmp}/common-test"
g++ -std=gnu++11 -O1 -Wall -Wextra -Wno-unused-function -I"$HERE/../src" "$HERE/possrc_test.cpp" -o "$OUT"
"$OUT"
# Mode Préparation : file d'attente des tuiles
g++ -std=gnu++11 -O1 -Wall -Wextra -Wno-unused-function -I"$HERE/../src" "$HERE/tileprep_test.cpp" -o "$OUT-prep"
"$OUT-prep"
# Recoloration sur la carte comparée à make_tiles.py (nécessite python3 + pillow + numpy)
if python3 -c "import PIL, numpy" 2>/dev/null; then
  python3 "$HERE/tilecolor_ref.py" "$OUT-tiles"
  g++ -std=gnu++11 -O2 -Wall -Wextra -Wno-unused-function -I"$HERE/../src" "$HERE/tilecolor_test.cpp" -o "$OUT-color"
  "$OUT-color" "$OUT-tiles"
else
  echo "recoloration : test sauté (pip install pillow numpy)"
fi
# Vérification des tuiles à destination et sur la route
g++ -std=gnu++11 -O1 -Wall -Wextra -Wno-unused-function -I"$HERE/../src" "$HERE/tilecheck_test.cpp" -o "$OUT-check"
"$OUT-check"
