#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Climate controller with a simulated sensor, so the example runs on a bare ESP32.
// Replace readSensor() with a real driver in your own project.
class Controller {
public:
  static const int OUTPUTS = 3;              // 0 = fan, 1 = heater, 2 = aux
  void begin(const uint8_t (&pins)[OUTPUTS]);
  void configure(const JsonDocument &cfg);
  void loop();
  void setManual(int id, bool on);           // ignored in auto mode
  void clearLog();
  void log(const String &message);
  void fillStatus(JsonObject status) const;

private:
  static const int HISTORY = 40, EVENTS = 10;
  struct Event { uint32_t sec; String text; };

  uint8_t _pins[OUTPUTS] = {};
  bool _on[OUTPUTS] = {}, _enabled[OUTPUTS] = {};
  bool _auto = true, _activeLow = false;
  float _setpoint = 24, _hysteresis = 1, _temp = 22, _humidity = 45;
  uint32_t _sampleMs = 2000, _lastMs = 0;
  float _history[HISTORY] = {};
  int _historyCount = 0;
  Event _events[EVENTS];
  int _eventCount = 0;

  void readSensor();
  void set(int id, bool on);
  void write(int id);
};
