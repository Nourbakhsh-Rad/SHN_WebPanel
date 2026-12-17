#pragma once

#include <Arduino.h>


// Leveled serial logging: use LogE / LogW / LogI / LogD like Serial (print, println, printf).
// The level comes from the "system.logLevel" setting and applies without a reboot.

enum LogLevel : uint8_t {
  LOG_NONE  = 0,
  LOG_ERROR = 1,
  LOG_WARN  = 2,
  LOG_INFO  = 3,
  LOG_DEBUG = 4,
};

// Current runtime level.
extern uint8_t g_logLevel;

class LogStream {
public:
  explicit LogStream(uint8_t level) : _level(level) {}

  template<typename T> void print(T v)   { if (active()) Serial.print(v); }
  template<typename T> void println(T v) { if (active()) Serial.println(v); }
  void println()                         { if (active()) Serial.println(); }

  // printf-style; output longer than the buffer is truncated.
  void printf(const char *fmt, ...) __attribute__((format(printf, 2, 3)));

private:
  bool active() const { return g_logLevel >= _level; }
  uint8_t _level;
};

extern LogStream LogE; // LOG_ERROR
extern LogStream LogW; // LOG_WARN
extern LogStream LogI; // LOG_INFO
extern LogStream LogD; // LOG_DEBUG

// Maps the panel log level onto the ESP-IDF log level.
void setMcuLogLevel(uint8_t level);
