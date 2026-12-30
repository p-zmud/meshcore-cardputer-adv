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
  // Wi-Fi networks, see Backend
  void find();
  int networks() const { return searching ? -1 : found; }
  bool network(int i, Network &n) const { if (i < 0 || i >= found) return false; n = nets[i]; return true; }
  void join(const char *name, const char *password);
  Wifi wifi() const { return state; }
  int signal() const; // of the Wi-Fi in dBm, 0: not connected
  int lostBy() const { return reason; } // wifi_err_reason_t
  /** A new password for the page and the hotspot. Everybody has to log in again. The main loop or a request holds the lock. */
  void changeKey(const char *key, const uint8_t random[16]);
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
  static constexpr int NETS = 24;
  Network nets[NETS];
  int found = 0, tries = 0;
  bool searching = false, started = false;
  Wifi state = Wifi::Idle;
  uint32_t joinAt = 0, searchAt = 0, hotspotAt = 0;
  volatile bool up = false;    // set by the task of the Wi-Fi events
  volatile uint8_t reason = 0; // of the last failed attempt
  void search();
  void collect(int n);
  DNSServer dns;
  httpd_handle_t server = nullptr;
  web::Api *api = nullptr;
  web::Guard guard;

  uint32_t roomAt = 0; // when there was enough memory last
  static esp_err_t onRequest(httpd_req_t *r);
  esp_err_t answer(httpd_req_t *r);
  esp_err_t refuse(httpd_req_t *r, const char *status, const char *why);
};
