// Serveur de tuiles BikeCopilot : interface web (choix des zones, téléchargement, aperçu) + TileServer GL.
//
// Un seul port (8080) : les pages (/, /admin, /ui/…) et /api ; tout le reste (/styles/…/{z}/{x}/{y}.png,
// /data/…, /fonts/…) est relayé à TileServer GL, lancé à côté sur 127.0.0.1:8081 quand une carte existe.
// Les zones sont découpées dans la carte du monde Protomaps (données OpenStreetMap) avec `pmtiles extract`,
// jusqu'au zoom 15. Avec la base mondiale, le monde entier est pris jusqu'au zoom 6 et les zones à partir du zoom 7 :
// deux archives disjointes, réunies par `pmtiles merge`. Puis TileServer GL redémarre sur la nouvelle archive.
// Pages : / (carte des tuiles du serveur, pour tout le monde) et /admin (zones, téléchargement).
//
// Aucune dépendance npm : modules de Node seulement. Variables d'environnement (valeurs de l'image Docker) :
//   PORT=8080  DATA_DIR=/data  APP_DIR=/opt/bikecopilot  PMTILES_BIN=pmtiles
//   TILESERVER_CMD='["node","/usr/src/app/"]'  SOURCE_URL (archive du monde imposée, pour les essais)
'use strict';
const http = require('http');
const https = require('https');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const PORT = parseInt(process.env.PORT || '8080', 10);
const TS_PORT = parseInt(process.env.TILESERVER_PORT || '8081', 10);
const DATA = process.env.DATA_DIR || '/data';
const APP = process.env.APP_DIR || '/opt/bikecopilot';
const PMTILES = process.env.PMTILES_BIN || 'pmtiles';
const TS_CMD = JSON.parse(process.env.TILESERVER_CMD || '["node","/usr/src/app/"]');
const PUBLIC = path.join(__dirname, 'public');
const VERSION = '1.1';
const MAXZOOM = 15; // données des zones ; au-delà, TileServer GL agrandit le zoom 15
const WORLD_MAXZOOM = 6; // base mondiale

const F = {
  zones: path.join(DATA, 'zones.json'),
  meta: path.join(DATA, 'map.json'),
  region: path.join(DATA, 'region.geojson'),
  map: path.join(DATA, 'region.pmtiles'),
  tmp: path.join(DATA, 'region.tmp.pmtiles'),
  tmpWorld: path.join(DATA, 'world.tmp.pmtiles'),
  tmpZones: path.join(DATA, 'zones.tmp.pmtiles'),
  dry: path.join(DATA, 'dryrun.pmtiles'),
  config: path.join(DATA, 'config.json'),
};

const readJson = (f, d) => {
  try {
    return JSON.parse(fs.readFileSync(f, 'utf8'));
  } catch {
    return d;
  }
};
const writeJson = (f, v) => {
  fs.writeFileSync(f + '.tmp', JSON.stringify(v, null, 1));
  fs.renameSync(f + '.tmp', f);
};

function loadSettings() {
  const s = readJson(F.zones, {});
  return { zones: Array.isArray(s.zones) ? s.zones : [], world: s.world !== false };
}
let settings = loadSettings(); // { zones: [{name, bbox}], world }
let mapInfo = readJson(F.meta, null); // { date, builtAt, bytes, world, maxzoom, zones, bboxes }
if (mapInfo && !fs.existsSync(F.map)) mapInfo = null;
let job = { kind: null, state: 'idle', step: '', progress: null, log: [], result: null, error: null };
let jobChild = null;

function log(line) {
  line = String(line).trim();
  if (!line) return;
  job.log.push(line);
  if (job.log.length > 200) job.log.splice(0, job.log.length - 200);
  console.log('[' + (job.kind || 'job') + '] ' + line);
}

// ---------- zones ----------

function cleanZones(list) {
  if (!Array.isArray(list)) throw new Error('zones : liste attendue');
  if (list.length > 50) throw new Error('50 zones au plus');
  return list.map((z, i) => {
    const b = (z && z.bbox) || [];
    const [w, s, e, n] = b.map(Number);
    if (![w, s, e, n].every(Number.isFinite) || w >= e || s >= n || w < -180 || e > 180 || s < -85 || n > 85)
      throw new Error('zone ' + (i + 1) + ' : rectangle invalide');
    const name = String((z && z.name) || 'Zone ' + (i + 1)).slice(0, 60);
    const r = (v) => Math.round(v * 1e5) / 1e5;
    return { name, bbox: [r(w), r(s), r(e), r(n)] };
  });
}

function regionGeoJson(zones) {
  return {
    type: 'Feature',
    properties: {},
    geometry: {
      type: 'MultiPolygon',
      coordinates: zones.map((z) => {
        const [w, s, e, n] = z.bbox;
        return [[[w, s], [e, s], [e, n], [w, n], [w, s]]];
      }),
    },
  };
}

// ---------- carte du monde Protomaps : la construction quotidienne la plus récente ----------

function head(url) {
  return new Promise((resolve) => {
    const req = https.request(url, { method: 'HEAD', timeout: 10000 }, (res) => {
      res.resume();
      resolve(res.statusCode);
    });
    req.on('timeout', () => req.destroy());
    req.on('error', () => resolve(0));
    req.end();
  });
}

async function latestSource() {
  if (process.env.SOURCE_URL) return { url: process.env.SOURCE_URL, date: 'essai' };
  for (let i = 0; i < 10; i++) {
    const d = new Date(Date.now() - i * 86400000).toISOString().slice(0, 10).replace(/-/g, '');
    const url = 'https://build.protomaps.com/' + d + '.pmtiles';
    const code = await head(url);
    if (code === 200) return { url, date: d.slice(0, 4) + '-' + d.slice(4, 6) + '-' + d.slice(6) };
    if (code === 0 && i === 0) log('build.protomaps.com ne répond pas, nouvel essai…');
  }
  throw new Error("Carte du monde Protomaps introuvable (pas d'accès à build.protomaps.com ?)");
}

// ---------- pmtiles extract ----------

function runPmtiles(args) {
  return new Promise((resolve, reject) => {
    log(PMTILES + ' ' + args.join(' '));
    const ch = spawn(PMTILES, args, { stdio: ['ignore', 'pipe', 'pipe'] });
    jobChild = ch;
    let out = '';
    const onData = (buf) => {
      const s = buf.toString();
      out += s;
      // barre de progression : des « \r » ; on garde le dernier pourcentage, et les vraies lignes
      for (const part of s.split(/[\r\n]+/)) {
        const m = part.match(/(\d{1,3})\s*%/);
        if (m) job.progress = Math.min(100, parseInt(m[1], 10));
        else log(part);
      }
    };
    ch.stdout.on('data', onData);
    ch.stderr.on('data', onData);
    ch.on('error', (e) => reject(new Error('pmtiles : ' + e.message)));
    ch.on('close', (code, sig) => {
      jobChild = null;
      if (sig) reject(new Error('annulé'));
      else if (code !== 0) reject(new Error('pmtiles a échoué (code ' + code + ')'));
      else resolve(out);
    });
  });
}

function parseSize(s) {
  const m = s.match(/archive size of ([\d.]+)\s*([kMGT]?B)/);
  if (!m) return null;
  const mult = { B: 1, kB: 1e3, MB: 1e6, GB: 1e9, TB: 1e12 }[m[2]] || 1;
  return Math.round(parseFloat(m[1]) * mult);
}

function startJob(kind, fn) {
  if (job.state === 'running') throw new Error('une opération est déjà en cours');
  job = { kind, state: 'running', step: '', progress: null, log: [], result: null, error: null, started: Date.now() };
  fn()
    .then((result) => {
      job.state = 'done';
      job.result = result || null;
      job.finished = Date.now();
    })
    .catch((e) => {
      job.state = 'error';
      job.error = e.message;
      job.finished = Date.now();
      log('erreur : ' + e.message);
    });
}

// Les extractions à faire : [{ what, out, args }] (base mondiale 0-6 puis zones 7-15, ou zones 0-15)
function parts(src, dry) {
  const list = [];
  if (settings.world)
    list.push({ what: 'base mondiale', out: dry ? F.dry : F.tmpWorld,
      args: ['--maxzoom=' + WORLD_MAXZOOM] });
  if (settings.zones.length)
    list.push({ what: 'zones', out: dry ? F.dry : settings.world ? F.tmpZones : F.tmp,
      args: ['--region=' + F.region, '--minzoom=' + (settings.world ? WORLD_MAXZOOM + 1 : 0), '--maxzoom=' + MAXZOOM] });
  return list.map((p) => Object.assign(p, { args: ['extract', src.url, p.out].concat(p.args) }));
}

function unlink(...files) {
  for (const f of files) {
    try {
      fs.unlinkSync(f);
    } catch {}
  }
}

async function prepare() {
  if (!settings.zones.length && !settings.world)
    throw new Error("Rien à télécharger : trace une zone ou coche la base mondiale");
  if (settings.zones.length) fs.writeFileSync(F.region, JSON.stringify(regionGeoJson(settings.zones)));
  job.step = 'Recherche de la carte du monde du jour';
  const src = await latestSource();
  log('carte du monde : ' + src.url);
  return src;
}

async function estimate() {
  const src = await prepare();
  const res = { tiles: 0, bytes: 0, date: src.date, parts: [] };
  for (const p of parts(src, true)) {
    job.step = 'Estimation de la taille (' + p.what + ')';
    const out = await runPmtiles(p.args.concat(['--dry-run']));
    unlink(F.dry);
    const tiles = parseInt((out.match(/fetching (\d+) tiles/) || [])[1], 10);
    const bytes = parseSize(out);
    res.parts.push({ what: p.what, tiles: Number.isFinite(tiles) ? tiles : null, bytes });
    res.tiles = res.tiles != null && Number.isFinite(tiles) ? res.tiles + tiles : null;
    res.bytes = res.bytes != null && bytes != null ? res.bytes + bytes : null;
  }
  return res;
}

async function build() {
  const src = await prepare();
  unlink(F.tmp, F.tmpWorld, F.tmpZones);
  const list = parts(src, false);
  try {
    for (const p of list) {
      job.step = 'Téléchargement (' + p.what + ')';
      job.progress = 0;
      await runPmtiles(p.args.concat(['--download-threads=4']));
    }
    if (list.length > 1) {
      job.step = 'Assemblage';
      job.progress = null;
      await runPmtiles(['merge'].concat(list.map((p) => p.out), [F.tmp]));
    } else if (list[0].out !== F.tmp) {
      fs.renameSync(list[0].out, F.tmp);
    }
  } finally {
    unlink(F.tmpWorld, F.tmpZones);
  }
  fs.renameSync(F.tmp, F.map);
  const bytes = fs.statSync(F.map).size;
  mapInfo = { date: src.date, builtAt: new Date().toISOString(), bytes, world: settings.world, maxzoom: MAXZOOM,
    zones: settings.zones.map((z) => z.name), bboxes: settings.zones.map((z) => z.bbox) };
  writeJson(F.meta, mapInfo);
  log('carte écrite : ' + (bytes / 1e6).toFixed(1) + ' Mo');
  job.step = 'Redémarrage du serveur de tuiles';
  job.progress = null;
  await restartTileserver();
  return { bytes, date: src.date };
}

// ---------- TileServer GL ----------

let ts = null;
let tsReady = false;

function writeConfig() {
  writeJson(F.config, {
    options: {
      paths: { root: APP, styles: 'styles', fonts: 'fonts', pmtiles: DATA },
      maxScaleFactor: 2,
    },
    styles: {
      'bikecopilot-dark': { style: 'bikecopilot-dark.json' },
      'bikecopilot-light': { style: 'bikecopilot-light.json' },
    },
    data: { protomaps: { pmtiles: path.basename(F.map) } },
  });
}

function startTileserver() {
  if (ts || !fs.existsSync(F.map)) return;
  writeConfig();
  tsReady = false;
  const args = TS_CMD.slice(1).concat(['--config', F.config, '--port', String(TS_PORT), '--bind', '127.0.0.1']);
  // PORT de l'environnement (celui de l'interface) prendrait le pas sur --port dans TileServer GL
  const env = Object.assign({}, process.env, { PORT: String(TS_PORT) });
  ts = spawn(TS_CMD[0], args, { stdio: ['ignore', 'pipe', 'pipe'], env });
  const onData = (buf) => {
    const s = buf.toString();
    if (/Startup complete/i.test(s)) tsReady = true;
    process.stdout.write('[tileserver] ' + s);
  };
  ts.stdout.on('data', onData);
  ts.stderr.on('data', onData);
  const me = ts;
  ts.on('close', (code) => {
    console.log('[tileserver] arrêté (' + code + ')');
    if (ts === me) {
      ts = null;
      tsReady = false;
      if (!stopping) setTimeout(startTileserver, 3000); // arrêt imprévu : on relance
    }
  });
}

let stopping = false;
function stopTileserver() {
  return new Promise((resolve) => {
    if (!ts) return resolve();
    const me = ts;
    stopping = true;
    me.once('close', () => {
      stopping = false;
      resolve();
    });
    me.kill('SIGTERM');
    setTimeout(() => me.kill('SIGKILL'), 5000);
  });
}

async function restartTileserver() {
  await stopTileserver();
  ts = null;
  startTileserver();
  for (let i = 0; i < 60 && !tsReady; i++) await new Promise((r) => setTimeout(r, 500));
  if (!tsReady) log("le serveur de tuiles tarde à démarrer (voir les journaux : docker compose logs)");
}

// ---------- HTTP ----------

const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8', '.svg': 'image/svg+xml', '.png': 'image/png', '.json': 'application/json' };

function send(res, code, body, type) {
  res.writeHead(code, { 'Content-Type': type || 'application/json; charset=utf-8', 'Cache-Control': 'no-store' });
  res.end(typeof body === 'string' || Buffer.isBuffer(body) ? body : JSON.stringify(body));
}

function send302(res, to) {
  res.writeHead(302, { Location: to });
  res.end();
}

function body(req) {
  return new Promise((resolve, reject) => {
    let s = '';
    req.on('data', (c) => {
      s += c;
      if (s.length > 1e6) req.destroy();
    });
    req.on('end', () => {
      try {
        resolve(s ? JSON.parse(s) : {});
      } catch {
        reject(new Error('JSON invalide'));
      }
    });
  });
}

function state() {
  return {
    version: VERSION,
    zones: settings.zones,
    world: settings.world,
    maxzoom: MAXZOOM,
    worldMaxzoom: WORLD_MAXZOOM,
    map: mapInfo,
    tiles: { running: !!ts, ready: tsReady },
    job: { kind: job.kind, state: job.state, step: job.step, progress: job.progress, result: job.result,
      error: job.error, log: job.log.slice(-40) },
  };
}

async function api(req, res, p) {
  try {
    if (p === '/api/state' && req.method === 'GET') return send(res, 200, state());
    if (p === '/api/zones' && req.method === 'PUT') {
      const b = await body(req);
      settings = { zones: cleanZones(b.zones), world: b.world !== false };
      writeJson(F.zones, settings);
      return send(res, 200, state());
    }
    if (p === '/api/estimate' && req.method === 'POST') {
      startJob('estimate', estimate);
      return send(res, 202, state());
    }
    if (p === '/api/build' && req.method === 'POST') {
      startJob('build', build);
      return send(res, 202, state());
    }
    if (p === '/api/cancel' && req.method === 'POST') {
      if (jobChild) jobChild.kill('SIGTERM');
      return send(res, 200, state());
    }
    return send(res, 404, { error: 'inconnu' });
  } catch (e) {
    return send(res, 400, { error: e.message });
  }
}

const PAGES = { '/': 'index.html', '/admin': 'admin.html' };

function serveStatic(res, p) {
  const f = path.normalize(path.join(PUBLIC, PAGES[p] || p.replace(/^\/ui\//, '')));
  if (!f.startsWith(PUBLIC)) return send(res, 403, { error: 'interdit' });
  fs.readFile(f, (err, data) => {
    if (err) return send(res, 404, 'introuvable', 'text/plain; charset=utf-8');
    send(res, 200, data, TYPES[path.extname(f)] || 'application/octet-stream');
  });
}

function proxy(req, res) {
  if (!ts || !tsReady) {
    return send(res, 503, fs.existsSync(F.map)
      ? 'Le serveur de tuiles démarre, réessaie dans quelques secondes.'
      : "Pas encore de carte : choisis les zones sur la page /admin de ce serveur.", 'text/plain; charset=utf-8');
  }
  const up = http.request({ host: '127.0.0.1', port: TS_PORT, method: req.method, path: req.url, headers: req.headers },
    (r) => {
      res.writeHead(r.statusCode, r.headers);
      r.pipe(res);
    });
  up.on('error', () => send(res, 502, 'serveur de tuiles injoignable', 'text/plain; charset=utf-8'));
  req.pipe(up);
}

const server = http.createServer((req, res) => {
  const p = decodeURIComponent(req.url.split('?')[0]);
  if (p.startsWith('/api/')) return api(req, res, p);
  if (p === '/admin/') return send302(res, '/admin');
  if (PAGES[p] || p.startsWith('/ui/')) return serveStatic(res, p);
  return proxy(req, res);
});

server.listen(PORT, () => {
  console.log('BikeCopilot tileserver ' + VERSION + ' : http://0.0.0.0:' + PORT + '  (données : ' + DATA + ')');
  startTileserver();
});

for (const sig of ['SIGTERM', 'SIGINT']) {
  process.on(sig, async () => {
    if (jobChild) jobChild.kill('SIGTERM');
    await stopTileserver();
    process.exit(0);
  });
}
