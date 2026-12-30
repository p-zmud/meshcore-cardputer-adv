#pragma once

#include <stdint.h>
#include <string.h>

/**
 * Takes the time from other stations: every announcement carries the time its sender signed.
 *
 * MeshCore restores the clock from the newest contact it saved with that same clock and refuses an earlier time from the
 * phone, so a clock that was once years ahead stayed there for good. Here three stations that agree with each other win.
 */
class NetClock {
  static constexpr int NEED = 3, SAVED = 32, HEARD = 8;
  static constexpr uint32_t HOURS = 6 * 3600, HALF_YEAR = 183 * 86400, CLOSE = 300, PLAUSIBLE = 1767225600; // 2026-01-01
  struct Station { uint8_t key[6]; int64_t started; }; // started: when we were switched on, according to that station
  uint32_t _saved[SAVED]; // newest first
  Station _heard[HEARD];
  int _savedCount = 0, _heardCount = 0, _next = 0;

  static bool close(int64_t a, int64_t b) { return a - b <= (int64_t)CLOSE && b - a <= (int64_t)CLOSE; }

public:
  bool sure = false; // enough stations have agreed since the start

  /** The time a saved contact last signed. */
  void saved(uint32_t t) {
    if (_savedCount == SAVED && _saved[SAVED - 1] >= t) return;
    int i = _savedCount < SAVED ? _savedCount++ : SAVED - 1;
    while (i && _saved[i - 1] < t) { _saved[i] = _saved[i - 1]; i--; }
    _saved[i] = t;
  }

  /** The time to start with: `now`, unless the saved contacts show that it is far off. */
  uint32_t start(uint32_t now) const {
    for (int i = 0; i + NEED <= _savedCount && _saved[i] >= PLAUSIBLE; i++) {
      uint32_t t = _saved[i];
      if (t - _saved[i + NEED - 1] <= HOURS) return now < t || now - t > HALF_YEAR ? t : now;
    }
    return now;
  }

  /** An announcement arrived `up` seconds after the start. Returns the right time when `now` is wrong, otherwise 0. */
  uint32_t heard(const uint8_t *key, uint32_t signedAt, uint32_t now, uint32_t up) {
    if (signedAt < PLAUSIBLE) return 0;
    int64_t started = (int64_t)signedAt - up;
    int at = -1;
    for (int i = 0; i < _heardCount; i++) if (!memcmp(_heard[i].key, key, 6)) at = i;
    if (at < 0) { at = _next; _next = (_next + 1) % HEARD; if (_heardCount < HEARD) _heardCount++; }
    memcpy(_heard[at].key, key, 6);
    _heard[at].started = started;
    int64_t sum = 0;
    int agree = 0;
    for (int i = 0; i < _heardCount; i++) if (close(_heard[i].started, started)) { sum += _heard[i].started - started; agree++; }
    if (agree < NEED) return 0;
    sure = true;
    int64_t right = started + sum / agree + up;
    return close(right, now) ? 0 : (uint32_t)right;
  }
};
