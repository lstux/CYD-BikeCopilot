#!/usr/bin/env python3
"""Envoie des fichiers sur la carte SD d'une carte BikeCopilot par le Wi-Fi (mode « Transfert » de la page
Système de l'ONX2432G028 : serveur web de common/src/sdweb.h). Bibliothèque standard seulement.

Seuls les fichiers absents de la carte, ou de taille différente, sont envoyés.

Usage autonome :
  python3 OSM-tiles/sd_upload.py bikecopilot-onx.local sd/tiles_dark            -> /tiles_dark/...
  python3 OSM-tiles/sd_upload.py 192.168.1.42 mes_traces /routes                -> /routes/...
  python3 OSM-tiles/sd_upload.py bikecopilot-onx.local sd                       -> tout le contenu de sd/ à la racine
  ... --force : tout renvoyer, même ce qui est déjà sur la carte avec la même taille (tuiles regénérées)

make_tiles.py s'en sert avec --upload ADRESSE.
"""
import http.client
import os
import sys
import time
import uuid
import socket
from urllib.parse import quote


_resolved = {}


def _ip(h):
    """Adresse IP du nom (résolue une seule fois : un nom en .local passe par mDNS, parfois lent à chaque requête)."""
    if h not in _resolved:
        try:
            _resolved[h] = socket.getaddrinfo(h, 80, socket.AF_INET, socket.SOCK_STREAM)[0][4][0]
        except OSError:
            _resolved[h] = h
    return _resolved[h]


def _conn(host, timeout=30):
    h, _, p = host.replace("http://", "").rstrip("/").partition(":")
    c = http.client.HTTPConnection(_ip(h), int(p or 80), timeout=timeout)
    c.connect()
    c.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    return c


def _request(host, method, path, body=None, headers=None, retries=3):
    err = None
    for attempt in range(retries):
        c = None
        try:
            c = _conn(host)
            c.request(method, path, body=body, headers=headers or {})
            r = c.getresponse()
            data = r.read()
            if r.status != 200:
                raise IOError("HTTP %d : %s" % (r.status, data.decode(errors="replace")[:80]))
            return data
        except (OSError, http.client.HTTPException) as e:
            err = e
            time.sleep(0.5 * (attempt + 1))
        finally:
            if c:
                c.close()
    raise err


def info(host):
    import json
    return json.loads(_request(host, "GET", "/api/info"))


def remote_sizes(host, paths):
    """Taille de chaque fichier sur la carte (-1 : absent), par lots de 200."""
    out = {}
    for i in range(0, len(paths), 200):
        part = paths[i:i + 200]
        data = _request(host, "POST", "/api/stat", "\n".join(part).encode(), {"Content-Type": "text/plain"})
        for p, v in zip(part, data.decode().split("\n")):
            out[p] = int(v) if v.strip().lstrip("-").isdigit() else -1
    return out


def upload_file(host, local, remote):
    with open(local, "rb") as f:
        content = f.read()
    b = uuid.uuid4().hex
    name = os.path.basename(remote)
    body = (("--%s\r\nContent-Disposition: form-data; name=\"f\"; filename=\"%s\"\r\n"
             "Content-Type: application/octet-stream\r\n\r\n" % (b, name)).encode()
            + content + ("\r\n--%s--\r\n" % b).encode())
    _request(host, "POST", "/upload?path=" + quote(remote, safe="/"), body,
             {"Content-Type": "multipart/form-data; boundary=" + b})
    return len(content)


def sync(host, pairs, label="fichiers", force=False):
    """pairs : liste de (chemin local, chemin sur la carte). Envoie ce qui manque (taille différente), ou tout
    avec force=True. Renvoie (envoyés, déjà là, échecs).
    Attention : toutes les tuiles font 128 Ko ; une tuile regénérée (autre thème) a la même taille : force=True."""
    pairs = [(l, r) for l, r in pairs if os.path.isfile(l)]
    if not pairs:
        return 0, 0, 0
    if force:
        todo = pairs
    else:
        print("%s : vérification de %d fichier(s) sur %s…" % (label, len(pairs), host))
        sizes = remote_sizes(host, [r for _, r in pairs])
        todo = [(l, r) for l, r in pairs if sizes.get(r, -1) != os.path.getsize(l)]
    total = sum(os.path.getsize(l) for l, _ in todo)
    print("%s : %d à envoyer (%.1f Mo), %d déjà présents" % (label, len(todo), total / 1048576, len(pairs) - len(todo)))
    sent = failed = 0
    done = 0
    t0 = time.time()
    for i, (l, r) in enumerate(todo, 1):
        try:
            done += upload_file(host, l, r)
            sent += 1
        except Exception as e:  # noqa: BLE001
            failed += 1
            print("  échec %s : %s" % (r, e))
        if i % 20 == 0 or i == len(todo):
            el = max(time.time() - t0, 0.001)
            speed = done / el
            left = (total - done) / speed if speed else 0
            print("  %d/%d · %.1f/%.1f Mo · %.0f Ko/s · reste %d min"
                  % (i, len(todo), done / 1048576, total / 1048576, speed / 1024, math_ceil(left / 60)))
    return sent, len(pairs) - len(todo), failed


def math_ceil(x):
    return int(x) + (1 if x > int(x) else 0)


def walk(local_dir, remote_dir):
    pairs = []
    for root, _, files in os.walk(local_dir):
        for f in files:
            lp = os.path.join(root, f)
            rel = os.path.relpath(lp, local_dir).replace(os.sep, "/")
            pairs.append((lp, remote_dir.rstrip("/") + "/" + rel))
    return sorted(pairs, key=lambda p: p[1])


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    args = [x for x in sys.argv[1:] if x != "--force"]
    force = "--force" in sys.argv
    if len(args) < 2:
        sys.exit(__doc__)
    host, local = args[0], args[1]
    remote = args[2] if len(args) > 2 else None
    if remote is None:  # sd -> racine ; sd/tiles_dark -> /tiles_dark
        base = os.path.basename(os.path.normpath(local))
        remote = "" if base in ("sd", ".") else "/" + base
    try:
        i = info(host)
        print("Carte : %s, firmware %s, SD %.1f / %.1f Go" % (i["board"], i["version"], i["used"] / 2**30, i["total"] / 2**30))
    except Exception as e:  # noqa: BLE001
        sys.exit("Carte injoignable (%s) : mode Transfert lancé ? même réseau Wi-Fi ? (%s)" % (host, e))
    s, k, f = sync(host, walk(local, remote or "/"), force=force)
    print("fait : %d envoyés, %d déjà présents, %d échecs" % (s, k, f))
    sys.exit(1 if f else 0)


if __name__ == "__main__":
    main()
