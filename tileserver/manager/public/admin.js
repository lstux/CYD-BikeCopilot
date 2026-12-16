// Page admin du serveur de tuiles : zones (rectangles, redimensionnables) sur une carte Leaflet, base mondiale,
// estimation, téléchargement, aperçu.
'use strict';
(() => {
  const $ = (id) => document.getElementById(id);
  let S = null;            // dernier état du serveur (/api/state)
  let zones = [];          // [{name, bbox:[w,s,e,n]}]
  let world = true;        // base mondiale (zooms 0 à 6)
  const layers = [];       // rectangles affichés, dans l'ordre de zones
  let sel = -1;            // zone en cours de modification (poignées), -1 : aucune
  let preview = 'none', overlay = null, polling = null;

  // ---------- carte ----------
  const map = L.map('map', { zoomControl: true }).setView([46.6, 2.4], 6);
  L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png', {
    maxZoom: 19, attribution: '© <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a>',
  }).addTo(map);
  const builtLayer = L.layerGroup().addTo(map); // contour de ce qui est déjà téléchargé

  const fmtBytes = (b) => b == null ? '?' : b >= 1e9 ? (b / 1e9).toFixed(2) + ' Go' : b >= 1e6
    ? (b / 1e6).toFixed(1) + ' Mo' : Math.max(1, Math.round(b / 1e3)) + ' ko';
  function km(b) {
    const [w, s, e, n] = b;
    const kx = 111.32 * Math.cos(((s + n) / 2) * Math.PI / 180);
    return Math.round((e - w) * kx) + ' × ' + Math.round((n - s) * 110.57) + ' km';
  }
  const boundsOf = (b) => L.latLngBounds([b[1], b[0]], [b[3], b[2]]);
  const bboxOf = (bd) => [bd.getWest(), bd.getSouth(), bd.getEast(), bd.getNorth()].map((v) => Math.round(v * 1e5) / 1e5);

  function drawZones() {
    layers.forEach((l) => l.remove());
    layers.length = 0;
    zones.forEach((z, i) => {
      const r = L.rectangle(boundsOf(z.bbox), { color: i === sel ? '#ffbd5e' : '#3fb0f0', weight: 2, fillOpacity: 0.08 })
        .bindTooltip(z.name, { sticky: true }).addTo(map);
      r.on('click', (e) => { L.DomEvent.stopPropagation(e); select(i); });
      layers.push(r);
    });
    const ul = $('zones');
    ul.innerHTML = '';
    if (!zones.length) {
      ul.innerHTML = '<li class="empty">Aucune zone pour l’instant.</li>';
    }
    zones.forEach((z, i) => {
      const li = document.createElement('li');
      const inp = document.createElement('input');
      inp.value = z.name;
      inp.maxLength = 60;
      inp.onchange = () => { z.name = inp.value.trim() || 'Zone ' + (i + 1); save(); };
      inp.onfocus = () => select(i, true);
      const k = document.createElement('span');
      k.className = 'km';
      k.textContent = km(z.bbox);
      const go = Object.assign(document.createElement('button'), { className: 'icon', title: 'Voir', textContent: '⌖' });
      go.onclick = () => { map.fitBounds(boundsOf(z.bbox), { padding: [20, 20] }); select(i); };
      const del = Object.assign(document.createElement('button'), { className: 'icon', title: 'Supprimer', textContent: '✕' });
      del.onclick = () => { sel = -1; zones.splice(i, 1); drawZones(); save(); };
      li.append(inp, k, go, del);
      li.classList.toggle('sel', i === sel);
      ul.appendChild(li);
    });
    drawHandles();
  }

  // ---------- redimensionner, déplacer (poignées sur la zone choisie) ----------
  const handles = L.layerGroup().addTo(map);
  const clampLat = (v) => Math.max(-85, Math.min(85, v)), clampLng = (v) => Math.max(-180, Math.min(180, v));

  function select(i, fromList) {
    if (i === sel) return;
    sel = i;
    layers.forEach((l, j) => l.setStyle({ color: j === sel ? '#ffbd5e' : '#3fb0f0' }));
    document.querySelectorAll('#zones li').forEach((li, j) => li.classList.toggle('sel', j === sel));
    drawHandles();
    if (!fromList && i >= 0) focusZone(i);
  }
  let drewAt = 0; // le clic qui suit le tracé d'une zone ne doit pas la désélectionner
  map.on('click', () => { if (!drawing && Date.now() - drewAt > 500) select(-1); });
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape') select(-1); });

  // Huit poignées (coins, milieux des côtés) et une au centre pour déplacer. Pendant le glissement le rectangle
  // suit ; au lâcher la zone est enregistrée.
  function drawHandles() {
    handles.clearLayers();
    if (sel < 0 || !zones[sel]) return;
    const z = zones[sel], r = layers[sel];
    const roles = [];
    for (const dx of [-1, 0, 1]) for (const dy of [-1, 0, 1]) roles.push([dx, dy]);
    const markers = roles.map(([dx, dy]) => {
      const center = !dx && !dy;
      const m = L.marker([0, 0], {
        draggable: true, keyboard: false,
        icon: L.divIcon({ className: center ? 'handle move' : 'handle', html: center ? '✥' : '',
          iconSize: center ? [22, 22] : [12, 12] }),
      }).addTo(handles);
      let start = null;
      m.on('dragstart', () => { start = { ll: m.getLatLng(), b: z.bbox.slice() }; map.closePopup(); });
      m.on('drag', () => {
        const ll = m.getLatLng();
        let [w, s, e, n] = start.b;
        if (center) {
          const dLng = Math.max(-180 - w, Math.min(180 - e, ll.lng - start.ll.lng));
          const dLat = Math.max(-85 - s, Math.min(85 - n, ll.lat - start.ll.lat));
          w += dLng; e += dLng; s += dLat; n += dLat;
        } else {
          if (dx < 0) w = clampLng(ll.lng); else if (dx > 0) e = clampLng(ll.lng);
          if (dy < 0) s = clampLat(ll.lat); else if (dy > 0) n = clampLat(ll.lat);
        }
        const b = L.latLngBounds([s, w], [n, e]);
        r.setBounds(b);
        place(b, m);
        const k = document.querySelectorAll('#zones .km')[sel];
        if (k) k.textContent = km(bboxOf(b));
      });
      m.on('dragend', () => {
        const b = bboxOf(r.getBounds());
        if (b[2] - b[0] < 1e-3 || b[3] - b[1] < 1e-3) { drawZones(); return; } // aplatie : on garde l'ancienne
        z.bbox = b;
        drawZones();
        save();
      });
      m.on('click', (e) => L.DomEvent.stopPropagation(e));
      return { m, dx, dy };
    });
    // place les poignées sur les bords de b (sauf celle qu'on tient)
    function place(b, held) {
      const lat = { '-1': b.getSouth(), 0: (b.getSouth() + b.getNorth()) / 2, 1: b.getNorth() };
      const lng = { '-1': b.getWest(), 0: (b.getWest() + b.getEast()) / 2, 1: b.getEast() };
      markers.forEach(({ m, dx, dy }) => { if (m !== held) m.setLatLng([lat[dy], lng[dx]]); });
    }
    place(boundsOf(z.bbox), null);
  }

  function focusZone(i) {
    const inp = $('zones').querySelectorAll('input')[i];
    if (inp) inp.focus();
  }

  function drawBuilt() {
    builtLayer.clearLayers();
    const m = S && S.map;
    if (!m || !m.bboxes) return;
    m.bboxes.forEach((b) => L.rectangle(boundsOf(b), { color: '#4cc38a', weight: 1, dashArray: '4 4', fill: false,
      interactive: false }).addTo(builtLayer));
  }

  // ---------- tracer un rectangle (souris ou doigt) ----------
  let drawing = false, start = null, tmp = null;
  const el = map.getContainer();
  function setDrawing(on) {
    drawing = on;
    el.classList.toggle('drawing', on);
    $('draw').classList.toggle('on', on);
    $('draw').textContent = on ? 'Glisse sur la carte… (annuler)' : '✏️ Tracer une zone';
    if (on) map.dragging.disable(); else map.dragging.enable();
  }
  const ptOf = (e) => {
    const r = el.getBoundingClientRect();
    return map.containerPointToLatLng(L.point(e.clientX - r.left, e.clientY - r.top));
  };
  el.addEventListener('pointerdown', (e) => {
    if (!drawing || e.button > 0 || e.target.closest('.leaflet-control')) return;
    start = ptOf(e);
    tmp = L.rectangle(L.latLngBounds(start, start), { color: '#ffbd5e', weight: 2, fillOpacity: 0.1 }).addTo(map);
    el.setPointerCapture(e.pointerId);
    e.preventDefault();
  });
  el.addEventListener('pointermove', (e) => {
    if (drawing && start && tmp) tmp.setBounds(L.latLngBounds(start, ptOf(e)));
  });
  el.addEventListener('pointerup', (e) => {
    if (!drawing || !start) return;
    drewAt = Date.now();
    const b = L.latLngBounds(start, ptOf(e));
    tmp.remove();
    tmp = null;
    start = null;
    setDrawing(false);
    const p1 = map.latLngToContainerPoint(b.getSouthWest()), p2 = map.latLngToContainerPoint(b.getNorthEast());
    if (Math.abs(p1.x - p2.x) < 12 || Math.abs(p1.y - p2.y) < 12) return; // simple clic : rien
    addZone(bboxOf(b));
  });
  $('draw').onclick = () => setDrawing(!drawing);
  $('addView').onclick = () => addZone(bboxOf(map.getBounds()));

  function addZone(bbox) {
    bbox = [clampLng(bbox[0]), clampLat(bbox[1]), clampLng(bbox[2]), clampLat(bbox[3])];
    zones.push({ name: 'Zone ' + (zones.length + 1), bbox });
    sel = zones.length - 1;
    drawZones();
    save();
    setTimeout(() => focusZone(zones.length - 1), 0);
  }

  // surface des zones en degrés carrés (≈ 100 à 200 Mo par degré carré au zoom 15 en zone dense)
  const area = () => zones.reduce((a, z) => a + (z.bbox[2] - z.bbox[0]) * (z.bbox[3] - z.bbox[1]), 0);
  const BIG_AREA = 15;

  // ---------- serveur ----------
  async function call(method, url, data) {
    const r = await fetch(url, { method, headers: { 'Content-Type': 'application/json' },
      body: data ? JSON.stringify(data) : undefined });
    const j = await r.json().catch(() => ({}));
    if (!r.ok) throw new Error(j.error || 'erreur ' + r.status);
    return j;
  }
  async function save() {
    try {
      apply(await call('PUT', 'api/zones', { zones, world }), false);
    } catch (e) { alert(e.message); }
  }
  $('world').onchange = () => { world = $('world').checked; save(); };

  function changedSinceBuild() {
    const m = S && S.map;
    if (!m) return zones.length > 0 || world;
    return JSON.stringify(m.bboxes || []) !== JSON.stringify(zones.map((z) => z.bbox)) || !!m.world !== world;
  }

  function apply(st, takeZones) {
    S = st;
    if (takeZones) {
      zones = st.zones.map((z) => ({ name: z.name, bbox: z.bbox }));
      world = st.world;
      $('world').checked = world;
      drawZones();
      if (zones.length) {
        let b = boundsOf(zones[0].bbox);
        zones.forEach((z) => b.extend(boundsOf(z.bbox)));
        map.fitBounds(b, { padding: [20, 20] });
      }
    }
    drawBuilt();
    const j = st.job, running = j.state === 'running';
    // état général
    const pill = $('status');
    if (running) { pill.textContent = j.kind === 'build' ? 'Téléchargement…' : 'Estimation…'; pill.className = 'pill warn'; }
    else if (!st.map) { pill.textContent = 'Pas de carte'; pill.className = 'pill warn'; }
    else if (!st.tiles.ready) { pill.textContent = 'Démarrage…'; pill.className = 'pill warn'; }
    else if (changedSinceBuild()) { pill.textContent = 'Carte à mettre à jour'; pill.className = 'pill warn'; }
    else { pill.textContent = 'Tuiles disponibles'; pill.className = 'pill ok'; }
    // carte téléchargée
    if (st.map) {
      const m = st.map;
      $('mapinfo').innerHTML = 'Carte du <b>' + m.date + '</b> · ' + fmtBytes(m.bytes) +
        (m.world ? ' · monde jusqu’au zoom ' + st.worldMaxzoom : '') +
        '<br>' + m.zones.length + ' zone' + (m.zones.length > 1 ? 's' : '') + ' jusqu’au zoom ' + m.maxzoom +
        (m.zones.length ? ' : ' + m.zones.map(esc).join(', ') : '') +
        (changedSinceBuild() ? '<br><span class="warn">Les zones ont changé : clique sur « Mettre à jour ».</span>' : '');
      $('build').textContent = 'Mettre à jour la carte';
    } else {
      $('mapinfo').textContent = 'Pas encore de carte : ajoute une zone (ou coche la base mondiale) puis « Télécharger ».';
      $('build').textContent = 'Télécharger';
    }
    $('build').disabled = running || !(zones.length || world);
    $('estimate').disabled = running || !(zones.length || world);
    // opération en cours / terminée
    $('job').hidden = !(running || j.state === 'error');
    $('step').textContent = running ? (j.step || '…') + (j.progress != null ? ' — ' + j.progress + ' %' : '')
      : j.state === 'error' ? 'Échec : ' + j.error : '';
    $('cancel').hidden = !running;
    const bar = $('bar').parentElement;
    bar.classList.toggle('busy', running && j.progress == null);
    $('bar').style.width = j.progress != null ? j.progress + '%' : '';
    $('log').textContent = (j.log || []).join('\n');
    let res = '';
    if (j.state === 'done' && j.kind === 'estimate' && j.result)
      res = 'Estimation : ' + (j.result.tiles != null ? j.result.tiles.toLocaleString('fr') + ' tuiles vectorielles, ' : '') +
        '≈ ' + fmtBytes(j.result.bytes) + ' à télécharger (carte du ' + j.result.date + ')' +
        ((j.result.parts || []).length > 1 ? ' : ' + j.result.parts.map((p) => p.what + ' ' + fmtBytes(p.bytes)).join(', ') : '') + '.';
    if (j.state === 'done' && j.kind === 'build') res = 'Carte prête ✓';
    $('result').textContent = res;
    if (overlay && st.map && st.tiles.ready && !overlay._bcReady) { overlay._bcReady = true; overlay.redraw(); }
    schedule(running ? 1000 : 5000);
  }

  const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));

  async function refresh(first) {
    try {
      apply(await call('GET', 'api/state'), first);
    } catch (e) {
      $('status').textContent = 'Serveur injoignable';
      $('status').className = 'pill err';
      schedule(5000);
    }
  }
  function schedule(ms) {
    clearTimeout(polling);
    polling = setTimeout(() => refresh(false), ms);
  }

  $('estimate').onclick = async () => { try { apply(await call('POST', 'api/estimate'), false); } catch (e) { alert(e.message); } };
  $('build').onclick = async () => {
    if (area() > BIG_AREA && !confirm('Zones étendues (' + Math.round(area()) + ' degrés carrés) : ça peut faire plusieurs Go. ' +
      '« Estimer la taille » le dit avant de télécharger. Télécharger quand même ?')) return;
    try {
      const was = !!(S && S.map);
      apply(await call('POST', 'api/build'), false);
      if (was) setPreview(preview); // nouvelle carte : l'aperçu se recharge
    } catch (e) { alert(e.message); }
  };
  $('cancel').onclick = () => call('POST', 'api/cancel').catch(() => {});

  // ---------- aperçu ----------
  function setPreview(v) {
    preview = v;
    document.querySelectorAll('#preview button').forEach((b) => b.classList.toggle('on', b.dataset.v === v));
    if (overlay) { overlay.remove(); overlay = null; }
    if (v === 'none') return;
    overlay = L.tileLayer('styles/bikecopilot-' + v + '/{z}/{x}/{y}.png?t=' + Date.now(), {
      maxZoom: 19, maxNativeZoom: 17, minZoom: 5, attribution: 'Protomaps',
    }).addTo(map);
    if (S && S.map && S.map.bboxes && S.map.bboxes.length) {
      const b = boundsOf(S.map.bboxes[0]);
      S.map.bboxes.forEach((x) => b.extend(boundsOf(x)));
      if (!map.getBounds().intersects(b)) map.fitBounds(b);
    }
  }
  document.querySelectorAll('#preview button').forEach((b) => { b.onclick = () => setPreview(b.dataset.v); });

  // ---------- adresse pour les cartes ----------
  const base = location.origin;
  $('url').textContent = base;
  $('mkcmd').textContent = 'python3 OSM-tiles/make_tiles.py --gpx route.gpx --zoom 13 14 15 16 17 --server ' + base;
  $('localWarn').hidden = !/^(localhost|127\.|\[::1\])/.test(location.hostname);
  $('copyUrl').onclick = async () => {
    try { await navigator.clipboard.writeText(base); $('copyUrl').textContent = 'Copié ✓'; }
    catch { const r = document.createRange(); r.selectNode($('url')); getSelection().removeAllRanges(); getSelection().addRange(r); }
    setTimeout(() => { $('copyUrl').textContent = 'Copier'; }, 1500);
  };

  refresh(true);
})();
