// Page client du serveur de tuiles : la carte telle que le serveur la sert (tuiles sombres ou claires), les endroits
// non téléchargés grisés, un bandeau quand on regarde là où le serveur n'a rien.
'use strict';
(() => {
  const $ = (id) => document.getElementById(id);
  let S = null;            // dernier état du serveur (/api/state)
  let built = null;        // carte affichée (builtAt) et serveur prêt ou non : les tuiles sont rechargées s'ils changent
  let theme = 'dark';
  try { theme = localStorage.getItem('bc-theme') === 'light' ? 'light' : 'dark'; } catch {}

  const map = L.map('map', { zoomControl: true, worldCopyJump: true }).setView([46.6, 2.4], 5);
  let tiles = null;
  const mask = L.layerGroup().addTo(map);
  const outlines = L.layerGroup().addTo(map);

  function setTheme(v) {
    theme = v;
    try { localStorage.setItem('bc-theme', v); } catch {}
    document.querySelectorAll('#theme button').forEach((b) => b.classList.toggle('on', b.dataset.v === v));
    drawTiles();
  }
  document.querySelectorAll('#theme button').forEach((b) => { b.onclick = () => setTheme(b.dataset.v); });

  function drawTiles() {
    if (tiles) tiles.remove();
    tiles = null;
    if (!S || !S.map) return;
    tiles = L.tileLayer('styles/bikecopilot-' + theme + '/{z}/{x}/{y}.png?t=' + encodeURIComponent(S.map.builtAt || ''), {
      maxZoom: 19, maxNativeZoom: 17,
      attribution: '© <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a> · Protomaps',
    }).addTo(map);
  }

  // Ce qui n'est couvert par aucune zone, en rectangles disjoints : tranches entre les bords verticaux des zones,
  // et dans chaque tranche les intervalles de latitude libres.
  function uncovered(boxes) {
    const xs = [...new Set([-180, 180].concat(...boxes.map((b) => [b[0], b[2]])))].sort((a, b) => a - b);
    const out = [];
    for (let i = 0; i + 1 < xs.length; i++) {
      const x0 = xs[i], x1 = xs[i + 1];
      const ys = boxes.filter((b) => b[0] <= x0 && b[2] >= x1).map((b) => [b[1], b[3]]).sort((a, b) => a[0] - b[0]);
      let y = -85;
      for (const [s, n] of ys) {
        if (s > y) out.push([x0, y, x1, s]);
        y = Math.max(y, n);
      }
      if (y < 85) out.push([x0, y, x1, 85]);
    }
    return out;
  }

  const boxes = () => (S && S.map && S.map.bboxes) || [];
  const worldHere = () => !!(S && S.map && S.map.world) && map.getZoom() <= S.worldMaxzoom;
  const inBox = (ll, b) => ll.lng >= b[0] && ll.lng <= b[2] && ll.lat >= b[1] && ll.lat <= b[3];

  function drawCoverage() {
    mask.clearLayers();
    outlines.clearLayers();
    if (!S || !S.map) return;
    const rects = uncovered(boxes()).map(([w, s, e, n]) => [[s, w], [s, e], [n, e], [n, w]]);
    L.polygon(rects, { stroke: false, fillColor: '#5b6470', fillOpacity: 0.55, interactive: false }).addTo(mask);
    boxes().forEach((b) => L.rectangle([[b[1], b[0]], [b[3], b[2]]],
      { color: '#3fb0f0', weight: 1, dashArray: '4 4', fill: false, interactive: false }).addTo(outlines));
    update();
  }

  function banner(text, go) {
    $('banner').hidden = !text;
    $('bannerText').textContent = text || '';
    $('bannerGo').hidden = !go;
  }

  function update() {
    const showMask = !worldHere();
    if (showMask && !map.hasLayer(mask)) mask.addTo(map);
    if (!showMask && map.hasLayer(mask)) mask.remove();
    if (!S) return banner('Serveur injoignable.');
    if (!S.map) return banner('Pas encore de carte sur ce serveur : choisis les zones dans la page admin.');
    if (!S.tiles.ready) return banner('Le serveur de tuiles démarre…');
    const c = map.getCenter();
    if (worldHere() || boxes().some((b) => inBox(c, b))) return banner('');
    banner(S.map.world
      ? 'Pas de détails ici : endroit non téléchargé sur le serveur (le monde entier va jusqu’au zoom ' + S.worldMaxzoom + ').'
      : 'Rien ici : endroit non téléchargé sur le serveur.', boxes().length > 0);
  }
  map.on('moveend zoomend', update);

  function fitZones() {
    const b = boxes();
    if (!b.length) return;
    const all = L.latLngBounds([b[0][1], b[0][0]], [b[0][3], b[0][2]]);
    b.forEach((x) => all.extend([[x[1], x[0]], [x[3], x[2]]]));
    map.fitBounds(all, { padding: [20, 20] });
  }
  $('bannerGo').onclick = fitZones;

  async function refresh(first) {
    try {
      const r = await fetch('api/state');
      if (!r.ok) throw new Error();
      S = await r.json();
    } catch {
      S = null;
    }
    const b = S && S.map ? S.map.builtAt + (S.tiles.ready ? ' prêt' : '') : null;
    if (b !== built) {
      built = b;
      drawTiles();
      drawCoverage();
      if (first) {
        if (boxes().length) fitZones(); else if (S && S.map && S.map.world) map.setView([30, 10], 2);
      }
    }
    update();
    setTimeout(() => refresh(false), S && S.map && S.tiles.ready ? 30000 : 5000);
  }

  setTheme(theme);
  refresh(true);
})();
