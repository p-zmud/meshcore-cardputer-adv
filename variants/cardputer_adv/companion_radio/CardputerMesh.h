#pragma once

#include "CardputerDataStore.h"
#include "core/heard.h"
#include "core/netclock.h"
#include "core/outbox.h"
#include "core/radiolog.h"
#include "ui/Backend.h"

#include <MyMesh.h>

/** What the mesh tells the user interface. */
class MeshEvents {
public:
  virtual bool showing(bool channel, const uint8_t *key) = 0; // that conversation is on screen
  virtual void arrived(bool channel, const uint8_t *key, const char *title, const char *text, bool mention) = 0;
  virtual void delivered() = 0;
  virtual void notSaved() = 0; // the card did not take a message
  virtual void loginResult(bool ok, bool answered) = 0;
  virtual void changed() = 0;
};

/** The companion of MeshCore plus everything the screens show: who is heard, routes, delivery, history. */
class CardputerMesh : public MyMesh, private OutboxHost {
public:
  CardputerMesh(mesh::Radio &radio, mesh::RNG &rng, mesh::RTCClock &rtc, SimpleMeshTables &tables, CardputerDataStore &store, MeshEvents &ui)
      : MyMesh(radio, rng, rtc, tables, store), chats(store, HISTORY_DIR_CHANNEL, HISTORY_DIR_DIRECT), log(store), _ui(ui), _store(store), _outbox(*this) {
#ifdef ENABLE_WIFI_INTERFACE
    getNodePrefs()->wifi_enabled = 0; // Keep Bluetooth as the default for this variant.
#endif
  }

  radio::HeardTable heard;
  radio::Feed feed;
  chat::Store chats;
  RadioLog log;
  Trace trace;
  CustomNodePrefs custom{ .power_save = 0, .battery_correction = 1.0f };
  UiPrefs ui;

  void begin();
  void loop();
  void savePrefs();
  void setLog(bool on);
  void logRadio(); // its settings, at the start and after a change
  chat::Files &files() { return _store; }
  /** Nothing is being sent, received or waited for. */
  bool idle() const;
  void flush(); // before a restart
  bool phoneConnected() const; // in main.cpp

  int contactCount() const { return getNumContacts(); }
  bool clockSure() const;
  ContactInfo *contactAt(int i) { return i >= 0 && i < getNumContacts() ? slots() + MAX_ANON_CONTACTS + i : nullptr; }
  ContactInfo *contactBy(const uint8_t key[32]) { return lookupContactByPubKey(key, 32); }
  int matchContacts(const uint8_t *key, uint8_t len, bool relay, ContactInfo *&first);
  bool advertOf(const uint8_t *key, Advert &a) const;

  bool sendDirect(const uint8_t key[32], const char *text);
  bool sendChannel(int slot, const char *text);
  bool sending(uint16_t id, uint8_t &attempt, uint8_t &total) const;
  bool cancelSending(const uint8_t key[32]) { return _outbox.cancel(key, millis()); }
  void dropSending(const uint8_t key[32]) { _outbox.drop(key); }
  bool sendAdvert(bool flood);
  bool discover();
  bool startTrace(const uint8_t key[32]);
  bool login(const uint8_t key[32], const char *password);

  bool hasRoute(const uint8_t key[32]) override;
  void forgetRoute(const uint8_t key[32]) override;
  void setFavourite(const uint8_t key[32], bool on);
  bool deleteContact(const uint8_t key[32]);
  bool storeChannel(int slot, const ChannelDetails &c);

protected:
  void logRxRaw(float snr, float rssi, const uint8_t raw[], int len) override;
  void logTx(mesh::Packet *pkt, int len) override;
  void logTxFail(mesh::Packet *pkt, int len) override;
  mesh::DispatcherAction onRecvPacket(mesh::Packet *pkt) override;
  void onMessageRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sent, const char *text) override;
  void onSignedMessageRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sent, const uint8_t *author, const char *text) override;
  void onChannelMessageRecv(const mesh::GroupChannel &channel, mesh::Packet *pkt, uint32_t sent, const char *text) override;
  void onDiscoveredContact(ContactInfo &contact, bool is_new, uint8_t path_len, const uint8_t *path) override;
  void onControlDataRecv(mesh::Packet *packet) override;
  void onTraceRecv(mesh::Packet *packet, uint32_t tag, uint32_t auth, uint8_t flags, const uint8_t *snrs, const uint8_t *hashes, uint8_t len) override;
  void onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) override;
  ContactInfo *processAck(const uint8_t *data) override;
  void sendFloodScoped(const ContactInfo &recipient, mesh::Packet *pkt, uint32_t delay_millis = 0) override;
  void sendFloodScoped(const mesh::GroupChannel &channel, mesh::Packet *pkt, uint32_t delay_millis = 0) override;

private:
  MeshEvents &_ui;
  CardputerDataStore &_store;
  Outbox _outbox;

  bool transmit(const Outgoing &m, uint32_t &ack, uint32_t &wait) override;
  void outboxChanged(const Outgoing &m, chat::State state, uint32_t rtt) override;
  ContactInfo *_acked = nullptr;

  ContactInfo *slots() { return lookupContactByPubKey(self_id.pub_key, 0); } // zero bytes to compare: the first slot
  uint16_t newId();
  void saved(bool ok, bool sent);
  uint32_t _lostAt = 0;
  void receive(bool channel, const uint8_t *key, const char *title, const mesh::Packet *pkt, const char *text);
  bool isRepeat(const uint8_t *key, uint32_t sent, const char *text);

  // packets we sent, to notice who repeats them
  struct Sent {
    uint8_t hash[MAX_HASH_SIZE], key[32];
    uint16_t id = 0;
    bool channel;
    uint8_t by[8][3], count;
  } _sent[6];
  int _nextSent = 0;
  uint16_t _sendingId = 0;
  const uint8_t *_sendingKey = nullptr;
  void remember(const mesh::Packet *pkt, bool channel);

  struct Heard { uint8_t head[8]; uint16_t len, path; int16_t rssi; } _raw[8]; // signal of the last packets
  int _nextRaw = 0;
  struct Seen { uint8_t key[4]; uint32_t sent, text; } _seen[10]; // messages, a sender repeats them until confirmed
  int _nextSeen = 0;
  Advert _adverts[24];
  NetClock _clock;
  void repairContacts();
  uint32_t _lastClock = 0;
  bool _clockWasKnown = false;

  uint32_t _damaged = 0;
  uint32_t _lastRx = 0, _discoverTag = 0, _traceTag = 0, _traceAt = 0, _loginUntil = 0;
  uint8_t _loginKey[32];
};

extern CardputerMesh the_mesh_cp;
