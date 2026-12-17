/*
  SHN_WebPanel - Advanced example: climate controller

  Shows: several setting groups, validation, a write-only secret, reboot-required settings,
  live apply, actions with data, custom dashboard cards and info rows, multi-file web pages,
  factory reset button and restart hooks.

  Wiring (optional): fan GPIO25, heater GPIO26, aux GPIO27.
  Hold the BOOT button (GPIO0) for 10 seconds to restore factory settings.
*/
#include <WiFi.h>
#include <ESPmDNS.h>
#include <SHNWebPanel.h>
#include "Controller.h"

static const uint8_t OUTPUT_PINS[Controller::OUTPUTS] = {25, 26, 27};
static const uint8_t RESET_PIN = 0;

SHNWebPanel panel;
Controller controller;

static const char DEFAULTS[] = R"json({
  "device":  { "name": "climate-01", "apPassword": "change-me-123" },
  "control": { "mode": "auto", "setpoint": 24.0, "hysteresis": 1.0, "sampleSec": 2 },
  "outputs": { "fanEnabled": true, "heaterEnabled": true, "auxEnabled": true, "activeLow": false }
})json";

// Runs in the server task: check values only, never touch hardware here.
bool validate(const JsonDocument &c, String &error) {
  String name = c["device"]["name"].as<String>();
  if (name.length() < 1 || name.length() > 31) { error = "Name must be 1-31 characters."; return false; }
  for (char ch : name)
    if (!isalnum((unsigned char)ch) && ch != '-') { error = "Name: letters, digits and '-' only."; return false; }

  size_t pass = c["device"]["apPassword"].as<String>().length();
  if (pass < 8 || pass > 63) { error = "Access point password must be 8-63 characters."; return false; }

  String mode = c["control"]["mode"].as<String>();
  if (mode != "auto" && mode != "manual") { error = "Unknown mode."; return false; }
  float sp = c["control"]["setpoint"], hy = c["control"]["hysteresis"];
  int sample = c["control"]["sampleSec"];
  if (sp < 5 || sp > 40) { error = "Setpoint must be 5-40."; return false; }
  if (hy < 0.2f || hy > 5) { error = "Hysteresis must be 0.2-5."; return false; }
  if (sample < 1 || sample > 60) { error = "Sample interval must be 1-60 s."; return false; }
  return true;
}

void startWifi(const JsonDocument &cfg, const String &host) {
  JsonVariantConst n = cfg["network"];
  WiFi.mode(WIFI_AP_STA);
  WiFi.setHostname(host.c_str());

  if (!n["wifiDhcp"].as<bool>()) {
    IPAddress ip, mask, gateway, dns;
    if (ip.fromString(n["wifiIp"] | "") && mask.fromString(n["wifiMask"] | "")) {
      gateway.fromString(n["wifiGw"] | "");
      dns.fromString(n["wifiDns"] | "");
      WiFi.config(ip, gateway, mask, dns);
    }
  }
  String ssid = n["wifiSsid"] | "";
  if (ssid.length()) WiFi.begin(ssid.c_str(), n["wifiPass"] | "");
  WiFi.softAP(host.c_str(), cfg["device"]["apPassword"] | "change-me-123"); // http://192.168.4.1
}

void checkResetButton() {
  static uint32_t pressedAt = 0;
  if (digitalRead(RESET_PIN) != LOW) { pressedAt = 0; return; }
  if (!pressedAt) pressedAt = millis();
  else if (millis() - pressedAt > 10000) panel.factoryReset();
}

void setup() {
  Serial.begin(115200);
  pinMode(RESET_PIN, INPUT_PULLUP);
  controller.begin(OUTPUT_PINS);

  // 1. Register everything before begin().
  panel.addDefaults(DEFAULTS);
  panel.addSecret("device.apPassword");
  panel.requireReboot("device");
  panel.onValidate(validate);
  panel.onApply([](const JsonDocument &cfg) {
    controller.configure(cfg);
    controller.log("Settings updated");
  });
  panel.onStatus([](JsonObject status) {
    controller.fillStatus(status);
    JsonArray info = status["info"].to<JsonArray>();
    JsonArray row = info.add<JsonArray>();
    row.add("Sensor");
    row.add("Simulated");
  });
  panel.onAction("set_output", [](JsonVariantConst d) {
    if (d["id"].is<int>() && d["on"].is<bool>()) controller.setManual(d["id"], d["on"]);
  });
  panel.onAction("clear_log", [](JsonVariantConst) { controller.clearLog(); });
  panel.onBeforeRestart([]() { Serial.println("Restarting..."); });
  panel.onFactoryReset([]() { Serial.println("Restoring factory settings..."); });

  // 2. Load settings.
  PanelInfo info;
  info.deviceId = "ADV";
  info.deviceName = "Climate Controller";
  info.deviceDesc = "SHN_WebPanel advanced example";
  info.about = "Advanced example of the SHN_WebPanel library.";
  panel.begin(info);

  // 3. Apply them and start the network and the server.
  JsonDocument cfg;
  panel.getConfig(cfg);
  controller.configure(cfg);
  String host = cfg["device"]["name"].as<String>();
  startWifi(cfg, host);
  MDNS.begin(host.c_str());
  panel.startServer(host);
  controller.log("Started");
}

void loop() {
  panel.loop();
  controller.loop();
  checkResetButton();
}
