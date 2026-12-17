#pragma once
#include <Arduino.h>
#include "SHNPanelConfig.h"

namespace PanelAuth {
  String makePasswordHash(const String &plain);
  bool verifyPassword(const String &stored, const String &plain);
  bool constTimeEqStr(const String &a, const String &b);
  uint32_t authLockoutRemainingSec();
  void noteAuthFailure();
  void noteAuthSuccess();
  bool sessionTouch(const String &token);
  String sessionCreate();
  void sessionEnd(const String &authHeader);
  void sessionsClearAll();
}
