#include "WebTask.h"

#include "web/page.h"

#include <ESPmDNS.h>
#include <algorithm>
#include <esp_heap_caps.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <lwip/sockets.h>

/** Arduino lets the Wi-Fi take up to 64 buffers of 1.6 KB, more than this device has. When they had used up the memory,
 *  nothing could be sent any more, so it was never freed again. With few buffers the others wait or are sent again. */
extern "C" esp_err_t __real_esp_wifi_init(const wifi_init_config_t *c);
extern "C" esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t *c) {
  wifi_init_config_t few = *c;
  few.tx_buf_type = 0; // set aside at the start: sending works even when everything else is full
  few.static_tx_buf_num = 6;
  few.dynamic_tx_buf_num = 0;
  few.dynamic_rx_buf_num = 12;
  few.rx_ba_win = 6;
  return __real_esp_wifi_init(&few);
}

namespace {
size_t room() { return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
/** Before the next piece is sent: waits until the ones before are on their way. */
bool waitForRoom() {
  for (int i = 0; i < 300; i++) {
    if (room() > 6000) return true;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  return false;
}
} // namespace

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
    WiFi.onEvent([this](arduino_event_id_t e, arduino_event_info_t info) {
      if (e == ARDUINO_EVENT_WIFI_STA_GOT_IP) up = true;
      else if (e == ARDUINO_EVENT_WIFI_STA_LOST_IP) up = false;
      else if (e == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) { up = false; reason = info.wifi_sta_disconnected.reason; }
    });
    if (ssid[0]) join(s.ssid, s.password);
  }

  api = new web::Api(b);
  guard.begin(random);
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.stack_size = 10240; // signing and the SD card need some
  c.max_open_sockets = 3; // every one of them can hold several KB
  c.backlog_conn = 1;     // a request that waits keeps a buffer the Wi-Fi needs for receiving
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

int WebTask::signal() const { return WiFi.RSSI(); }

void WebTask::loop() {
  if (link == Link::Bluetooth) return;
  if (link == Link::Hotspot) {
    dns.processNextRequest();
    if (hotspotAt && (int32_t)(millis() - hotspotAt) >= 0) {
      hotspotAt = 0;
      WiFi.softAP(ap, webKey, 6, 0, 4);
      esp_wifi_deauth_sta(0); // everybody
    }
    return;
  }
  uint32_t t = millis();
  if (t - checkAt < 500) return;
  checkAt = t;
  if (room() > 3000) roomAt = t;
  else if (t - roomAt > 8000 && ssid[0] && !searching) { // stuck: this drops all connections and what they hold
    roomAt = t;
    WiFi.mode(WIFI_OFF);
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);
    retryAt = t + 10000;
    return;
  }
  if (searching) search();
  bool on = up && WiFi.status() == WL_CONNECTED;
  if (!on) addr[0] = 0;
  else if (!addr[0]) {
    text::copy(addr, sizeof addr, WiFi.localIP().toString().c_str());
    if (!mdns && (mdns = MDNS.begin("meshcore"))) MDNS.addService("http", "tcp", 80);
  }
  if (on) { state = Wifi::On; retryAt = t + 10000; return; }
  if (state == Wifi::On) state = Wifi::Idle;
  if (state == Wifi::Joining) {
    uint8_t r = reason;
    if (r == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || r == WIFI_REASON_HANDSHAKE_TIMEOUT || r == WIFI_REASON_AUTH_FAIL) state = Wifi::BadPassword;
    else if (t - joinAt > 20000) state = Wifi::NoAnswer;
  }
  if (!searching && ssid[0] && (int32_t)(t - retryAt) >= 0) { WiFi.reconnect(); retryAt = t + 10000; }
}

void WebTask::changeKey(const char *key, const uint8_t random[16]) {
  text::copy(webKey, sizeof webKey, key);
  guard.begin(random);
  hotspotAt = (millis() + 1500) | 1; // after the answer to the page that asked for it
}

// ------------------------------------------------------------------ networks
void WebTask::join(const char *name, const char *pass) {
  text::copy(ssid, sizeof ssid, name);
  text::copy(password, sizeof password, pass);
  WiFi.disconnect();
  up = false;
  reason = 0;
  addr[0] = 0;
  searching = false;
  state = Wifi::Joining;
  WiFi.begin(ssid, password);
  joinAt = millis();
  retryAt = joinAt + 25000;
}

void WebTask::find() {
  if (link != Link::WiFi) return;
  if (!up) { WiFi.disconnect(); state = Wifi::Idle; } // an attempt that is still running would block the search
  retryAt = millis() + 60000;                         // and leaves time to choose
  searching = true;
  started = false;
  tries = 0;
}

/** Started without WiFi.scanNetworks(): that leaves some of the times unset and gives up after 6 seconds. */
void WebTask::search() {
  if (!started) {
    WiFi.scanDelete(); // also forgets that an earlier search has finished
    wifi_scan_config_t c = {};
    c.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    c.scan_time.active.min = 100;
    c.scan_time.active.max = 200;
    c.scan_time.passive = 200;
    if (esp_wifi_scan_start(&c, false) == ESP_OK) { started = true; searchAt = millis(); }
    else if (++tries >= 10) { found = 0; searching = false; }
    return;
  }
  int n = WiFi.scanComplete(); // negative until it is done
  if (n < 0 && millis() - searchAt < 10000) return;
  if (n < 0) found = 0; else collect(n);
  WiFi.scanDelete();
  searching = false;
}

/** Strongest first; several access points of one network count once. */
void WebTask::collect(int n) {
  found = 0;
  for (int i = 0; i < n; i++) {
    Network x;
    text::copy(x.name, sizeof x.name, WiFi.SSID(i).c_str());
    x.rssi = (int8_t)WiFi.RSSI(i);
    x.open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    if (!x.name[0]) continue;
    int at = 0;
    while (at < found && strcmp(nets[at].name, x.name)) at++;
    if (at < found) { if (nets[at].rssi >= x.rssi) continue; }
    else if (found < NETS) found++;
    else if (nets[--at].rssi >= x.rssi) continue;
    while (at && nets[at - 1].rssi < x.rssi) { nets[at] = nets[at - 1]; at--; }
    nets[at] = x;
  }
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
  bool whole = true;
  Chunks(httpd_req_t *req, SemaphoreHandle_t &lock) : r(req), l(lock) {}
  bool send(const char *d, size_t n) override {
    xSemaphoreGive(l);
    whole = whole && waitForRoom() && httpd_resp_send_chunk(r, d, n) == ESP_OK;
    xSemaphoreTake(l, portMAX_DELAY);
    return whole;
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
    for (size_t at = 0; at < web::PAGE_SIZE; at += 1400) {
      if (!waitForRoom() || httpd_resp_send_chunk(r, (const char *)web::PAGE + at, std::min<size_t>(1400, web::PAGE_SIZE - at)) != ESP_OK) return ESP_FAIL;
    }
    return httpd_resp_send_chunk(r, nullptr, 0);
  }
  if (strncmp(path, "/api/", 5)) return refuse(r, "404 Not Found", "Nothing here");

  if (post && !strcmp(path, "/api/login")) {
    char given[20];
    uint32_t t = millis(), who = visitor(r);
    bool ok;
    { Locked l(lock); if ((ok = web::param(body, "password", given, sizeof given) && guard.login(given, webKey, t, who))) snprintf(v, sizeof v, "mc=%s; HttpOnly; SameSite=Strict; Path=/", guard.cookie()); }
    if (ok) {
      httpd_resp_set_hdr(r, "Set-Cookie", v);
      return httpd_resp_sendstr(r, "ok");
    }
    return refuse(r, "400 Bad Request", guard.locked(t, who) ? "Too many tries, wait half a minute" : "Wrong password");
  }
  if (!own) { // whoever is on the hotspot has already given the password
    size_t size = sizeof v;
    bool ok = httpd_req_get_cookie_val(r, "mc", v, &size) == ESP_OK;
    if (ok) { Locked l(lock); ok = guard.knows(v); }
    if (!ok) return refuse(r, "401 Unauthorized", "Password needed");
  }

  if (post) {
    if (strcmp(path, "/api/do")) return refuse(r, "404 Not Found", "Nothing here");
    const char *wrong;
    {
      Locked l(lock);
      char before[33];
      strcpy(before, guard.cookie());
      wrong = api->act(body);
      v[0] = 0;
      if (strcmp(before, guard.cookie())) snprintf(v, sizeof v, "mc=%s; HttpOnly; SameSite=Strict; Path=/", guard.cookie());
    }
    if (v[0]) httpd_resp_set_hdr(r, "Set-Cookie", v); // whoever changed the password stays logged in
    memset(body, 0, sizeof body); // it may have held a password
    return wrong ? refuse(r, "400 Bad Request", wrong) : httpd_resp_sendstr(r, "ok");
  }
  httpd_resp_set_type(r, !strcmp(path, "/api/log") && query[0] ? "text/csv" : "application/json");
  bool known, whole;
  {
    Locked l(lock);
    Chunks out(r, lock);
    known = api->get(path, query, out);
    whole = out.whole;
  }
  if (!whole) return ESP_FAIL; // closes the connection, so that half a file does not pass for all of it
  return known ? httpd_resp_send_chunk(r, nullptr, 0) : refuse(r, "404 Not Found", "Nothing here");
}
