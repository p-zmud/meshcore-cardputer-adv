#pragma once
/* Wi-Fi and the web server. The server has a task of its own, so a slow browser never holds up the radio.
 * It touches the mesh only while it holds the lock that the main loop gives away once a round. */
#include "web/Api.h"

#include <DNSServer.h>
#include <esp_http_server.h>
#include <freertos/semphr.h>

class WebTask {
public:
  WebTask(Backend &backend, SemaphoreHandle_t &lock) : b(backend), lock(lock) {}
  /** random: 16 bytes nobody can guess. */
  bool begin(Link link, const Settings &s, const uint8_t *key, const uint8_t random[16]);
  void loop();
  const char *address() const { return addr; }
  const char *hotspot() const { return ap; }
  const char *key() const { return webKey; }
  volatile uint32_t *stackLeft = nullptr; // for the console

private:
  Backend &b;
  SemaphoreHandle_t &lock;
  Link link = Link::Bluetooth;
  char addr[24] = { 0 }, ap[33] = { 0 }, ssid[33], password[64], webKey[17];
  uint32_t retryAt = 0, checkAt = 0;
  bool mdns = false;
  DNSServer dns;
  httpd_handle_t server = nullptr;
  web::Api *api = nullptr;
  web::Guard guard;

  static esp_err_t onRequest(httpd_req_t *r);
  esp_err_t answer(httpd_req_t *r);
  esp_err_t refuse(httpd_req_t *r, const char *status, const char *why);
};
