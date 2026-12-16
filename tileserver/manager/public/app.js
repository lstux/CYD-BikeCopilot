// Interface du serveur de tuiles : zones (rectangles) sur une carte Leaflet, estimation, téléchargement, aperçu.
'use strict';
(() => {
  const $ = (id) => document.getElementById(id);
  let S = null;            // dernier état du serveur (/api/state)
  let zones = [];          // [{name, bbox:[w,s,e,n]}]
  let maxzoom = 15;
  const layers = [];       // rectangles affichés, dans l'ordre de zones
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
      const r = L.rectangle(boundsOf(z.bbox), { color: '#3fb0f0', weight: 2, fillOpacity: 0.08 })
        .bindTooltip(z.name, { sticky: true }).addTo(map);
      r.on('click', () => focusZone(i));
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
      const k = document.createElement('span');
      k.className = 'km';
      k.textContent = km(z.bbox);
      const go = Object.assign(document.createElement('button'), { className: 'icon', title: 'Voir', textContent: '⌖' });
      go.onclick = () => map.fitBounds(boundsOf(z.bbox), { padding: [20, 20] });
      const del = Object.assign(document.createElement('button'), { className: 'icon', title: 'Supprimer', textContent: '✕' });
      del.onclick = () => { zones.splice(i, 1); drawZones(); save(); };
      li.append(inp, k, go, del);
      ul.appendChild(li);
    });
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
    if (bbox[2] - bbox[0] > 10 || bbox[3] - bbox[1] > 10) {
      alert('Zone trop grande (10° de côté au plus) : zoome davantage.');
      return;
    }
    zones.push({ name: 'Zone ' + (zones.length + 1), bbox });
    drawZones();
    save();
    setTimeout(() => focusZone(zones.length - 1), 0);
  }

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
      apply(await call('PUT', 'api/zones', { zones, maxzoom }), false);
    } catch (e) { alert(e.message); }
  }
  $('maxzoom').onchange = () => { maxzoom = parseInt($('maxzoom').value, 10); save(); };

  function changedSinceBuild() {
    const m = S && S.map;
    if (!m) return zones.length > 0;
    return JSON.stringify(m.bboxes || []) !== JSON.stringify(zones.map((z) => z.bbox)) || m.maxzoom !== maxzoom;
  }

  function apply(st, takeZones) {
    S = st;
    if (takeZones) {
      zones = st.zones.map((z) => ({ name: z.name, bbox: z.bbox }));
      maxzoom = st.maxzoom;
      $('maxzoom').value = String(maxzoom);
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
      $('mapinfo').innerHTML = 'Carte du <b>' + m.date + '</b> · ' + fmtBytes(m.bytes) + ' · zoom ≤ ' + m.maxzoom +
        '<br>' + m.zones.length + ' zone' + (m.zones.length > 1 ? 's' : '') + ' : ' + m.zones.map(esc).join(', ') +
        (changedSinceBuild() ? '<br><span class="warn">Les zones ont changé : clique sur « Mettre à jour ».</span>' : '');
      $('build').textContent = 'Mettre à jour la carte';
    } else {
      $('mapinfo').textContent = 'Pas encore de carte : ajoute une zone puis « Télécharger ».';
      $('build').textContent = 'Télécharger';
    }
    $('build').disabled = running || !zones.length;
    $('estimate').disabled = running || !zones.length;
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
        '≈ ' + fmtBytes(j.result.bytes) + ' à télécharger (carte du ' + j.result.date + ').';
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
