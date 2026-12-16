#!/bin/bash
# Faux « pmtiles » pour test/local.sh : imite la sortie de « pmtiles extract » et copie la région inventée
# (« merge » : copie elle aussi, dans le dernier argument).
if [ "$1" = merge ]; then
  for out; do :; done
  cp "$SYNTH_PMTILES" "$out"
  exit 0
fi
out="$3"
if [[ "$*" == *--dry-run* ]]; then
  echo "fetching 700 tiles, 12 chunks, 9 requests"
  echo "Extract transferred 4.6 MB (overfetch 0.05) for an archive size of 4.4 MB"
  exit 0
fi
for p in 25 50 75 100; do printf "\r fetching chunks %d%% |####|" $p >&2; sleep 0.3; done; echo >&2
cp "$SYNTH_PMTILES" "$out"
