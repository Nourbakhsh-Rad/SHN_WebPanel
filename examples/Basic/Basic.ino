#include <WiFi.h>
#include <ESPmDNS.h>
#include <SHNWebPanel.h>

SHNWebPanel panel;
const int RELAY_PIN = 2;
uint32_t pulseEnd = 0;
bool relayEnabled = false;
uint32_t pulseMs = 500;

void applySettings(const JsonDocument &cfg) {
  relayEnabled = cfg["relay"]["enabled"];
  pulseMs = cfg["relay"]["pulseMs"];
}

void startWifi(const JsonDocument &cfg, const String &host) {
  JsonVariantConst n = cfg["network"];
  WiFi.mode(WIFI_AP_STA);
  WiFi.setHostname(host.c_str());
  String ssid = n["wifiSsid"] | "";
  if (!n["wifiDhcp"].as<bool>()) {
    IPAddress ip, gw, mask, dns;
    if (ip.fromString(n["wifiIp"] | "") && mask.fromString(n["wifiMask"] | "")) {
      gw.fromString(n["wifiGw"] | "");
      dns.fromString(n["wifiDns"] | "");
      WiFi.config(ip, gw, mask, dns);
    }
  }
  if (ssid.length()) WiFi.begin(ssid.c_str(), n["wifiPass"] | "");
  // Setup access point at 192.168.4.1. Change this password in your product.
  WiFi.softAP(host.c_str(), "12345678");
}

void setup() {
  Serial.begin(115200);
  pinMode(RELAY_PIN, OUTPUT);

  panel.addDefaults(R"({"relay":{"enabled":true,"pulseMs":500}})");
  panel.onValidate([](const JsonDocument &c, String &err) {
    int ms = c["relay"]["pulseMs"];
    if (ms < 10 || ms > 5000) { err = "Pulse length must be 10-5000 ms."; return false; }
    return true;
  });
  panel.onApply(applySettings);
  panel.onStatus([](JsonObject s) {
    JsonObject c = s["cards"].to<JsonArray>().add<JsonObject>();
    c["label"] = "Relay";
    c["value"] = digitalRead(RELAY_PIN) ? "On" : "Off";
    c["kind"] = relayEnabled ? "ok" : "off";
  });
  panel.onAction("pulse", [](JsonVariantConst) {
    if (relayEnabled) { digitalWrite(RELAY_PIN, HIGH); pulseEnd = millis() + pulseMs; }
  });

  PanelInfo info;
  info.deviceId = "DEMO";
  info.deviceName = "Web Panel";
  info.deviceDesc = "Example device";
  info.vendor = "SHN";
  info.about = "Example project using SHN_WebPanel.";
  panel.begin(info);

  JsonDocument cfg;
  panel.getConfig(cfg);
  applySettings(cfg);
  const String host = "shn-panel";
  startWifi(cfg, host);
  MDNS.begin(host.c_str());
  panel.startServer(host);
}

void loop() {
  panel.loop();
  if (pulseEnd && (int32_t)(millis() - pulseEnd) >= 0) { digitalWrite(RELAY_PIN, LOW); pulseEnd = 0; }
}
