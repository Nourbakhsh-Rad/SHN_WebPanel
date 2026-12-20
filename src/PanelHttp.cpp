// Plain HTTP (:80), plus OTA upload when SHN_PANEL_OTA is 1.
#include <LittleFS.h>
#include "SHNWebPanel.h"
#include "PanelAuth.h"
#if SHN_PANEL_OTA
#include <Update.h>
#endif

void SHNWebPanel::_startHttp() {
  const char *keys[] = {"Authorization", "X-Panel", "Host"};
  _http.collectHeaders(keys, 3);
#if SHN_PANEL_OTA
  _http.on("/api/system/ota", HTTP_POST, [this]() { _otaComplete(); }, [this]() { _otaUpload(); });
#endif
  _http.onNotFound([this]() {
    String uri = _http.uri();
    if (_httpsUp) { // never accept credentials in clear text once HTTPS works
      String host = _http.header("Host");
      int colon = host.indexOf(':');
      if (colon >= 0) host = host.substring(0, colon);
      _http.sendHeader("Location", "https://" + host + uri);
      _http.send(307, "text/plain", "Use HTTPS");
      return;
    }
    if (uri.startsWith("/api/")) {
      String out;
      int code = _api(_http.method() == HTTP_POST, uri, _http.header("Authorization"), _http.header("X-Panel"), _http.arg("plain"), out);
      _http.send(code, "application/json", out);
      return;
    }
    if (uri == "/") uri = "/index.html";
    if (!LittleFS.exists(uri)) { _http.send(404, "text/plain", "Not found. Upload the data folder to LittleFS."); return; }
    File f = LittleFS.open(uri, "r");
    _http.streamFile(f, _contentType(uri));
    f.close();
  });
  _http.begin();
}

#if SHN_PANEL_OTA
void SHNWebPanel::_otaUpload() {
  HTTPUpload &u = _http.upload();
  if (u.status == UPLOAD_FILE_START) {
    JsonDocument cfg; getConfig(cfg);
    // Refused unless a password is set, the session is valid and HTTPS is not active.
    _otaAborted = _httpsUp || !cfg["security"]["webUiPasswordEnabled"].as<bool>() ||
                  _http.header("X-Panel") != "1" || _mustChange || !_authorized(_http.header("Authorization"));
    if (!_otaAborted && !Update.begin(UPDATE_SIZE_UNKNOWN)) _otaAborted = true;
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (!_otaAborted && Update.write(u.buf, u.currentSize) != u.currentSize) _otaAborted = true;
  } else if (u.status == UPLOAD_FILE_END) {
    if (_otaAborted) Update.abort();
    else if (!Update.end(true)) _otaAborted = true;
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    _otaAborted = true;
  }
}

void SHNWebPanel::_otaComplete() {
  if (_otaAborted) {
    _http.send(400, "application/json", "{\"ok\":false,\"error\":{\"code\":\"OTA_FAILED\",\"message\":\"OTA update failed or was rejected.\"}}");
    return;
  }
  _http.send(200, "application/json", "{\"ok\":true,\"data\":{}}");
  _http.client().flush();
  _reqReboot = true;
}
#endif
