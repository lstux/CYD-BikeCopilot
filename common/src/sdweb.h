// Serveur web de la carte SD (mode « Transfert » de la page Système) : parcourir, télécharger, supprimer,
// et envoyer des fichiers ou des dossiers entiers (tuiles de carte, traces GPX…) depuis un navigateur ou
// depuis OSM-tiles/make_tiles.py --upload. Le Wi-Fi n'est allumé que pendant ce mode.
//
// API (toutes les adresses de fichier commencent par « / ») :
//   GET  /                         page de gestion (sdweb_page.h)
//   GET  /api/info                 {"board","version","total","used"}
//   GET  /api/list?path=/dir       [{"n":nom,"d":1 si dossier,"s":taille}, …]
//   GET  /file?path=/a/b[&dl=1]    contenu du fichier
//   POST /api/stat                 corps : un chemin par ligne -> une taille par ligne (-1 : absent)
//   POST /upload?path=/a/b.raw     envoi « multipart » d'un fichier ; dossiers créés au besoin
//   POST /api/mkdir?path=/a        crée un dossier
//   POST /api/delete?path=/a       supprime un fichier ou un dossier (avec son contenu)
// À inclure dans un seul fichier .cpp (définitions statiques).
#pragma once
#include <Arduino.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "sdfs.h"
#include "sdweb_page.h"

#ifndef BC_FW_VERSION
#define BC_FW_VERSION "dev"
#endif

namespace sdweb {

static WebServer *server = nullptr;
static uint32_t files = 0, bytes = 0;  // reçus depuis le démarrage du mode
static uint32_t lastActivity = 0;
static char host[32] = "";
static const char *boardName = "";

static bool safePath(const String &p) { return p.length() > 0 && p[0] == '/' && p.indexOf("..") < 0 && p.length() < 200; }

static String jsonEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  return o;
}

// Crée tous les dossiers d'un chemin de fichier (« mkdir -p » du dossier parent)
static void makeParents(const String &path) {
  static String last;  // les tuiles d'un même dossier arrivent à la suite : pas de vérification à chaque fois
  int slash = path.lastIndexOf('/');
  if (slash <= 0) return;
  String dir = path.substring(0, slash);
  if (dir == last) return;
  for (int i = 1; i <= (int)dir.length(); i++) {
    if (i == (int)dir.length() || dir[i] == '/') {
      String d = dir.substring(0, i);
      if (!SDFS.exists(d.c_str())) SDFS.mkdir(d.c_str());
    }
  }
  last = dir;
}

static void sendJson(const String &s) { server->send(200, "application/json", s); }
static void fail(int code, const char *msg) { server->send(code, "text/plain", msg); }

static void handleInfo() {
  char b[200];
  snprintf(b, sizeof(b), "{\"board\":\"%s\",\"version\":\"%s\",\"total\":%llu,\"used\":%llu,\"files\":%lu,\"bytes\":%lu}",
           boardName, BC_FW_VERSION, (unsigned long long)SDFS.totalBytes(), (unsigned long long)SDFS.usedBytes(),
           (unsigned long)files, (unsigned long)bytes);
  sendJson(b);
}

static void handleList() {
  String path = server->hasArg("path") ? server->arg("path") : "/";
  if (!safePath(path)) return fail(400, "chemin invalide");
  File dir = SDFS.open(path.c_str());
  if (!dir || !dir.isDirectory()) return fail(404, "dossier introuvable");
  server->setContentLength(CONTENT_LENGTH_UNKNOWN);
  server->send(200, "application/json", "");
  server->sendContent("[");
  bool first = true;
  int count = 0;
  String chunk;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    const char *nm = f.name();
    const char *base = strrchr(nm, '/');
    base = base ? base + 1 : nm;
    char e[160];
    snprintf(e, sizeof(e), "%s{\"n\":\"%s\",\"d\":%d,\"s\":%lu}", first ? "" : ",", jsonEsc(base).c_str(),
             f.isDirectory() ? 1 : 0, (unsigned long)f.size());
    f.close();
    chunk += e;
    first = false;
    if (chunk.length() > 1400) {
      server->sendContent(chunk);
      chunk = "";
    }
    if (++count >= 3000) break;  // un dossier de tuiles peut être énorme : on s'arrête là
  }
  dir.close();
  chunk += "]";
  server->sendContent(chunk);
  server->sendContent("");  // fin de la réponse
}

static void handleFile() {
  String path = server->arg("path");
  if (!safePath(path)) return fail(400, "chemin invalide");
  File f = SDFS.open(path.c_str());
  if (!f || f.isDirectory()) return fail(404, "fichier introuvable");
  if (server->hasArg("dl")) {
    String base = path.substring(path.lastIndexOf('/') + 1);
    server->sendHeader("Content-Disposition", "attachment; filename=\"" + base + "\"");
  }
  String type = path.endsWith(".gpx") ? "application/gpx+xml" : (path.endsWith(".csv") || path.endsWith(".txt")) ? "text/plain" : "application/octet-stream";
  server->streamFile(f, type);
  f.close();
}

static void handleStat() {
  String body = server->arg("plain");
  String out;
  int start = 0;
  while (start < (int)body.length()) {
    int end = body.indexOf('\n', start);
    if (end < 0) end = body.length();
    String p = body.substring(start, end);
    p.trim();
    start = end + 1;
    if (!p.length()) continue;
    long sz = -1;
    if (safePath(p)) {
      File f = SDFS.open(p.c_str());
      if (f) {
        sz = f.isDirectory() ? -2 : (long)f.size();
        f.close();
      }
    }
    out += String(sz) + "\n";
  }
  server->send(200, "text/plain", out);
}

// --- envoi de fichier : écrit par blocs de 16 Ko (beaucoup plus rapide que les morceaux de 1,4 Ko reçus) ---
static File upFile;
static uint8_t *upBuf = nullptr;
static size_t upLen = 0;
static bool upOk = false;
static String upPath;

static void upFlush() {
  if (upLen && upFile) {
    if (upFile.write(upBuf, upLen) != upLen) upOk = false;
  }
  upLen = 0;
}

static void handleUploadData() {
  HTTPUpload &u = server->upload();
  if (u.status == UPLOAD_FILE_START) {
    upPath = server->arg("path");
    upOk = safePath(upPath);
    upLen = 0;
    if (!upOk) return;
    if (!upBuf) upBuf = (uint8_t *)malloc(16384);
    makeParents(upPath);
    String tmp = upPath + ".part";
    upFile = SDFS.open(tmp.c_str(), FILE_WRITE);
    upOk = (bool)upFile && upBuf;
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (!upOk) return;
    size_t n = u.currentSize, off = 0;
    while (n) {
      size_t k = min(n, (size_t)16384 - upLen);
      memcpy(upBuf + upLen, u.buf + off, k);
      upLen += k;
      off += k;
      n -= k;
      if (upLen == 16384) upFlush();
    }
  } else if (u.status == UPLOAD_FILE_END) {
    if (!upOk) return;
    upFlush();
    upFile.close();
    String tmp = upPath + ".part";
    SDFS.remove(upPath.c_str());  // remplace un fichier existant
    if (!upOk || !SDFS.rename(tmp.c_str(), upPath.c_str())) {
      upOk = false;
      SDFS.remove(tmp.c_str());
      return;
    }
    files++;
    bytes += u.totalSize;
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    if (upFile) upFile.close();
    SDFS.remove((upPath + ".part").c_str());
    upOk = false;
  }
  lastActivity = millis();
}

static void handleUploadDone() {
  if (upOk) server->send(200, "text/plain", "ok");
  else fail(500, "écriture impossible");
}

static void handleMkdir() {
  String p = server->arg("path");
  if (!safePath(p)) return fail(400, "chemin invalide");
  makeParents(p + "/x");
  server->send(200, "text/plain", "ok");
}

// Supprime un fichier, ou un dossier et tout son contenu (par lots, sans récursion profonde)
static bool removeTree(const String &path, int depth = 0) {
  File f = SDFS.open(path.c_str());
  if (!f) return false;
  bool dir = f.isDirectory();
  f.close();
  if (!dir) return SDFS.remove(path.c_str());
  if (depth > 8) return false;
  for (;;) {
    File d = SDFS.open(path.c_str());
    String names[32];
    bool isDir[32];
    int n = 0;
    for (File e = d.openNextFile(); e && n < 32; e = d.openNextFile()) {
      const char *nm = e.name();
      const char *base = strrchr(nm, '/');
      names[n] = path + "/" + (base ? base + 1 : nm);
      isDir[n] = e.isDirectory();
      e.close();
      n++;
    }
    d.close();
    if (n == 0) break;
    for (int i = 0; i < n; i++) {
      if (isDir[i]) removeTree(names[i], depth + 1);
      else SDFS.remove(names[i].c_str());
    }
    delay(1);
  }
  return SDFS.rmdir(path.c_str());
}

static void handleDelete() {
  String p = server->arg("path");
  if (!safePath(p) || p == "/") return fail(400, "chemin invalide");
  if (removeTree(p)) server->send(200, "text/plain", "ok");
  else fail(500, "suppression impossible");
}

static void handleRoot() {
  server->sendHeader("Cache-Control", "no-cache");
  server->send_P(200, "text/html", SDWEB_PAGE);
}

// Démarre le serveur (Wi-Fi déjà connecté ou point d'accès déjà créé). prefix : nom mDNS, ex. BikeCopilot-ONX
static void begin(const char *prefix, const char *board) {
  if (server) return;
  boardName = board;
  files = bytes = 0;
  // nom mDNS : préfixe en minuscules (bikecopilot-onx.local)
  size_t i = 0;
  for (; prefix[i] && i < sizeof(host) - 1; i++) host[i] = (char)tolower((unsigned char)prefix[i]);
  host[i] = 0;
  if (MDNS.begin(host)) MDNS.addService("http", "tcp", 80);
  server = new WebServer(80);
  server->on("/", HTTP_GET, handleRoot);
  server->on("/api/info", HTTP_GET, handleInfo);
  server->on("/api/list", HTTP_GET, handleList);
  server->on("/file", HTTP_GET, handleFile);
  server->on("/api/stat", HTTP_POST, handleStat);
  server->on("/upload", HTTP_POST, handleUploadDone, handleUploadData);
  server->on("/api/mkdir", HTTP_POST, handleMkdir);
  server->on("/api/delete", HTTP_POST, handleDelete);
  server->onNotFound([]() { fail(404, "introuvable"); });
  server->begin();
  lastActivity = millis();
  Serial.printf("[web] serveur SD : http://%s.local/\n", host);
}

static void stop() {
  if (!server) return;
  server->stop();
  delete server;
  server = nullptr;
  MDNS.end();
  if (upBuf) {
    free(upBuf);
    upBuf = nullptr;
  }
}

static bool running() { return server != nullptr; }

// À appeler très souvent (chaque tour de loop) tant que le mode est actif
static void tick() {
  if (server) server->handleClient();
}

}  // namespace sdweb
