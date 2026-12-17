#include <WiFi.h>
#include <ArduinoJson.h>
#include "SHNPanelConfig.h"

static const int WIFI_SCAN_MAX_RESULTS = 64;

enum ScanState : uint8_t { SCAN_IDLE, SCAN_SETTLING, SCAN_SCANNING };
static ScanState s_scanState = SCAN_IDLE;
static bool s_scanDisconnected = false;
static uint8_t s_scanAttempts = 0;
static unsigned long s_scanStepMs = 0;

static void scanFinish() {
  WiFi.scanDelete();
  if (s_scanDisconnected) {
    WiFi.setAutoReconnect(true);
    WiFi.reconnect(); // resume the connection attempt interrupted for the scan
  }
  s_scanDisconnected = false;
  s_scanState = SCAN_IDLE;
}

static String scanError(const char *msg) {
  scanFinish();
  return String("{\"scanning\":false,\"error\":\"") + msg + "\"}";
}

String panelWifiScanJson() {
  // Caller holds the panel lock: HTTP and HTTPS tasks never run this concurrently.
  const String running = "{\"scanning\":true}";

  if (s_scanState == SCAN_IDLE) {
    s_scanAttempts = 0;
    s_scanDisconnected = false;
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.setAutoReconnect(false);
      WiFi.disconnect(false, false); // don't turn the radio off, don't forget the configured SSID/password
      s_scanDisconnected = true;
    }
    s_scanState = SCAN_SETTLING;
    s_scanStepMs = millis();
    return running;
  }

  if (s_scanState == SCAN_SETTLING) {
    unsigned long wait = s_scanDisconnected ? 300UL * (s_scanAttempts + 1) : 0;
    if (millis() - s_scanStepMs < wait) return running;

    int r = WiFi.scanNetworks(/*async=*/true, /*show_hidden=*/false);
    if (r == WIFI_SCAN_RUNNING) {
      s_scanState = SCAN_SCANNING;
      s_scanStepMs = millis();
      return running;
    }
    if (++s_scanAttempts >= 5) return scanError("scan failed");
    s_scanStepMs = millis();
    return running;
  }

  // SCAN_SCANNING
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) {
    if (millis() - s_scanStepMs > 15000UL) return scanError("scan timed out");
    return running;
  }
  if (n < 0) return scanError("scan failed");

  struct Entry { String ssid; int32_t rssi; bool secure; };
  static Entry best[WIFI_SCAN_MAX_RESULTS]; // static: keeps ~1.5 KB off the (small) server-task stack; guarded by Lock above
  int bestCount = 0;

  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    int32_t rssi = WiFi.RSSI(i);
    if (ssid.length() == 0) continue;
    if (rssi < SHN_PANEL_MIN_RSSI) continue;

    int existing = -1;
    for (int j = 0; j < bestCount; j++) {
      if (best[j].ssid == ssid) { existing = j; break; }
    }
    if (existing >= 0) {
      if (rssi > best[existing].rssi) {
        best[existing].rssi = rssi;
        best[existing].secure = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
      }
    } else if (bestCount < WIFI_SCAN_MAX_RESULTS) {
      best[bestCount].ssid = ssid;
      best[bestCount].rssi = rssi;
      best[bestCount].secure = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
      bestCount++;
    }
  }
  scanFinish();

  // Strongest signal first.
  for (int i = 1; i < bestCount; i++) {
    Entry key = best[i];
    int j = i - 1;
    while (j >= 0 && best[j].rssi < key.rssi) { best[j + 1] = best[j]; j--; }
    best[j + 1] = key;
  }

  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < bestCount; i++) {
    JsonObject net = arr.add<JsonObject>();
    net["ssid"] = best[i].ssid;
    net["rssi"] = best[i].rssi;
    net["secure"] = best[i].secure;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

