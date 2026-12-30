#pragma once
/* Direct messages on their way: repeats them until the recipient confirms.
 * Every attempt has its own confirmation code, and a slow one may answer an earlier attempt, so all are kept. */
#include "chatlog.h"

struct Outgoing {
  static constexpr int ATTEMPTS = 6;
  bool used = false, active = false, routed = false;
  uint8_t key[32];
  uint16_t id;
  uint8_t attempt, total; // attempts made, attempts allowed
  uint32_t timestamp, started, nextAt;
  uint32_t acks[ATTEMPTS];
  char text[chat::TEXT_MAX];
};

class OutboxHost {
public:
  /** Sends one attempt. Returns false when nothing went out. waitMs: how long a confirmation may take. */
  virtual bool transmit(const Outgoing &m, uint32_t &ack, uint32_t &waitMs) = 0;
  virtual bool hasRoute(const uint8_t key[32]) = 0;
  virtual void forgetRoute(const uint8_t key[32]) = 0;
  virtual void outboxChanged(const Outgoing &m, chat::State state, uint32_t rttMs) = 0;
};

class Outbox {
public:
  static constexpr int SLOTS = 4, ROUTED = 3, FLOOD = 3;

  explicit Outbox(OutboxHost &h) : host(h) {}

  bool busy() const {
    for (auto &m : q) if (m.used && m.active) return true;
    return false;
  }
  bool room() const {
    for (auto &m : q) if (!m.used || !m.active) return true;
    return false;
  }
  const Outgoing *find(uint16_t id) const {
    for (auto &m : q) if (m.used && m.active && m.id == id) return &m;
    return nullptr;
  }

  bool send(const uint8_t key[32], uint16_t id, uint32_t timestamp, const char *msg, uint32_t now) {
    Outgoing *m = nullptr;
    for (auto &x : q) {
      if (x.used && x.active) continue;
      if (!m || !x.used || (m->used && (int32_t)(x.started - m->started) < 0)) m = &x;
      if (!m->used) break;
    }
    if (!m) return false;
    *m = Outgoing();
    memcpy(m->key, key, 32);
    text::copy(m->text, sizeof m->text, msg);
    m->id = id;
    m->timestamp = timestamp;
    m->started = now;
    m->routed = host.hasRoute(key);
    m->attempt = 0;
    m->total = FLOOD + (m->routed ? ROUTED : 0);
    m->used = m->active = true;
    if (!attempt(*m, now)) { m->used = m->active = false; return false; }
    return true;
  }

  /** True when the code belongs to one of our messages, also one already given up. */
  bool ack(uint32_t code, uint32_t now) {
    for (auto &m : q) {
      if (!m.used) continue;
      for (int i = 0; i < m.attempt; i++) {
        if (m.acks[i] != code) continue;
        m.used = m.active = false;
        host.outboxChanged(m, chat::State::Delivered, now - m.started);
        return true;
      }
    }
    return false;
  }

  void loop(uint32_t now) {
    for (auto &m : q) {
      if (!m.used || !m.active || (int32_t)(now - m.nextAt) < 0) continue;
      if (m.attempt >= m.total) { giveUp(m, now); continue; }
      if (m.routed && m.attempt == ROUTED) { m.routed = false; host.forgetRoute(m.key); }
      if (!attempt(m, now)) giveUp(m, now);
    }
  }

  /** Stops what is on its way to one station. False when there was nothing. */
  bool cancel(const uint8_t key[32], uint32_t now) {
    bool any = false;
    for (auto &m : q) if (m.used && m.active && !memcmp(m.key, key, 32)) { giveUp(m, now); any = true; }
    return any;
  }
  /** Forgets everything on its way to one station, its conversation is being removed. */
  void drop(const uint8_t key[32]) {
    for (auto &m : q) if (m.used && !memcmp(m.key, key, 32)) m.used = m.active = false;
  }

private:
  OutboxHost &host;
  Outgoing q[SLOTS];

  bool attempt(Outgoing &m, uint32_t now) {
    uint32_t code = 0, wait = 0;
    if (!host.transmit(m, code, wait)) return false;
    uint32_t least = m.routed ? 8000 : 10000;
    m.acks[m.attempt++] = code;
    m.nextAt = now + (wait + 1500 > least ? wait + 1500 : least);
    host.outboxChanged(m, chat::State::Sending, 0);
    return true;
  }
  void giveUp(Outgoing &m, uint32_t now) {
    m.active = false; // stays, a late confirmation still counts
    host.outboxChanged(m, chat::State::Failed, now - m.started);
  }
};
