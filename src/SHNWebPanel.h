#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <WebServer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <functional>
#include "SHNPanelConfig.h"
#include "PanelLog.h"
#if SHN_PANEL_HTTPS
#include <esp_https_server.h>
#endif

struct PanelInfo {
  const char *deviceId = "DEV", *deviceName = "My Device", *deviceDesc = "";
  const char *vendor = "", *website = "", *contact = "", *about = "";
  const char *designer = "Sh. Nourbakhsh Rad", *designerContact = "Sh.Nourbakhsh@gmail.com";   // credit line on the About page; set to "" to hide it
  const char *fwVersion = "1.0.0", *hwVersion = "1.0", *webVersion = "1.0.0", *devVersion = "1.0";
  bool hasEthernet = false;
};

// Register everything BEFORE begin(). All callbacks except the validator run in loop().
class SHNWebPanel {
public:
  using ApplyFn    = std::function<void(const JsonDocument &cfg)>;
  using StatusFn   = std::function<void(JsonObject status)>;
  using ActionFn   = std::function<void(JsonVariantConst data)>;
  using ValidateFn = std::function<bool(const JsonDocument &cfg, String &error)>; // must be pure (server task)
  using Hook       = std::function<void()>;

  void addDefaults(const char *json);          // project settings and their types
  void addSecret(const char *path);            // "section.key": never sent to the browser
  void requireReboot(const char *section);     // changes there are applied after a reboot
  void onValidate(ValidateFn f) { _validate = f; }
  void onApply(ApplyFn f)       { _apply = f; }
  void onStatus(StatusFn f)     { _status = f; }
  void onAction(const char *name, ActionFn f); // POST /api/action/<name>
  void onBeforeRestart(Hook f)  { _beforeRestart = f; }
  void onFactoryReset(Hook f)   { _factory = f; }

  // Optional first-use password. On a device that has no password yet, sign-in is
  // switched on with this password and the first sign-in must replace it: until
  // then every request except the password change is refused (HTTP 403). Call
  // before begin(). Factory reset brings the default password back.
  void setDefaultPassword(const char *password) { _defPass = password ? password : ""; }
  bool passwordChangePending() const { return _mustChange; }

  bool begin(const PanelInfo &info);           // loads config; call getConfig() after it
  void startServer(const String &hostname);    // call after the network is up
  void loop();

  void getConfig(JsonDocument &out);           // thread-safe copy
  void factoryReset();                         // e.g. from a hardware button

private:
  static const int MAX_ACTIONS = 12, MAX_SECRETS = 8, MAX_REBOOT = 6;
  struct Action { String name; ActionFn fn; bool pending = false; String body; };

  PanelInfo _info;
  String _host;
  JsonDocument _defaults, _cfg;
  SemaphoreHandle_t _mu = nullptr;
  Action _actions[MAX_ACTIONS];
  String _secrets[MAX_SECRETS], _rebootKeys[MAX_REBOOT];
  int _nActions = 0, _nSecrets = 0, _nReboot = 0;
  ValidateFn _validate; ApplyFn _apply; StatusFn _status; Hook _beforeRestart, _factory;
  String _statusJson = "{}";
  uint32_t _statusMs = 0;
  bool _applyPending = false, _rebootNeeded = false, _reqReboot = false, _reqFactory = false;
  bool _httpsUp = false;
  String _defPass;
  bool _mustChange = false;

  WebServer _http{80};
  void _startHttp();
#if SHN_PANEL_HTTPS
  httpd_handle_t _https = nullptr;
  String _cert, _key;
  bool _startHttps(const String &hostname);
  static esp_err_t _httpsHandler(httpd_req_t *req);
#endif
#if SHN_PANEL_OTA
  bool _otaAborted = false;
  void _otaUpload();
  void _otaComplete();
#endif

  // One dispatcher shared by HTTP and HTTPS. Returns the status code, fills `out`.
  int _api(bool post, const String &uri, const String &auth, const String &csrf, const String &body, String &out);
  int _login(const String &body, String &out);
  int _saveConfig(const String &body, String &out);
  bool _authorized(const String &auth);
  void _buildStatus();
  bool _persist(const JsonDocument &doc);
  static const char *_contentType(const String &path);
};

String panelWifiScanJson();
