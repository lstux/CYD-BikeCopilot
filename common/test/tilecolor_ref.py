"""Tuiles d'essai pour common/test/tilecolor_test.cpp : entrée RGB brute et résultat de OSM-tiles/make_tiles.py.

  python3 common/test/tilecolor_ref.py DOSSIER      (pip install pillow numpy)

Écrit DOSSIER/<nom>.rgb (256x256x3) et DOSSIER/<nom>_<thème>.raw (RGB565 big-endian, make_tiles.py) pour :
  plain : couleurs OSM, mélanges anticrénelés et une couleur inconnue, sans texte ;
  text  : la même chose avec des noms de rue (texte noir, halo blanc), sur le fond et sur une route.
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "OSM-tiles"))
import make_tiles  # noqa: E402


def base_tile():
    im = Image.new("RGB", (256, 256), "#f2efe9")
    d = ImageDraw.Draw(im)
    d.rectangle((10, 10, 90, 70), fill="#aad3df")        # eau
    d.rectangle((150, 20, 240, 90), fill="#add19e")      # bois
    d.rectangle((20, 150, 70, 200), fill="#d9d0c9", outline="#c2b5aa")  # bâtiment
    d.ellipse((180, 160, 230, 210), fill="#cdebb0")      # parc
    d.rectangle((100, 200, 120, 220), fill="#3a7d44")    # couleur inconnue
    big = im.resize((1024, 1024), Image.NEAREST)          # routes anticrénelées : dessin x4 puis réduction
    d = ImageDraw.Draw(big)
    d.line((0, 520, 1024, 470), fill="#ffffff", width=44)  # rue large
    d.line((480, 0, 560, 1024), fill="#fcd6a4", width=36)  # secondaire
    d.line((0, 100, 1024, 900), fill="#f9b29c", width=24)  # primaire
    d.line((700, 1024, 1024, 650), fill="#fa8072", width=6)  # chemin
    return big.resize((256, 256), Image.LANCZOS)


def with_text(im):
    im = im.copy()
    d = ImageDraw.Draw(im)
    try:
        f = ImageFont.truetype("DejaVuSans.ttf", 11)
    except OSError:
        f = ImageFont.load_default()
    d.text((20, 110), "Rue des Lilas", font=f, fill="#000000", stroke_width=2, stroke_fill="#ffffff")
    d.text((150, 118), "Avenue", font=f, fill="#000000", stroke_width=2, stroke_fill="#ffffff")  # sur la rue large
    d.text((160, 230), "Bois Joli", font=f, fill="#3b3b3b", stroke_width=1, stroke_fill="#ffffff")
    return im


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    plain = base_tile()
    for name, im in (("plain", plain), ("text", with_text(plain))):
        with open(os.path.join(out, name + ".rgb"), "wb") as fh:
            fh.write(im.tobytes())
        im.save(os.path.join(out, name + ".png"))
        for th in ("dark", "light", "osm"):
            with open(os.path.join(out, "%s_%s.raw" % (name, th)), "wb") as fh:
                fh.write(make_tiles.to_rgb565_be(im, 16, th))


if __name__ == "__main__":
    main()
