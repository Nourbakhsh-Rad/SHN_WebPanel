#pragma once
// Build options. Edit here (Arduino IDE) or pass as build_flags (PlatformIO).
#ifndef SHN_PANEL_HTTPS
#define SHN_PANEL_HTTPS 1
#endif
#ifndef SHN_PANEL_OTA
#define SHN_PANEL_OTA 0
#endif
#ifndef SHN_PANEL_MAX_SESSIONS
#define SHN_PANEL_MAX_SESSIONS 4
#endif
#ifndef SHN_PANEL_SESSION_MS
#define SHN_PANEL_SESSION_MS (30UL * 60UL * 1000UL)
#endif
#ifndef SHN_PANEL_MIN_PASSWORD
#define SHN_PANEL_MIN_PASSWORD 6
#endif
#ifndef SHN_PANEL_MIN_RSSI
#define SHN_PANEL_MIN_RSSI (-85)
#endif
#ifndef SHN_PANEL_MAX_BODY
#define SHN_PANEL_MAX_BODY 4096
#endif
