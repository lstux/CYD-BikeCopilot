"""Petit fichier PMTiles inventé (schéma Protomaps v4), pour essayer les styles sans télécharger de carte.

  pip install mapbox-vector-tile pmtiles
  python3 tileserver/test/synth_pmtiles.py tileserver/data/region.pmtiles

Un quartier imaginaire autour de (47.47 N, 0.55 O) aux zooms 12 à 15 : rivière, parc, bois, bâtiments,
autoroute, route principale, rues, chemin, nom de ville. Sert à vérifier que TileServer GL rend les styles.
"""
import gzip
import json
import math
import sys

import mapbox_vector_tile
from pmtiles.tile import Compression, TileType, zxy_to_tileid
from pmtiles.writer import Writer

LAT0, LON0 = 47.47, -0.55
EXT = 4096


def world(lat, lon, z):
    n = 2 ** z
    x = (lon + 180) / 360 * n
    y = (1 - math.asinh(math.tan(math.radians(lat))) / math.pi) / 2 * n
    return x, y


def m2deg(dx, dy):  # mètres -> degrés autour du centre
    return dy / 111320.0, dx / (111320.0 * math.cos(math.radians(LAT0)))


def P(dx, dy):
    dlat, dlon = m2deg(dx, dy)
    return LAT0 + dlat, LON0 + dlon


FEATURES = {
    "earth": [({"kind": "earth"}, "poly", [P(-6000, -6000), P(6000, -6000), P(6000, 6000), P(-6000, 6000)])],
    "water": [({"kind": "water", "name": "Maine"}, "poly",
               [P(-6000, -400), P(6000, -150), P(6000, 50), P(-6000, -200)])],
    "landuse": [({"kind": "park", "name": "Jardin"}, "poly", [P(200, 300), P(700, 300), P(700, 700), P(200, 700)]),
                ({"kind": "wood"}, "poly", [P(-1500, 600), P(-700, 600), P(-700, 1300), P(-1500, 1300)])],
    "buildings": [({"kind": "building"}, "poly", [P(-300 + 60 * i, 300), P(-260 + 60 * i, 300),
                                                 P(-260 + 60 * i, 360), P(-300 + 60 * i, 360)]) for i in range(8)],
    "roads": [({"kind": "highway", "kind_detail": "motorway", "min_zoom": 5, "name": "A11"}, "line",
               [P(-6000, 2500), P(6000, 1800)]),
              ({"kind": "major_road", "kind_detail": "primary", "min_zoom": 8, "name": "Boulevard Foch"}, "line",
               [P(-6000, 150), P(6000, 250)]),
              ({"kind": "major_road", "kind_detail": "secondary", "min_zoom": 9, "name": "Avenue Pasteur"}, "line",
               [P(0, -6000), P(0, 6000)]),
              ({"kind": "minor_road", "kind_detail": "residential", "min_zoom": 12, "name": "Rue des Lilas"}, "line",
               [P(-800, 400), P(800, 450)]),
              ({"kind": "minor_road", "kind_detail": "residential", "min_zoom": 12, "name": "Rue Haute"}, "line",
               [P(-400, -100), P(-400, 1200)]),
              ({"kind": "minor_road", "kind_detail": "service", "min_zoom": 13}, "line",
               [P(-300, 380), P(200, 390)]),
              ({"kind": "path", "kind_detail": "cycleway", "min_zoom": 13, "name": "Loire à vélo"}, "line",
               [P(-3000, -500), P(3000, -300)])],
    "places": [({"kind": "locality", "name": "Belleville", "min_zoom": 8, "population_rank": 10}, "point",
                [P(300, 900)])],
}


def tile(z, x, y):
    layers = []
    for name, feats in FEATURES.items():
        out = []
        for props, kind, pts in feats:
            q = []
            for lat, lon in pts:
                wx, wy = world(lat, lon, z)
                q.append(((wx - x) * EXT, (1 - (wy - y)) * EXT))  # y vers le haut pour mapbox_vector_tile
            if kind == "poly":
                geom = {"type": "Polygon", "coordinates": [q + [q[0]]]}
            elif kind == "line":
                geom = {"type": "LineString", "coordinates": q}
            else:
                geom = {"type": "Point", "coordinates": q[0]}
            out.append({"geometry": geom, "properties": props})
        layers.append({"name": name, "features": out})
    return mapbox_vector_tile.encode(layers, default_options={"extents": EXT, "on_invalid_geometry": None})


def main():
    path = sys.argv[1]
    tiles = []
    for z in range(12, 16):
        cx, cy = world(LAT0, LON0, z)
        r = 1 if z < 15 else 2
        for x in range(int(cx) - r, int(cx) + r + 1):
            for y in range(int(cy) - r, int(cy) + r + 1):
                tiles.append((zxy_to_tileid(z, x, y), gzip.compress(tile(z, x, y))))
    tiles.sort()
    with open(path, "wb") as f:
        w = Writer(f)
        for tid, data in tiles:
            w.write_tile(tid, data)
        lat_d, lon_d = m2deg(6000, 6000)
        w.finalize(
            {"tile_type": TileType.MVT, "tile_compression": Compression.GZIP, "min_zoom": 12, "max_zoom": 15,
             "min_lon_e7": int((LON0 - lon_d) * 1e7), "min_lat_e7": int((LAT0 - lat_d) * 1e7),
             "max_lon_e7": int((LON0 + lon_d) * 1e7), "max_lat_e7": int((LAT0 + lat_d) * 1e7),
             "center_zoom": 14, "center_lon_e7": int(LON0 * 1e7), "center_lat_e7": int(LAT0 * 1e7)},
            {"vector_layers": [{"id": k, "fields": {}} for k in FEATURES], "attribution": "test"},
        )
    print("%s : %d tuiles" % (path, len(tiles)))


if __name__ == "__main__":
    main()
