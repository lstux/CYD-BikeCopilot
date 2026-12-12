#!/usr/bin/env bash
# Assemble le site GitHub Pages dans _site/ : pages Markdown + page de flash en ligne (ESP Web Tools).
# Repris de MecanumDuino / BigFarm. Prérequis : firmwares compilés (voir .github/workflows/pages.yml),
# npm et le paquet Python « markdown ».
set -euo pipefail
cd "$(dirname "$0")/.."
core="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}"
version="${FW_VERSION:-$(date -u +%Y.%m.%d)-$(git rev-parse --short HEAD 2>/dev/null || echo local)}"

python3 tools/site/build.py _site

tmp="$(mktemp -d)"
npm install --prefix "$tmp" --no-save --ignore-scripts --no-fund --no-audit --loglevel=error esp-web-tools@10.5.2 >/dev/null
cp -r "$tmp/node_modules/esp-web-tools/dist/web" _site/flash/esp-web-tools
cp "$tmp/node_modules/esp-web-tools/LICENSE" _site/flash/esp-web-tools/LICENSE 2>/dev/null || true
rm -rf "${tmp:?}"

# boot_app0.bin (otadata initialisée) : fourni par le framework Arduino
boot_app0="$(find "$core/packages" -path '*/tools/partitions/boot_app0.bin' 2>/dev/null | head -n1 || true)"

# Arguments : dossier de build PlatformIO, dossier du site, nom affiché, famille de puce.
# Parties séparées (bootloader, table, otadata, appli) : une mise à jour sans effacement
# conserve la NVS (réglages). Les adresses sont lues dans partitions.bin.
flash() {
  local build="$1" out="_site/flash/$2"
  if [ ! -f "$build/firmware.bin" ]; then echo "::warning::$build/firmware.bin absent : $3 non publié"; return; fi
  mkdir -p "$out"
  cp "$build/bootloader.bin" "$build/partitions.bin" "$build/firmware.bin" "$out/"
  BOOT_APP0="$boot_app0" python3 tools/site/manifest.py "$out" "$3" "$4" "$version"
  echo "$3 : version $version"
}
flash ONX2432G028/.pio/build/dashboard onx2432g028 "BikeCopilot - ONX2432G028" ESP32-S3
flash CYD/.pio/build/dashboard cyd "BikeCopilot - CYD ESP32-2432S028" ESP32
flash Lilygo-T4/.pio/build/dashboard-ble t4-ble "BikeCopilot - LilyGO T4 (BLE)" ESP32
flash Lilygo-T4/.pio/build/dashboard t4-wifi "BikeCopilot - LilyGO T4 (Wi-Fi)" ESP32
echo "Site prêt dans _site/"
