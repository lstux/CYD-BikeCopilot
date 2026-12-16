#!/bin/bash
# Image BikeCopilot : écran virtuel pour le rendu de TileServer GL (comme l'image d'origine), puis le gestionnaire,
# qui lance lui-même TileServer GL quand une carte existe.
if [ -e /tmp/.X99-lock ]; then rm -f /tmp/.X99-lock; fi
export DISPLAY=:99
Xvfb "${DISPLAY}" -nolisten unix 2> >(grep -vE "(Could not resolve keysym|XKEYBOARD keymap compiler|xkbcomp are not fatal)" >&2) &
exec node /opt/bikecopilot/manager/server.js "$@"
