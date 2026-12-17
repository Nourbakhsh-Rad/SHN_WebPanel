#pragma once
#include <Arduino.h>
namespace PanelCert {
  // Per-device ECDSA certificate, generated on first use and kept in NVS.
  bool get(const String &commonName, String &cert, String &key);
}
