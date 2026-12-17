// TLS listener (:443) using ESP-IDF esp_https_server. Runs in its own task.
#include "SHNPanelConfig.h"
#if SHN_PANEL_HTTPS
#include <LittleFS.h>
#include <esp_idf_version.h>
#include "SHNWebPanel.h"
#include "PanelCert.h"

static String header(httpd_req_t *req, const char *name) {
  char buf[128] = {0};
  return httpd_req_get_hdr_value_str(req, name, buf, sizeof(buf)) == ESP_OK ? String(buf) : String();
}

static const char *statusLine(int code) {
  switch (code) {
    case 200: return "200 OK";
    case 400: return "400 Bad Request";
    case 401: return "401 Unauthorized";
    case 403: return "403 Forbidden";
    case 404: return "404 Not Found";
    case 413: return "413 Payload Too Large";
    case 429: return "429 Too Many Requests";
    default:  return "500 Internal Server Error";
  }
}

esp_err_t SHNWebPanel::_httpsHandler(httpd_req_t *req) {
  SHNWebPanel *self = (SHNWebPanel *)req->user_ctx;
  String uri = req->uri;
  int q = uri.indexOf('?');
  if (q >= 0) uri = uri.substring(0, q);

  if (uri.startsWith("/api/")) {
    String body, out;
    int code;
    if (req->content_len > SHN_PANEL_MAX_BODY) {
      code = 413;
      out = "{\"ok\":false,\"error\":{\"code\":\"TOO_LARGE\",\"message\":\"Request body too large.\"}}";
    } else {
      char buf[256];
      int left = req->content_len;
      while (left > 0) {
        int n = httpd_req_recv(req, buf, left < (int)sizeof(buf) ? left : (int)sizeof(buf));
        if (n <= 0) return ESP_FAIL;
        body.concat(buf, n);
        left -= n;
      }
      code = self->_api(req->method == HTTP_POST, uri, header(req, "Authorization"), header(req, "X-Panel"), body, out);
    }
    httpd_resp_set_status(req, statusLine(code));
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, out.c_str(), out.length());
  }

  if (uri == "/") uri = "/index.html";
  if (!LittleFS.exists(uri)) return httpd_resp_send_404(req);
  File f = LittleFS.open(uri, "r");
  httpd_resp_set_type(req, _contentType(uri));
  char buf[512];
  size_t n;
  while ((n = f.read((uint8_t *)buf, sizeof(buf))) > 0) {
    if (httpd_resp_send_chunk(req, buf, n) != ESP_OK) { f.close(); return ESP_FAIL; }
  }
  f.close();
  return httpd_resp_send_chunk(req, NULL, 0);
}

bool SHNWebPanel::_startHttps(const String &hostname) {
  if (!PanelCert::get(hostname, _cert, _key)) { LogE.println("[panel] certificate generation failed, HTTP only"); return false; }
  httpd_ssl_config_t conf = HTTPD_SSL_CONFIG_DEFAULT();
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(4, 4, 0)
  conf.servercert = (const uint8_t *)_cert.c_str();
  conf.servercert_len = _cert.length() + 1;
#else
  conf.cacert_pem = (const uint8_t *)_cert.c_str();
  conf.cacert_len = _cert.length() + 1;
#endif
  conf.prvtkey_pem = (const uint8_t *)_key.c_str();
  conf.prvtkey_len = _key.length() + 1;
  conf.httpd.uri_match_fn = httpd_uri_match_wildcard;
  if (httpd_ssl_start(&_https, &conf) != ESP_OK) return false;
  httpd_uri_t get = {}, post = {};
  get.uri = "/*";  get.method = HTTP_GET;   get.handler = _httpsHandler;  get.user_ctx = this;
  post.uri = "/*"; post.method = HTTP_POST; post.handler = _httpsHandler; post.user_ctx = this;
  httpd_register_uri_handler(_https, &get);
  httpd_register_uri_handler(_https, &post);
  return true;
}
#endif
