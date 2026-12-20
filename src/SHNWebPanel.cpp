#include <WiFi.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_system.h>
#include "SHNWebPanel.h"
#include "PanelAuth.h"

static const char *BUILTIN_DEFAULTS = R"json({
 "network":{"ethDhcp":true,"ethIp":"","ethMask":"","ethGw":"","ethDns":"",
            "wifiSsid":"","wifiPass":"","wifiDhcp":true,"wifiIp":"","wifiMask":"","wifiGw":"","wifiDns":""},
 "security":{"webUiPasswordEnabled":false,"webUiUsername":"admin","webUiPasswordHash":"","webUiTlsEnabled":false},
 "system":{"logLevel":3}
})json";

struct PanelLock {
  SemaphoreHandle_t m;
  PanelLock(SemaphoreHandle_t h) : m(h) { xSemaphoreTake(m, portMAX_DELAY); }
  ~PanelLock() { xSemaphoreGive(m); }
};

static String ok(const String &data = "{}") { return "{\"ok\":true,\"data\":" + data + "}"; }
static int fail(String &out, int code, const char *id, const String &msg) {
  JsonDocument d;
  d["ok"] = false; d["error"]["code"] = id; d["error"]["message"] = msg;
  out = ""; serializeJson(d, out);
  return code;
}

// Copies only keys that already exist, and only with a matching type.
static bool mergeKnown(JsonObject dst, JsonObjectConst src, String &bad) {
  for (JsonPairConst kv : src) {
    JsonVariant d = dst[kv.key()];
    JsonVariantConst s = kv.value();
    if (d.isNull()) continue;
    if (d.is<JsonObject>() && s.is<JsonObjectConst>()) {
      if (!mergeKnown(d.as<JsonObject>(), s.as<JsonObjectConst>(), bad)) return false;
    } else if ((d.is<bool>() && s.is<bool>()) || (d.is<const char *>() && s.is<const char *>()) ||
               (!d.is<bool>() && d.is<double>() && !s.is<bool>() && s.is<double>())) {
      d.set(s);
    } else { bad = kv.key().c_str(); return false; }
  }
  return true;
}

static void mergeAll(JsonObject dst, JsonObjectConst src) {
  for (JsonPairConst kv : src) {
    if (kv.value().is<JsonObjectConst>()) {
      if (!dst[kv.key()].is<JsonObject>()) dst[kv.key()].to<JsonObject>();
      mergeAll(dst[kv.key()].as<JsonObject>(), kv.value().as<JsonObjectConst>());
    } else dst[kv.key()] = kv.value();
  }
}

void SHNWebPanel::addDefaults(const char *json) {
  JsonDocument d;
  if (deserializeJson(d, json) != DeserializationError::Ok) { LogE.println("[panel] bad defaults JSON"); return; }
  if (!_defaults.is<JsonObject>()) _defaults.to<JsonObject>();
  mergeAll(_defaults.as<JsonObject>(), d.as<JsonObjectConst>());
}
void SHNWebPanel::addSecret(const char *path) { if (_nSecrets < MAX_SECRETS) _secrets[_nSecrets++] = path; }
void SHNWebPanel::requireReboot(const char *section) { if (_nReboot < MAX_REBOOT) _rebootKeys[_nReboot++] = section; }
void SHNWebPanel::onAction(const char *name, ActionFn f) {
  if (_nActions < MAX_ACTIONS) { _actions[_nActions].name = name; _actions[_nActions++].fn = f; }
}

bool SHNWebPanel::begin(const PanelInfo &info) {
  _info = info;
  _mu = xSemaphoreCreateMutex();
  addDefaults(BUILTIN_DEFAULTS);
  addSecret("network.wifiPass");
  requireReboot("network");
  _cfg = _defaults;

  Preferences p;
  if (p.begin("shnpanel", true)) {
    size_t n = p.getBytesLength("cfg");
    if (n) {
      char *buf = (char *)malloc(n + 1);
      if (buf) {
        p.getBytes("cfg", buf, n); buf[n] = 0;
        JsonDocument saved;
        String bad;
        // Cast to const so ArduinoJson copies the strings before buf is freed.
        if (deserializeJson(saved, (const char *)buf) == DeserializationError::Ok &&
            !mergeKnown(_cfg.as<JsonObject>(), saved.as<JsonObjectConst>(), bad))
          LogW.println("[panel] stored setting has the wrong type: " + bad);
        free(buf);
      }
    }
    p.end();
  }
  if (_defPass.length()) {                       // optional first-use password
    JsonObject sec = _cfg["security"].as<JsonObject>();
    const bool on = sec["webUiPasswordEnabled"].as<bool>();
    const String hash = sec["webUiPasswordHash"].as<String>();
    if (!on && !hash.length()) {
      sec["webUiPasswordHash"] = PanelAuth::makePasswordHash(_defPass);
      sec["webUiPasswordEnabled"] = true;
      _persist(_cfg);
      _mustChange = true;
    } else {
      _mustChange = on && PanelAuth::verifyPassword(hash, _defPass);
    }
  }
  g_logLevel = _cfg["system"]["logLevel"] | (int)LOG_INFO;
  setMcuLogLevel(g_logLevel);
  if (!LittleFS.begin(true)) { LogE.println("[panel] LittleFS mount failed"); return false; }
  return true;
}

void SHNWebPanel::startServer(const String &hostname) {
  _host = hostname;
  _buildStatus();
#if SHN_PANEL_HTTPS
  if (_cfg["security"]["webUiTlsEnabled"].as<bool>()) _httpsUp = _startHttps(hostname);
#endif
  _startHttp();
}

void SHNWebPanel::getConfig(JsonDocument &out) { PanelLock l(_mu); out = _cfg; }

bool SHNWebPanel::_persist(const JsonDocument &doc) {
  String s; serializeJson(doc, s);
  Preferences p;
  if (!p.begin("shnpanel", false)) return false;
  bool done = p.putBytes("cfg", s.c_str(), s.length()) == s.length();
  p.end();
  return done;
}

bool SHNWebPanel::_authorized(const String &auth) {
  PanelLock l(_mu);
  if (!_cfg["security"]["webUiPasswordEnabled"].as<bool>()) return true;
  if (!_cfg["security"]["webUiPasswordHash"].as<String>().length()) return false; // fail closed
  return auth.startsWith("Bearer ") && PanelAuth::sessionTouch(auth.substring(7));
}

int SHNWebPanel::_login(const String &body, String &out) {
  JsonDocument cfg; getConfig(cfg);
  if (!cfg["security"]["webUiPasswordEnabled"].as<bool>()) { out = ok("{\"token\":\"\",\"authRequired\":false}"); return 200; }
  uint32_t lock = PanelAuth::authLockoutRemainingSec();
  if (lock) return fail(out, 429, "LOCKED", "Too many attempts. Try again in " + String(lock) + " s.");
  JsonDocument in;
  if (body.length() > 512 || deserializeJson(in, body) != DeserializationError::Ok) return fail(out, 400, "BAD_REQUEST", "Invalid JSON body.");
  bool userOk = PanelAuth::constTimeEqStr(in["username"] | "", cfg["security"]["webUiUsername"].as<String>());
  bool passOk = PanelAuth::verifyPassword(cfg["security"]["webUiPasswordHash"].as<String>(), in["password"] | "");
  if (userOk && passOk) {
    PanelAuth::noteAuthSuccess();
    out = ok("{\"token\":\"" + PanelAuth::sessionCreate() + "\",\"authRequired\":true,\"mustChange\":" + String(_mustChange ? "true" : "false") + ",\"expiresInSec\":" + String(SHN_PANEL_SESSION_MS / 1000UL) + "}");
    return 200;
  }
  PanelAuth::noteAuthFailure();
  return fail(out, 401, "INVALID_CREDENTIALS", "Invalid username or password.");
}

int SHNWebPanel::_saveConfig(const String &body, String &out) {
  JsonDocument in;
  if (deserializeJson(in, body) != DeserializationError::Ok || !in.is<JsonObject>()) return fail(out, 400, "BAD_REQUEST", "Invalid JSON body.");
  String newPass = in["security"]["newPassword"] | "";
  in["security"].as<JsonObject>().remove("webUiPasswordHash"); // never accepted from a client
  if (_defPass.length() && newPass == _defPass) return fail(out, 400, "INVALID_VALUE", "Choose a password different from the default one.");
  if (_mustChange && !newPass.length()) return fail(out, 403, "PASSWORD_CHANGE_REQUIRED", "Change the default password first.");

  bool reboot = false, relogin = false;
  {
    PanelLock l(_mu); // held for the whole save so two requests cannot overwrite each other
    JsonDocument next = _cfg;
    String bad;
    if (!mergeKnown(next.as<JsonObject>(), in.as<JsonObjectConst>(), bad)) return fail(out, 400, "INVALID_VALUE", "Wrong type for " + bad);
    if (newPass.length()) {
      if (newPass.length() < SHN_PANEL_MIN_PASSWORD) return fail(out, 400, "INVALID_VALUE", "Password is too short.");
      next["security"]["webUiPasswordHash"] = PanelAuth::makePasswordHash(newPass);
    }
    bool on = next["security"]["webUiPasswordEnabled"].as<bool>();
    if (on && !next["security"]["webUiPasswordHash"].as<String>().length()) return fail(out, 400, "INVALID_VALUE", "Set a password first.");
    if (_mustChange && !on) return fail(out, 403, "PASSWORD_CHANGE_REQUIRED", "Change the default password first.");
    String why;
    if (_validate && !_validate(next, why)) return fail(out, 400, "INVALID_VALUE", why);
    if (!_persist(next)) return fail(out, 500, "STORAGE_ERROR", "Failed to save settings.");

    relogin = on && (!_cfg["security"]["webUiPasswordEnabled"].as<bool>() || newPass.length() ||
                     next["security"]["webUiUsername"].as<String>() != _cfg["security"]["webUiUsername"].as<String>());
    for (int i = 0; i < _nReboot; i++)
      if (next[_rebootKeys[i]].as<JsonVariantConst>() != _cfg[_rebootKeys[i]].as<JsonVariantConst>()) reboot = true;
    if (next["security"]["webUiTlsEnabled"].as<bool>() != _cfg["security"]["webUiTlsEnabled"].as<bool>()) reboot = true;

    _cfg = next;
    if (newPass.length()) _mustChange = false;
    _applyPending = true;
    _rebootNeeded = _rebootNeeded || reboot;
  }
  if (relogin) PanelAuth::sessionsClearAll();
  out = ok(String("{\"rebootRequired\":") + (reboot ? "true" : "false") + ",\"reloginRequired\":" + (relogin ? "true" : "false") + "}");
  return 200;
}

int SHNWebPanel::_api(bool post, const String &uri, const String &auth, const String &csrf, const String &body, String &out) {
  if (body.length() > SHN_PANEL_MAX_BODY) return fail(out, 413, "TOO_LARGE", "Request body too large.");
  if (post && csrf != "1") return fail(out, 403, "FORBIDDEN", "Missing X-Panel header.");

  // ---- public ----
  if (post && uri == "/api/auth/login") return _login(body, out);
  if (post && uri == "/api/auth/logout") { PanelAuth::sessionEnd(auth); out = ok(); return 200; }
  if (!post && uri == "/api/auth/status") {
    JsonDocument cfg; getConfig(cfg);
    bool required = cfg["security"]["webUiPasswordEnabled"].as<bool>();
    out = ok(String("{\"authRequired\":") + (required ? "true" : "false") + ",\"authenticated\":" + (_authorized(auth) ? "true" : "false") +
             ",\"lockoutSec\":" + String(PanelAuth::authLockoutRemainingSec()) + "}");
    return 200;
  }
  if (!post && uri == "/api/device") {
    JsonDocument d;
    d["deviceId"] = _info.deviceId;     d["deviceName"] = _info.deviceName; d["deviceDesc"] = _info.deviceDesc;
    d["vendor"] = _info.vendor;         d["website"] = _info.website;       d["contact"] = _info.contact;
    d["about"] = _info.about;           d["fwVersion"] = _info.fwVersion;   d["hwVersion"] = _info.hwVersion;
    d["webVersion"] = _info.webVersion; d["devVersion"] = _info.devVersion;
    d["designer"] = _info.designer;     d["designerContact"] = _info.designerContact;
    d["hasEthernet"] = _info.hasEthernet;
    d["minPassword"] = SHN_PANEL_MIN_PASSWORD;
    JsonArray s = d["secrets"].to<JsonArray>();
    for (int i = 0; i < _nSecrets; i++) s.add(_secrets[i]);
    String j; serializeJson(d, j); out = ok(j);
    return 200;
  }

  // ---- protected ----
  if (!_authorized(auth)) return fail(out, 401, "UNAUTHENTICATED", "Session expired or invalid.");
  // Default password still in use: only the password change gets through.
  if (_mustChange && !(post && uri == "/api/config")) return fail(out, 403, "PASSWORD_CHANGE_REQUIRED", "Change the default password first.");

  if (uri == "/api/config") {
    if (post) return _saveConfig(body, out);
    JsonDocument c; getConfig(c);
    c["security"].as<JsonObject>().remove("webUiPasswordHash");
    for (int i = 0; i < _nSecrets; i++) {
      int dot = _secrets[i].indexOf('.');
      if (dot > 0) c[_secrets[i].substring(0, dot)].as<JsonObject>().remove(_secrets[i].substring(dot + 1));
    }
    String j; serializeJson(c, j); out = ok(j);
    return 200;
  }
  if (!post && uri == "/api/status") { PanelLock l(_mu); out = ok(_statusJson); return 200; }
  if (!post && uri == "/api/network/wifi-scan") { PanelLock l(_mu); out = ok(panelWifiScanJson()); return 200; }
  if (post && uri == "/api/system/reboot") { PanelLock l(_mu); _reqReboot = true; out = ok(); return 200; }
  if (post && uri == "/api/system/factory-reset") { PanelLock l(_mu); _reqFactory = true; out = ok(); return 200; }
  if (post && uri.startsWith("/api/action/")) {
    String name = uri.substring(12);
    PanelLock l(_mu);
    for (int i = 0; i < _nActions; i++) {
      if (_actions[i].name != name) continue;
      if (_actions[i].pending) return fail(out, 429, "BUSY", "This action is already queued.");
      _actions[i].body = body; _actions[i].pending = true;
      out = ok();
      return 200;
    }
  }
  return fail(out, 404, "NOT_FOUND", "Unknown endpoint.");
}

void SHNWebPanel::_buildStatus() {
  JsonDocument d;
  bool up = WiFi.status() == WL_CONNECTED;
  d["hostname"] = _host;
  d["macAddress"] = WiFi.macAddress();
  d["wifiLinked"] = up;
  d["wifiRssi"] = up ? (int)WiFi.RSSI() : 0;
  JsonObject w = d["wifi"].to<JsonObject>();
  w["ip"] = up ? WiFi.localIP().toString() : "";
  w["mask"] = up ? WiFi.subnetMask().toString() : "";
  w["gateway"] = up ? WiFi.gatewayIP().toString() : "";
  w["dns"] = up ? WiFi.dnsIP().toString() : "";
  d["uptimeSec"] = (uint32_t)(millis() / 1000UL);
  d["freeHeap"] = (uint32_t)ESP.getFreeHeap();
  esp_reset_reason_t rr = esp_reset_reason();
  d["resetReason"] = rr == ESP_RST_POWERON ? "Power on" : rr == ESP_RST_SW ? "Software restart" : rr == ESP_RST_PANIC ? "Panic / exception"
                   : rr == ESP_RST_BROWNOUT ? "Brownout" : (rr == ESP_RST_WDT || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT) ? "Watchdog" : "Unknown";
  d["otaAvailable"] = (bool)SHN_PANEL_OTA;
  if (_status) _status(d.as<JsonObject>()); // project adds cards, info rows, eth, ...
  String j; serializeJson(d, j);
  PanelLock l(_mu);
  _statusJson = j;
  _statusMs = millis();
}

void SHNWebPanel::factoryReset() {
  if (_factory) _factory();
  Preferences p;
  if (p.begin("shnpanel", false)) { p.clear(); p.end(); }
  delay(300);
  ESP.restart();
}

void SHNWebPanel::loop() {
  _http.handleClient();
  if (millis() - _statusMs >= 1000) _buildStatus();

  JsonDocument snap;
  bool apply = false, reboot, factory;
  {
    PanelLock l(_mu);
    if (_applyPending && !_rebootNeeded) { snap = _cfg; apply = true; }
    _applyPending = false;
    reboot = _reqReboot; factory = _reqFactory;
    _reqReboot = _reqFactory = false;
  }
  if (apply) {
    g_logLevel = snap["system"]["logLevel"] | (int)LOG_INFO;
    setMcuLogLevel(g_logLevel);
    if (_apply) _apply(snap);
  }

  for (int i = 0; i < _nActions; i++) {
    String body;
    { PanelLock l(_mu); if (!_actions[i].pending) continue; body = _actions[i].body; _actions[i].pending = false; }
    JsonDocument data;
    deserializeJson(data, body);
    _actions[i].fn(data.as<JsonVariantConst>());
  }
  if (factory) factoryReset();
  if (reboot) { if (_beforeRestart) _beforeRestart(); delay(300); ESP.restart(); }
}

const char *SHNWebPanel::_contentType(const String &path) {
  if (path.endsWith(".html")) return "text/html";
  if (path.endsWith(".css"))  return "text/css";
  if (path.endsWith(".js"))   return "application/javascript";
  if (path.endsWith(".json")) return "application/json";
  if (path.endsWith(".svg"))  return "image/svg+xml";
  if (path.endsWith(".png"))  return "image/png";
  return "text/plain";
}
