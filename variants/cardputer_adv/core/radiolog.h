#pragma once
/* What the radio hears and sends, one line per event, to compare places and antennas later. Never the text of a message. */
#include "chatstore.h"
#include "heard.h"

#include <stdarg.h>
#include <stdio.h>
#include <time.h>

class RadioLog {
public:
  static constexpr const char *HEADER = "time,up,event,type,rssi,snr,hops,bytes,station,noise,battery,lat,lon,received,sent,damaged,info\n";
  static constexpr int32_t FULL = 4 << 20; // bytes per day, far more than a busy day needs
  static constexpr const char *FOLDER = "/meshcore_custom/log";
  bool on = false;

  explicit RadioLog(chat::Files &files, const char *folder = FOLDER) : _files(files), _dir(folder) {}

  /** Often. Writes at most once a minute: the radio and the card share their wires. */
  void loop(uint32_t utc, bool sure, uint32_t ms) {
    if (_n && (sure != _sure || (sure && utc / 86400 != _utc / 86400))) flush(); // these lines belong to the file before
    _utc = utc;
    _sure = sure;
    _ms = ms;
    if (_n && ms - _written >= 60000) flush();
  }

  void received(const radio::PacketNote &p) {
    char from[13];
    text::hex(from, p.from.key, p.from.len);
    row("rx", "%s,%d,%.2f,%u,%u,%s,,,,,,,,%s", radio::typeName(p.type), p.rssi, p.snr4 / 4.0, p.hops, p.len, from, p.flood ? "flood" : "routed");
  }
  void sent(uint8_t type, uint8_t hops, int len, bool flood, bool ok) { row(ok ? "tx" : "tx-failed", "%s,,,%u,%d,,,,,,,,,%s", radio::typeName(type), hops, len, flood ? "flood" : "routed"); }
  void damaged(uint32_t total) { row("bad", ",,,,,,,,,,,,%u,", (unsigned)total); }
  /** Somebody passed our message on, or answered and told how well it hears us. */
  void repeated(const uint8_t *by, uint8_t len) { char h[13]; text::hex(h, by, len > 6 ? 6 : len); row("repeated", ",,,,,%s,,,,,,,,", h); }
  void hearsUs(const uint8_t *key, int8_t snr4) { char h[13]; text::hex(h, key, 6); row("hears", ",,%.2f,,,%s,,,,,,,,", snr4 / 4.0, h); }
  void status(int noise, int battery, bool fix, double lat, double lon, uint32_t rx, uint32_t tx, uint32_t bad, const char *info = "") {
    char at[32] = ",";
    if (fix) snprintf(at, sizeof at, "%.5f,%.5f", lat, lon);
    row("status", ",,,,,,%d,%d,%s,%u,%u,%u,%s", noise, battery, at, (unsigned)rx, (unsigned)tx, (unsigned)bad, info);
  }
  /** Anything else, without commas: the settings of the radio at the start, Wi-Fi coming and going. */
  void note(const char *event, const char *info) { row(event, ",,,,,,,,,,,,,%s", info); }

  void flush() {
    if (!_n) return;
    _written = _ms;
    _failed = true;
    char path[80], day[16] = "no-clock"; // GPS or a phone soon sets it, "up" tells the time of these lines
    if (_sure) stamp(day, sizeof day, "%Y-%m-%d");
    snprintf(path, sizeof path, "%s/%s.csv", _dir, day);
    int32_t size = _files.size(path);
    if (size >= FULL) { _n = 0; _failed = false; return; }
    if (size <= 0 && !_files.append(path, HEADER, strlen(HEADER))) return; // the card is out: try again in a minute
    if (_files.append(path, _b, _n)) { _n = 0; _failed = false; }
  }

  /** A name of such a file and nothing else. */
  static bool isName(const char *s) {
    size_t n = strlen(s);
    if (n < 5 || n > 20 || strcmp(s + n - 4, ".csv")) return false;
    for (size_t i = 0; i < n - 4; i++) if (!(s[i] == '-' || (s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'z'))) return false;
    return true;
  }

private:
  chat::Files &_files;
  const char *_dir;
  char _b[1024];
  size_t _n = 0;
  uint32_t _utc = 0, _ms = 0, _written = 0;
  bool _sure = false, _failed = false;

  void stamp(char *t, size_t size, const char *format) const {
    time_t u = _utc;
    struct tm d;
    gmtime_r(&u, &d);
    if (!strftime(t, size, format, &d)) t[0] = 0;
  }
  void row(const char *event, const char *format, ...) __attribute__((format(printf, 3, 4))) {
    if (!on) return;
    char line[200], at[24] = "";
    if (_sure) stamp(at, sizeof at, "%Y-%m-%dT%H:%M:%SZ");
    int k = snprintf(line, sizeof line, "%s,%u,%s,", at, (unsigned)(_ms / 1000), event);
    va_list a;
    va_start(a, format);
    k += vsnprintf(line + k, sizeof line - k, format, a);
    va_end(a);
    if (k > (int)sizeof line - 2) k = sizeof line - 2;
    line[k++] = '\n';
    if (_n + k > sizeof _b && (!_failed || _ms - _written >= 60000)) flush();
    if (_n + k > sizeof _b) return;
    memcpy(_b + _n, line, k);
    _n += k;
  }
};
