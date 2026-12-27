#include "WebTask.h"

#include "web/page.h"

#include <ESPmDNS.h>
#include <WiFi.h>
#include <lwip/sockets.h>

bool WebTask::begin(Link l, const Settings &s, const uint8_t *key, const uint8_t random[16]) {
  link = l;
  text::copy(ssid, sizeof ssid, s.ssid);
  text::copy(password, sizeof password, s.password);
  text::copy(webKey, sizeof webKey, s.webKey);
  WiFi.persistent(false); // the settings live on the card, not in the flash of the device
  if (link == Link::Hotspot) {
    snprintf(ap, sizeof ap, "Cardputer-%02X%02X", key[0], key[1]);
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(ap, webKey, 6, 0, 4)) return false;
    text::copy(addr, sizeof addr, WiFi.softAPIP().toString().c_str());
    dns.start(53, "*", WiFi.softAPIP()); // phones open the page by themselves
  } else {
    WiFi.setHostname("meshcore");
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid, password);
    retryAt = millis() + 15000;
  }

  api = new web::Api(b);
  guard.begin(random);
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.stack_size = 10240; // signing and the SD card need some
  c.max_open_sockets = 5;
  c.lru_purge_enable = true;
  c.uri_match_fn = httpd_uri_match_wildcard;
  if (httpd_start(&server, &c) != ESP_OK) return false;
  for (httpd_method_t m : { HTTP_GET, HTTP_POST }) {
    httpd_uri_t u = {};
    u.uri = "/*";
    u.method = m;
    u.handler = onRequest;
    u.user_ctx = this;
    httpd_register_uri_handler(server, &u);
  }
  return true;
}

void WebTask::loop() {
  if (link == Link::Bluetooth) return;
  if (link == Link::Hotspot) { dns.processNextRequest(); return; }
  uint32_t t = millis();
  if (t - checkAt < 500) return;
  checkAt = t;
  bool on = WiFi.status() == WL_CONNECTED;
  if (!on) addr[0] = 0;
  else if (!addr[0]) {
    text::copy(addr, sizeof addr, WiFi.localIP().toString().c_str());
    if (!mdns && (mdns = MDNS.begin("meshcore"))) MDNS.addService("http", "tcp", 80);
  }
  if (on) retryAt = t + 10000;
  else if ((int32_t)(t - retryAt) >= 0) { WiFi.reconnect(); retryAt = t + 10000; }
}

// ------------------------------------------------------------------ requests, in the task of the server
namespace {
struct Locked {
  SemaphoreHandle_t &l;
  explicit Locked(SemaphoreHandle_t &lock) : l(lock) { xSemaphoreTake(l, portMAX_DELAY); }
  ~Locked() { xSemaphoreGive(l); }
};
/** Sends without the lock, so the radio goes on while the browser takes its time. */
struct Chunks : web::Sink {
  httpd_req_t *r;
  SemaphoreHandle_t &l;
  Chunks(httpd_req_t *req, SemaphoreHandle_t &lock) : r(req), l(lock) {}
  bool send(const char *d, size_t n) override {
    xSemaphoreGive(l);
    bool ok = httpd_resp_send_chunk(r, d, n) == ESP_OK;
    xSemaphoreTake(l, portMAX_DELAY);
    return ok;
  }
};
/** IPv4 address of the other side. The server listens on IPv6 sockets, which carry it in the last four bytes. */
uint32_t visitor(httpd_req_t *r) {
  sockaddr_storage a = {};
  socklen_t n = sizeof a;
  if (getpeername(httpd_req_to_sockfd(r), (sockaddr *)&a, &n)) return 0;
  if (a.ss_family == AF_INET6) { uint32_t v; memcpy(&v, (uint8_t *)&((sockaddr_in6 *)&a)->sin6_addr + 12, 4); return v; }
  return ((sockaddr_in *)&a)->sin_addr.s_addr;
}
} // namespace

esp_err_t WebTask::onRequest(httpd_req_t *r) {
  auto *w = (WebTask *)r->user_ctx;
  esp_err_t e = w->answer(r);
  if (w->stackLeft) *w->stackLeft = uxTaskGetStackHighWaterMark(nullptr);
  return e;
}

esp_err_t WebTask::refuse(httpd_req_t *r, const char *status, const char *why) {
  httpd_resp_set_status(r, status);
  httpd_resp_set_type(r, "text/plain; charset=utf-8");
  return httpd_resp_sendstr(r, why);
}

esp_err_t WebTask::answer(httpd_req_t *r) {
  static char body[1100], path[72], query[120]; // one request at a time
  char host[64] = "", v[80] = "", at[24];
  { Locked l(lock); strcpy(at, addr); }
  const bool post = r->method == HTTP_POST, own = link == Link::Hotspot;

  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_set_hdr(r, "X-Content-Type-Options", "nosniff");
  httpd_req_get_hdr_value_str(r, "Host", host, sizeof host);
  size_t n = strcspn(r->uri, "?");
  if (n >= sizeof path || strlen(r->uri + n) >= sizeof query) return refuse(r, "414 URI Too Long", "Too long");
  memcpy(path, r->uri, n);
  path[n] = 0;
  strcpy(query, r->uri[n] ? r->uri + n + 1 : "");

  if (!web::Guard::hostOk(host, at)) {
    if (own && !post) { // whatever a phone asks for on the hotspot leads to the page
      snprintf(v, sizeof v, "http://%s/", at);
      httpd_resp_set_status(r, "302 Found");
      httpd_resp_set_hdr(r, "Location", v);
      return httpd_resp_send(r, nullptr, 0);
    }
    return refuse(r, "403 Forbidden", "Open this page by its address");
  }
  if (post) { // other web pages cannot send this header
    if (httpd_req_get_hdr_value_str(r, "X-MeshCore", v, sizeof v) != ESP_OK || strcmp(v, "1")) return refuse(r, "403 Forbidden", "Not from this page");
    if (r->content_len >= sizeof body) return refuse(r, "413 Payload Too Large", "Too long");
    size_t got = 0;
    while (got < r->content_len) {
      int k = httpd_req_recv(r, body + got, r->content_len - got);
      if (k <= 0) return ESP_FAIL;
      got += k;
    }
    body[got] = 0;
  }

  if (!post && !strcmp(path, "/")) {
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(r, "Content-Security-Policy", web::POLICY);
    httpd_resp_set_hdr(r, "Referrer-Policy", "no-referrer");
    return httpd_resp_send(r, (const char *)web::PAGE, web::PAGE_SIZE);
  }
  if (strncmp(path, "/api/", 5)) return refuse(r, "404 Not Found", "Nothing here");

  if (post && !strcmp(path, "/api/login")) {
    char given[20];
    uint32_t t = millis(), who = visitor(r);
    if (web::param(body, "password", given, sizeof given) && guard.login(given, webKey, t, who)) {
      snprintf(v, sizeof v, "mc=%s; HttpOnly; SameSite=Strict; Path=/", guard.cookie());
      httpd_resp_set_hdr(r, "Set-Cookie", v);
      return httpd_resp_sendstr(r, "ok");
    }
    return refuse(r, "400 Bad Request", guard.locked(t, who) ? "Too many tries, wait half a minute" : "Wrong password");
  }
  if (!own) { // whoever is on the hotspot has already given the password
    size_t size = sizeof v;
    if (httpd_req_get_cookie_val(r, "mc", v, &size) != ESP_OK || !guard.knows(v)) return refuse(r, "401 Unauthorized", "Password needed");
  }

  if (post) {
    if (strcmp(path, "/api/do")) return refuse(r, "404 Not Found", "Nothing here");
    const char *wrong;
    { Locked l(lock); wrong = api->act(body); }
    memset(body, 0, sizeof body); // it may have held a password
    return wrong ? refuse(r, "400 Bad Request", wrong) : httpd_resp_sendstr(r, "ok");
  }
  httpd_resp_set_type(r, "application/json");
  bool known;
  {
    Locked l(lock);
    Chunks out(r, lock);
    known = api->get(path, query, out);
  }
  return known ? httpd_resp_send_chunk(r, nullptr, 0) : refuse(r, "404 Not Found", "Nothing here");
}
