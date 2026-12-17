#include <mbedtls/md.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include "PanelAuth.h"

namespace PanelAuth {

static portMUX_TYPE s_authMux = portMUX_INITIALIZER_UNLOCKED;

// ---- Crypto / auth helpers ----------------------------------------------------

static String toHex(const uint8_t *d, size_t n) {
  static const char *hx = "0123456789abcdef";
  String out;
  out.reserve(n * 2);
  for (size_t i = 0; i < n; i++) { out += hx[(d[i] >> 4) & 0xF]; out += hx[d[i] & 0xF]; }
  return out;
}

static bool fromHex(const String &s, uint8_t *out, size_t n) {
  if (s.length() != n * 2) return false;
  for (size_t i = 0; i < n; i++) {
    int v = 0;
    for (int k = 0; k < 2; k++) {
      char c = s[i * 2 + k];
      int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
      if (d < 0) return false;
      v = (v << 4) | d;
    }
    out[i] = (uint8_t)v;
  }
  return true;
}

// Constant-time comparison (no early exit on the first differing byte).
static bool constTimeEq(const uint8_t *a, const uint8_t *b, size_t n) {
  uint8_t diff = 0;
  for (size_t i = 0; i < n; i++) diff |= a[i] ^ b[i];
  return diff == 0;
}

bool constTimeEqStr(const String &a, const String &b) {
  if (a.length() != b.length()) return false;
  return constTimeEq((const uint8_t *)a.c_str(), (const uint8_t *)b.c_str(), a.length());
}

// PBKDF2-HMAC-SHA256, one 32-byte output block (RFC 8018), built on the
// stable mbedtls HMAC primitives so it does not depend on which mbedtls
// major version the installed core ships.
static void pbkdf2Sha256(const uint8_t *pw, size_t pwLen, const uint8_t *salt, size_t saltLen,
                         uint32_t iterations, uint8_t out[32]) {
  mbedtls_md_context_t ctx;
  const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  mbedtls_md_init(&ctx);
  mbedtls_md_setup(&ctx, info, 1); // 1 = HMAC
  mbedtls_md_hmac_starts(&ctx, pw, pwLen);

  uint8_t block[64];
  size_t bl = saltLen > 60 ? 60 : saltLen;
  memcpy(block, salt, bl);
  block[bl] = 0; block[bl + 1] = 0; block[bl + 2] = 0; block[bl + 3] = 1; // INT(1), big-endian

  uint8_t u[32], t[32];
  mbedtls_md_hmac_update(&ctx, block, bl + 4);
  mbedtls_md_hmac_finish(&ctx, u);
  memcpy(t, u, 32);

  for (uint32_t i = 1; i < iterations; i++) {
    mbedtls_md_hmac_reset(&ctx);
    mbedtls_md_hmac_update(&ctx, u, 32);
    mbedtls_md_hmac_finish(&ctx, u);
    for (int k = 0; k < 32; k++) t[k] ^= u[k];
  }
  mbedtls_md_free(&ctx);
  memcpy(out, t, 32);
}

static const uint32_t PBKDF2_ITERATIONS = 3000;

String makePasswordHash(const String &plain) {
  uint8_t salt[16], dk[32];
  esp_fill_random(salt, sizeof(salt));
  pbkdf2Sha256((const uint8_t *)plain.c_str(), plain.length(), salt, sizeof(salt), PBKDF2_ITERATIONS, dk);
  return "pbkdf2$" + String(PBKDF2_ITERATIONS) + "$" + toHex(salt, sizeof(salt)) + "$" + toHex(dk, sizeof(dk));
}

bool verifyPassword(const String &stored, const String &plain) {
  if (stored.startsWith("pbkdf2$")) {
    int p1 = stored.indexOf('$', 7);
    int p2 = p1 < 0 ? -1 : stored.indexOf('$', p1 + 1);
    if (p1 < 0 || p2 < 0) return false;
    uint32_t iters = (uint32_t)stored.substring(7, p1).toInt();
    if (iters < 1 || iters > 100000) return false;
    uint8_t salt[16], want[32], got[32];
    if (!fromHex(stored.substring(p1 + 1, p2), salt, sizeof(salt))) return false;
    if (!fromHex(stored.substring(p2 + 1), want, sizeof(want))) return false;
    pbkdf2Sha256((const uint8_t *)plain.c_str(), plain.length(), salt, sizeof(salt), iters, got);
    return constTimeEq(want, got, 32);
  }
  return false;
}

// ---- login throttle + bearer-token sessions ----------------------------------------
// Brute-force throttle (applies to POST /api/auth/login only — token checks are
// a constant-time compare of a random 128-bit value and need no throttle):
// 5 consecutive failures lock logins for 5 s, doubling per further failure up to 60 s.
static uint8_t s_failCount = 0;
static uint32_t s_lockUntilMs = 0;

uint32_t authLockoutRemainingSec() {
  uint32_t until, now = millis();
  portENTER_CRITICAL(&s_authMux);
  until = s_lockUntilMs;
  portEXIT_CRITICAL(&s_authMux);
  if (until == 0) return 0;
  int32_t left = (int32_t)(until - now);
  return left > 0 ? (uint32_t)((left + 999) / 1000) : 0;
}

void noteAuthFailure() {
  portENTER_CRITICAL(&s_authMux);
  if (s_failCount < 250) s_failCount++;
  if (s_failCount >= 5) {
    uint32_t shift = s_failCount - 5;
    uint32_t secs = shift >= 4 ? 60 : (5u << shift);
    if (secs > 60) secs = 60;
    s_lockUntilMs = millis() + secs * 1000UL;
    if (s_lockUntilMs == 0) s_lockUntilMs = 1;
  }
  portEXIT_CRITICAL(&s_authMux);
}

void noteAuthSuccess() {
  portENTER_CRITICAL(&s_authMux);
  s_failCount = 0;
  s_lockUntilMs = 0;
  portEXIT_CRITICAL(&s_authMux);
}

struct Session { char token[33]; uint32_t expires; bool used; };
static Session s_sessions[SHN_PANEL_MAX_SESSIONS];

static String bearerToken(const String &authHeaderValue) {
  return authHeaderValue.startsWith("Bearer ") ? authHeaderValue.substring(7) : String("");
}

// Validates a token and, if valid, extends its expiry (sliding window).
bool sessionTouch(const String &token) {
  if (token.length() != 32) return false;
  uint32_t now = millis();
  bool ok = false;
  portENTER_CRITICAL(&s_authMux);
  for (int i = 0; i < SHN_PANEL_MAX_SESSIONS; i++) {
    if (!s_sessions[i].used) continue;
    if (!constTimeEq((const uint8_t *)s_sessions[i].token, (const uint8_t *)token.c_str(), 32)) continue;
    if ((int32_t)(s_sessions[i].expires - now) > 0) {
      s_sessions[i].expires = now + SHN_PANEL_SESSION_MS;
      ok = true;
    } else {
      s_sessions[i].used = false; // expired
    }
    break;
  }
  portEXIT_CRITICAL(&s_authMux);
  return ok;
}

String sessionCreate() {
  uint8_t raw[16];
  esp_fill_random(raw, sizeof(raw));
  String token = toHex(raw, sizeof(raw)); // 32 hex chars
  uint32_t now = millis();

  portENTER_CRITICAL(&s_authMux);
  int slot = -1;
  for (int i = 0; i < SHN_PANEL_MAX_SESSIONS && slot < 0; i++) {
    if (!s_sessions[i].used || (int32_t)(s_sessions[i].expires - now) <= 0) slot = i;
  }
  if (slot < 0) { // all slots busy: replace the one closest to expiry
    slot = 0;
    for (int i = 1; i < SHN_PANEL_MAX_SESSIONS; i++) {
      if ((int32_t)(s_sessions[i].expires - s_sessions[slot].expires) < 0) slot = i;
    }
  }
  memcpy(s_sessions[slot].token, token.c_str(), 32);
  s_sessions[slot].token[32] = 0;
  s_sessions[slot].expires = now + SHN_PANEL_SESSION_MS;
  s_sessions[slot].used = true;
  portEXIT_CRITICAL(&s_authMux);
  return token;
}

void sessionsClearAll() {
  portENTER_CRITICAL(&s_authMux);
  for (int i = 0; i < SHN_PANEL_MAX_SESSIONS; i++) s_sessions[i].used = false;
  portEXIT_CRITICAL(&s_authMux);
}


void sessionEnd(const String &authHeader) {
  String token = bearerToken(authHeader);
  if (token.length() != 32) return;
  portENTER_CRITICAL(&s_authMux);
  for (int i = 0; i < SHN_PANEL_MAX_SESSIONS; i++)
    if (s_sessions[i].used && constTimeEq((const uint8_t *)s_sessions[i].token, (const uint8_t *)token.c_str(), 32)) s_sessions[i].used = false;
  portEXIT_CRITICAL(&s_authMux);
}

} // namespace PanelAuth
