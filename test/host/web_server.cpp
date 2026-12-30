// Serves the web page with made-up data on this computer only: web_server [port], then http://127.0.0.1:8080
// The password is k7mw-2xpt.
#include "core/radiolog.h"
#include "demo.h"
#include "web/Api.h"
#include "web/page.h"

#include <arpa/inet.h>
#include <signal.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

struct Out : web::Sink { std::string s; bool send(const char *d, size_t n) override { s.append(d, n); return true; } };

static std::string headerOf(const std::string &r, const char *name) {
  size_t p = r.find(std::string("\r\n") + name + ": ");
  if (p == std::string::npos) return "";
  p += strlen(name) + 4;
  return r.substr(p, r.find("\r\n", p) - p);
}

int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN);
  static Fake f;
  demo::fill(f);
  f.stat.link = Link::WiFi;
  static web::Api api(f);
  web::Guard guard;
  uint8_t r[16];
  for (auto &x : r) x = rand();
  guard.begin(r);
  for (const char *day : { "2026-12-26", "2026-12-27" }) f.files.f[std::string(RadioLog::FOLDER) + "/" + day + ".csv"] = std::string(RadioLog::HEADER) + day + "T09:00:00Z,60,rx,Advert,-101,-3.25,2,120,a1b2,,,,,,,,flood\n";
  int port = argc > 1 ? atoi(argv[1]) : 8080, s = socket(AF_INET, SOCK_STREAM, 0), on = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
  sockaddr_in a{};
  a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(s, (sockaddr *)&a, sizeof a) || listen(s, 8)) { perror("port"); return 1; }
  time_t t0 = time(nullptr);
  uint32_t ms0 = f.t;
  while (true) {
    int c = accept(s, nullptr, nullptr);
    f.t = ms0 + (uint32_t)(time(nullptr) - t0) * 1000;
    if (f.tr.state == 1 && f.t - f.tr.ms > 3000) { f.tr.state = 2; f.tr.hops = 1; f.tr.hashSize = 2; memcpy(f.tr.hash, f.tr.key, 2); f.tr.snr4[0] = 13; f.tr.snr4[1] = 22; f.tr.ms = 1240; }
    std::string q;
    char b[2048];
    size_t head = std::string::npos, want = 0;
    timeval tv{ 2, 0 };
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    while (head == std::string::npos || q.size() < want) {
      ssize_t n = read(c, b, sizeof b);
      if (n <= 0) break;
      q.append(b, n);
      if (head == std::string::npos && (head = q.find("\r\n\r\n")) != std::string::npos) want = head + 4 + atoi(headerOf(q, "Content-Length").c_str());
    }
    if (head == std::string::npos) { close(c); continue; }
    bool post = !q.compare(0, 5, "POST ");
    std::string url = q.substr(post ? 5 : 4), body = q.substr(head + 4), cookie = headerOf(q, "Cookie"), extra, query;
    url = url.substr(0, url.find(' '));
    if (size_t p = url.find('?'); p != std::string::npos) { query = url.substr(p + 1); url.resize(p); }
    if (size_t p = cookie.find("mc="); p != std::string::npos) cookie = cookie.substr(p + 3, 32);
    int status = 200;
    Out o;
    const char *type = "application/json";
    if (!web::Guard::hostOk(headerOf(q, "Host").c_str(), "127.0.0.1") || (post && headerOf(q, "X-MeshCore") != "1")) status = 403;
    else if (url == "/") { type = "text/html; charset=utf-8"; o.s.assign((const char *)web::PAGE, web::PAGE_SIZE); extra = std::string("Content-Encoding: gzip\r\nContent-Security-Policy: ") + web::POLICY + "\r\n"; }
    else if (url == "/api/login") {
      char p[20];
      if (web::param(body.c_str(), "password", p, sizeof p) && guard.login(p, f.set.webKey, f.t)) extra = std::string("Set-Cookie: mc=") + guard.cookie() + "; HttpOnly; SameSite=Strict; Path=/\r\n";
      else { status = 400; o.s = guard.locked(f.t) ? "Too many tries, wait half a minute" : "Wrong password"; }
    } else if (!guard.knows(cookie.c_str())) status = 401;
    else if (post) {
      const char *e = url == "/api/do" ? api.act(body.c_str()) : "What?";
      if (f.tr.state == 1 && !f.tr.ms) f.tr.ms = f.t;
      if (e) { status = 400; o.s = e; }
    } else if (!api.get(url.c_str(), query.c_str(), o)) status = 404;
    std::string h = "HTTP/1.1 " + std::to_string(status) + " x\r\nContent-Type: " + type + "\r\nCache-Control: no-store\r\n" + extra + "Content-Length: " + std::to_string(o.s.size()) + "\r\nConnection: close\r\n\r\n" + o.s;
    for (size_t i = 0; i < h.size();) { ssize_t n = write(c, h.data() + i, h.size() - i); if (n <= 0) break; i += n; }
    close(c);
  }
}
