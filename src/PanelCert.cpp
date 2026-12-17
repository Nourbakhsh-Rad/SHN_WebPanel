#include "SHNPanelConfig.h"
#if SHN_PANEL_HTTPS
#include <Preferences.h>
#include <esp_system.h>
#include <mbedtls/pk.h>
#include <mbedtls/ecp.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/bignum.h>
#include <mbedtls/version.h>
#include "PanelCert.h"

namespace PanelCert {

struct GenJob {
  String cn;
  String certPem, keyPem;
  volatile bool done = false;
  bool ok = false;
};

static bool generate(const String &cn, String &certPem, String &keyPem) {
  mbedtls_pk_context key;
  mbedtls_x509write_cert crt;
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context drbg;
  mbedtls_mpi serial;

  mbedtls_pk_init(&key);
  mbedtls_x509write_crt_init(&crt);
  mbedtls_entropy_init(&entropy);
  mbedtls_ctr_drbg_init(&drbg);
  mbedtls_mpi_init(&serial);

  static char certBuf[1400];
  static char keyBuf[600];
  bool ok = false;
  const char *pers = "shnpanel-cert";
  String subject = "CN=" + cn + ",O=SHN_WebPanel";

  do {
    if (mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, (const unsigned char *)pers, strlen(pers)) != 0) break;
    if (mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) != 0) break;
    if (mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), mbedtls_ctr_drbg_random, &drbg) != 0) break;

    mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&crt, &key);
    mbedtls_x509write_crt_set_issuer_key(&crt, &key);
    if (mbedtls_x509write_crt_set_subject_name(&crt, subject.c_str()) != 0) break;
    if (mbedtls_x509write_crt_set_issuer_name(&crt, subject.c_str()) != 0) break;
#if MBEDTLS_VERSION_NUMBER >= 0x03040000
    // mbedtls >= 3.4 (ESP32 Arduino core 3.x / IDF 5.x): the mpi-based
    // set_serial() is gone; the serial is passed as raw big-endian bytes.
    // Random, positive (top bit clear) and non-zero.
    {
      unsigned char ser[8];
      esp_fill_random(ser, sizeof(ser));
      ser[0] &= 0x7F;
      ser[sizeof(ser) - 1] |= 0x01;
      if (mbedtls_x509write_crt_set_serial_raw(&crt, ser, sizeof(ser)) != 0) break;
    }
#else
    if (mbedtls_mpi_lset(&serial, (long)((esp_random() & 0x7FFFFFFF) | 1)) != 0) break;
    if (mbedtls_x509write_crt_set_serial(&crt, &serial) != 0) break;
#endif
    // The device has no RTC at boot, so use a wide fixed validity window.
    if (mbedtls_x509write_crt_set_validity(&crt, "20240101000000", "20740101000000") != 0) break;
    if (mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1) != 0) break;

    if (mbedtls_x509write_crt_pem(&crt, (unsigned char *)certBuf, sizeof(certBuf), mbedtls_ctr_drbg_random, &drbg) != 0) break;
    if (mbedtls_pk_write_key_pem(&key, (unsigned char *)keyBuf, sizeof(keyBuf)) != 0) break;

    certPem = String(certBuf);
    keyPem = String(keyBuf);
    ok = true;
  } while (0);

  mbedtls_mpi_free(&serial);
  mbedtls_ctr_drbg_free(&drbg);
  mbedtls_entropy_free(&entropy);
  mbedtls_x509write_crt_free(&crt);
  mbedtls_pk_free(&key);
  return ok;
}

// Key generation + signing needs far more stack than loopTask has spare, so it
// runs in a short-lived task with its own 16 KB stack; get() waits for it.
static void genTask(void *p) {
  auto *job = static_cast<GenJob *>(p);
  job->ok = generate(job->cn, job->certPem, job->keyPem);
  job->done = true;
  vTaskDelete(nullptr);
}

static bool generateInTask(const String &cn, String &certPem, String &keyPem) {
  static GenJob job; // static: the task may outlive a timed-out wait
  job.cn = cn; job.certPem = ""; job.keyPem = ""; job.done = false; job.ok = false;
  if (xTaskCreate(genTask, "cert_gen", 16384, &job, 1, nullptr) != pdPASS) return false;
  for (int i = 0; i < 300 && !job.done; i++) vTaskDelay(pdMS_TO_TICKS(100)); // up to 30 s
  if (!job.done || !job.ok) return false;
  certPem = job.certPem;
  keyPem = job.keyPem;
  return true;
}

bool get(const String &commonName, String &cert, String &key) {
  Preferences p;
  if (p.begin("shnp-tls", true)) { cert = p.getString("cert", ""); key = p.getString("key", ""); p.end(); }
  if (cert.length() && key.length()) return true;
  if (!generateInTask(commonName, cert, key)) return false;
  if (p.begin("shnp-tls", false)) { p.putString("cert", cert); p.putString("key", key); p.end(); }
  return true;
}

} // namespace PanelCert
#endif
