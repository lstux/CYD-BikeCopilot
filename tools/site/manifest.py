#!/usr/bin/env python3
"""Écrit le manifest ESP Web Tools d'un firmware à partir de sa table de partitions.

Usage : manifest.py <dossier> <nom> <famille de puce> <version>
Le dossier contient bootloader.bin, partitions.bin et firmware.bin. Si la table a une
partition otadata et que BOOT_APP0 (variable d'environnement) désigne boot_app0.bin, il est
copié et flashé dessus : l'appareil redémarre alors sur la première appli (ota_0).
"""
import hashlib, json, os, shutil, struct, sys

out, name, chip, version = sys.argv[1:5]
table = open(os.path.join(out, "partitions.bin"), "rb").read()

app = otadata = None
for i in range(0, len(table), 32):
    entry = table[i:i + 32]
    if len(entry) < 32 or entry[:2] != b"\xaa\x50":  # fin de table (0xFF) ou somme MD5 (0xEBEB)
        break
    ptype, subtype, offset = entry[2], entry[3], struct.unpack_from("<I", entry, 4)[0]
    if ptype == 0 and app is None:  # première appli : factory ou ota_0
        app = offset
    elif ptype == 1 and subtype == 0:  # data / ota
        otadata = offset
if app is None:
    sys.exit(f"{out}/partitions.bin : aucune partition d'application")

# ESP32-S3 : bootloader à 0x0 (0x1000 sur l'ESP32 d'origine), table à 0x8000
parts = [{"path": "bootloader.bin", "offset": 0x1000 if chip == "ESP32" else 0},
         {"path": "partitions.bin", "offset": 0x8000}]
boot_app0 = os.environ.get("BOOT_APP0")
if otadata is not None:
    if not boot_app0 or not os.path.isfile(boot_app0):
        sys.exit("table avec otadata mais boot_app0.bin introuvable")
    shutil.copy(boot_app0, os.path.join(out, "boot_app0.bin"))
    parts.append({"path": "boot_app0.bin", "offset": otadata})
parts.append({"path": "firmware.bin", "offset": app})

fw = open(os.path.join(out, "firmware.bin"), "rb").read()
manifest = {
    "name": name,
    "version": version,
    "ota": {"path": "firmware.bin", "md5": hashlib.md5(fw).hexdigest(), "size": len(fw)},
    "new_install_prompt_erase": True,
    "builds": [{"chipFamily": chip, "parts": parts}],
}
json.dump(manifest, open(os.path.join(out, "manifest.json"), "w", encoding="utf-8"), indent=2, ensure_ascii=False)
print(", ".join(f'{p["path"]}@0x{p["offset"]:x}' for p in parts))
