#include "Controller.h"

static const char *NAMES[Controller::OUTPUTS] = {"Fan", "Heater", "Aux"};
static const char *ENABLE_KEYS[Controller::OUTPUTS] = {"fanEnabled", "heaterEnabled", "auxEnabled"};

void Controller::begin(const uint8_t (&pins)[OUTPUTS]) {
  for (int i = 0; i < OUTPUTS; i++) {
    _pins[i] = pins[i];
    pinMode(_pins[i], OUTPUT);
  }
}

void Controller::configure(const JsonDocument &cfg) {
  _auto       = cfg["control"]["mode"] == "auto";
  _setpoint   = cfg["control"]["setpoint"];
  _hysteresis = cfg["control"]["hysteresis"];
  _sampleMs   = cfg["control"]["sampleSec"].as<uint32_t>() * 1000UL;
  _activeLow  = cfg["outputs"]["activeLow"];
  for (int i = 0; i < OUTPUTS; i++) {
    _enabled[i] = cfg["outputs"][ENABLE_KEYS[i]];
    if (!_enabled[i]) _on[i] = false;
    write(i);
  }
}

void Controller::write(int id) { digitalWrite(_pins[id], _on[id] != _activeLow ? HIGH : LOW); }

void Controller::set(int id, bool on) {
  on = on && _enabled[id];
  if (_on[id] == on) return;
  _on[id] = on;
  write(id);
  log(String(NAMES[id]) + (on ? " on" : " off"));
}

void Controller::setManual(int id, bool on) {
  if (!_auto && id >= 0 && id < OUTPUTS) set(id, on);
}

void Controller::readSensor() {
  float ambient = 23.0f + 3.0f * sinf(millis() / 60000.0f);
  _temp += (ambient - _temp) * 0.05f + (_on[1] ? 0.35f : 0) - (_on[0] ? 0.35f : 0);
  _humidity = constrain(45.0f + (24.0f - _temp) * 2.0f, 20.0f, 80.0f);
}

void Controller::loop() {
  if (millis() - _lastMs < _sampleMs) return;
  _lastMs = millis();
  readSensor();

  if (_historyCount == HISTORY) {
    memmove(_history, _history + 1, sizeof(float) * (HISTORY - 1));
    _historyCount--;
  }
  _history[_historyCount++] = _temp;

  if (!_auto) return;
  if (_temp < _setpoint - _hysteresis) set(1, true);
  else if (_temp >= _setpoint) set(1, false);
  if (_temp > _setpoint + _hysteresis) set(0, true);
  else if (_temp <= _setpoint) set(0, false);
}

void Controller::log(const String &message) {
  if (_eventCount == EVENTS) {
    for (int i = 1; i < EVENTS; i++) _events[i - 1] = _events[i];
    _eventCount--;
  }
  _events[_eventCount++] = {(uint32_t)(millis() / 1000UL), message};
}

void Controller::clearLog() { _eventCount = 0; }

void Controller::fillStatus(JsonObject status) const {
  JsonObject c = status["climate"].to<JsonObject>();
  c["temperature"] = roundf(_temp * 10) / 10;
  c["humidity"] = roundf(_humidity);
  c["setpoint"] = _setpoint;
  c["auto"] = _auto;

  JsonArray outputs = c["outputs"].to<JsonArray>();
  for (int i = 0; i < OUTPUTS; i++) {
    JsonObject o = outputs.add<JsonObject>();
    o["name"] = NAMES[i];
    o["on"] = _on[i];
    o["enabled"] = _enabled[i];
  }
  JsonArray history = c["history"].to<JsonArray>();
  for (int i = 0; i < _historyCount; i++) history.add(roundf(_history[i] * 10) / 10);
  JsonArray events = c["events"].to<JsonArray>();
  for (int i = _eventCount - 1; i >= 0; i--) {
    JsonArray row = events.add<JsonArray>();
    row.add(_events[i].sec);
    row.add(_events[i].text);
  }

  // Dashboard cards need no JavaScript.
  JsonArray cards = status["cards"].to<JsonArray>();
  JsonObject t = cards.add<JsonObject>();
  t["label"] = "Temperature";
  t["value"] = String(_temp, 1) + " \u00b0C";
  t["sub"] = "Setpoint " + String(_setpoint, 1) + " \u00b0C";
  t["kind"] = fabsf(_temp - _setpoint) <= _hysteresis ? "ok" : "warn";
  JsonObject h = cards.add<JsonObject>();
  h["label"] = "Humidity";
  h["value"] = String(_humidity, 0) + " %";
  h["sub"] = _auto ? "Automatic mode" : "Manual mode";
}
