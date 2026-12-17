#include "PanelLog.h"

#include <stdarg.h>
#include <esp_log.h>

uint8_t g_logLevel = LOG_INFO; // overwritten from saved config at boot — see SHNWebPanel.cpp

LogStream LogE(LOG_ERROR);
LogStream LogW(LOG_WARN);
LogStream LogI(LOG_INFO);
LogStream LogD(LOG_DEBUG);

void LogStream::printf(const char *fmt, ...) {
  if (!active()) return;

  char buf[256];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);

  Serial.print(buf);
}

void setMcuLogLevel(uint8_t level) {
#ifdef ESP32
  esp_log_level_t l = ESP_LOG_WARN;
  switch (level) {
    case LOG_NONE:  l = ESP_LOG_NONE;  break;
    case LOG_ERROR: l = ESP_LOG_ERROR; break;
    case LOG_WARN:
    case LOG_INFO:  l = ESP_LOG_WARN;  break;
    default:        l = ESP_LOG_INFO;  break;
  }
  esp_log_level_set("*", l);
#endif
}
