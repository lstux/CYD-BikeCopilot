// Génère styles/bikecopilot-dark.json et styles/bikecopilot-light.json à partir du style Protomaps
// (@protomaps/basemaps) avec les couleurs des thèmes de OSM-tiles/make_tiles.py.
//   cd tileserver && npm install && node make_styles.mjs
// Les styles produits sont dans le dépôt : il n'est utile de relancer ce script que pour changer les couleurs.
//
// Adapté au rendu en tuiles 256 px pour un petit écran : traits plus épais, pas d'icônes (pas de sprite),
// une seule police (Noto Sans Regular, fournie avec TileServer GL), noms en français.
import { layers } from "@protomaps/basemaps";
import { writeFileSync } from "node:fs";

// Couleurs : celles de make_tiles.py (_DARK / _LIGHT), rangées dans les cases du style Protomaps
const THEMES = {
  dark: {
    bg: "#0b1017", water: "#0c2a55", park: "#0f2a20", wood: "#0d3322", scrub: "#112a1f", farm: "#0d151a",
    urban: "#0e141c", industrial: "#141320", hospital: "#161320", school: "#181320", sand: "#1b232d",
    buildings: "#1b232d", buildingsLine: "#34424f", pedestrian: "#1b232d", runway: "#34424f",
    highway: "#ff6f98", major: "#ffbd5e", minor: "#a5c4d8", service: "#5f7587", other: "#b87c72",
    casing: "#0b1017", tunnel: "#34424f", rail: "#6d8294", boundaries: "#4d6272",
    label: "#ecf3f9", labelHalo: "#0b1017", labelDim: "#a5b4c2", water_label: "#5c9bff",
  },
  light: {
    bg: "#ecedf0", water: "#8cc0ea", park: "#c4e0bd", wood: "#a8cfa2", scrub: "#c6d9b0", farm: "#e9ede6",
    urban: "#e0e3e8", industrial: "#e4dfe8", hospital: "#eadfe0", school: "#ecdcdc", sand: "#e8ebe3",
    buildings: "#bfc4cc", buildingsLine: "#8d96a3", pedestrian: "#e0e3e8", runway: "#8d96a3",
    highway: "#c8205f", major: "#ee8a12", minor: "#27506f", service: "#7d8c9a", other: "#d0604f",
    casing: "#ecedf0", tunnel: "#aab0ba", rail: "#50606e", boundaries: "#7d8c9a",
    label: "#0c121a", labelHalo: "#f6f9fb", labelDim: "#3a4756", water_label: "#2450e0",
  },
};

function flavor(c) {
  const lc = { grassland: c.park, barren: c.sand, urban_area: c.urban, farmland: c.farm, glacier: c.urban,
    scrub: c.scrub, forest: c.wood };
  const f = {
    background: c.bg, earth: c.bg, park_a: c.park, park_b: c.park, hospital: c.hospital,
    industrial: c.industrial, school: c.school, wood_a: c.wood, wood_b: c.wood, pedestrian: c.pedestrian,
    scrub_a: c.scrub, scrub_b: c.scrub, glacier: c.urban, sand: c.sand, beach: c.sand, aerodrome: c.urban,
    runway: c.runway, water: c.water, zoo: c.park, military: c.industrial, pier: c.pedestrian,
    buildings: c.buildings,
    other: c.other, minor_service: c.service, minor_a: c.minor, minor_b: c.minor, link: c.major,
    major: c.major, highway: c.highway, railway: c.rail, boundaries: c.boundaries,
    roads_label_minor: c.labelDim, roads_label_minor_halo: c.labelHalo,
    roads_label_major: c.label, roads_label_major_halo: c.labelHalo,
    ocean_label: c.water_label, subplace_label: c.labelDim, subplace_label_halo: c.labelHalo,
    city_label: c.label, city_label_halo: c.labelHalo, state_label: c.labelDim, state_label_halo: c.labelHalo,
    country_label: c.labelDim, address_label: c.labelDim, address_label_halo: c.labelHalo,
    pois: { blue: c.label, green: c.label, lapis: c.label, pink: c.label, red: c.label, slategray: c.label,
      tangerine: c.label, turquoise: c.label },
    landcover: lc,
  };
  for (const k of ["minor_service_casing", "minor_casing", "link_casing", "major_casing_late", "highway_casing_late",
    "major_casing_early", "highway_casing_early", "bridges_other_casing", "bridges_minor_casing",
    "bridges_link_casing", "bridges_major_casing", "bridges_highway_casing",
    "tunnel_other_casing", "tunnel_minor_casing", "tunnel_link_casing", "tunnel_major_casing",
    "tunnel_highway_casing"]) f[k] = c.casing;
  for (const k of ["tunnel_other", "tunnel_minor", "tunnel_link", "tunnel_major", "tunnel_highway"]) f[k] = c.tunnel;
  f.bridges_other = c.other; f.bridges_minor = c.minor; f.bridges_link = c.major; f.bridges_major = c.major;
  f.bridges_highway = c.highway;
  return f;
}

// Épaisseur des traits ×k (2,5) (lisibles sur 2,8″) ; marche aussi dans les expressions « interpolate »
function widen(v, k) {
  if (typeof v === "number") return v * k;
  if (Array.isArray(v) && v[0] === "interpolate")
    return v.map((x, i) => (i >= 3 && i % 2 === 0 && typeof x === "number" ? x * k : x));
  return v;
}

const NAME = ["coalesce", ["get", "name:fr"], ["get", "name"]];

function style(theme) {
  const c = THEMES[theme];
  const out = [];
  for (const l of layers("protomaps", flavor(c), { lang: "fr" })) {
    const lay = l.layout || {};
    if (["pois", "roads_shields", "roads_oneway", "address_label"].includes(l.id)) continue; // icônes, détails
    if (lay["icon-image"]) delete lay["icon-image"];
    if (lay["icon-size"] !== undefined) delete lay["icon-size"];
    if (lay["text-font"]) {
      lay["text-font"] = ["Noto Sans Regular"];
      lay["text-field"] = NAME;
    }
    if (l.type === "line" && l.paint && l.paint["line-width"] !== undefined && l["source-layer"] === "roads")
      l.paint["line-width"] = widen(l.paint["line-width"], 2.5);
    if (l.id === "buildings") l.paint["fill-outline-color"] = c.buildingsLine;
    out.push(l);
  }
  return {
    version: 8,
    name: `BikeCopilot ${theme}`,
    sources: { protomaps: { type: "vector", url: "pmtiles://{protomaps}",
      attribution: "© OpenStreetMap, Protomaps" } },
    glyphs: "{fontstack}/{range}.pbf",
    layers: out,
  };
}

for (const t of Object.keys(THEMES)) {
  writeFileSync(new URL(`./styles/bikecopilot-${t}.json`, import.meta.url), JSON.stringify(style(t), null, 1) + "\n");
  console.log(`styles/bikecopilot-${t}.json`);
}
