#!/bin/sh
# Tests sur PC de la logique commune (sans matériel ni bibliothèque Arduino). Usage : common/test/run.sh
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${TMPDIR:-/tmp}/common-test"
g++ -std=gnu++11 -O1 -Wall -Wextra -Wno-unused-function -I"$HERE/../src" "$HERE/possrc_test.cpp" -o "$OUT"
"$OUT"
