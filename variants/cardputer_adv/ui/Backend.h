#pragma once
/* Everything the screens need from the device. The firmware implements it on top of MeshCore,
 * the preview in test/host with made-up data, so every screen can be tried on a computer. */
#include "core/chatstore.h"
#include "core/heard.h"

#include <stdint.h>

struct Contact {
  uint8_t key[32];
  char name[33];
  uint8_t type; // 1 person, 2 repeater, 3 room, 4 sensor
  bool fav;
  uint8_t pathLen; // wire format, 0xFF: no known route
  uint8_t path[64];
  uint32_t heard; // by our clock, 0: never
  int32_t lat6, lon6;
};

struct Channel {
  uint8_t secret[32];
  char name[33];
};

/** The latest announcement of a station and the way it took. */
struct Advert {
  uint8_t key[6];
  uint8_t pathLen;
  uint8_t path[24];
  uint32_t ms; // 0: none since the start
  int8_t snr4;
};

/** How phones and computers reach the device. Only one runs at a time, there is not enough memory for more. */
enum class Link : uint8_t { Bluetooth, WiFi, Hotspot, COUNT };

/** A Wi-Fi network in reach. */
struct Network {
  char name[33];
  int8_t rssi;
  bool open; // needs no password
};
enum class Wifi : uint8_t { Idle, Joining, On, BadPassword, NoAnswer };

struct Settings {
  char name[32];
  bool sharePosition;
  int8_t tz;
  float freq, bw;
  uint8_t sf, cr;
  int8_t power;
  uint8_t hashSize;
  char scope[31];
  uint8_t brightness; // 1 to 10
  uint16_t screenOff; // seconds, 0: never
  bool light, wake;
  uint8_t volume; // 0 to 10
  bool clicks;
  Link link;
  char ssid[33], password[64];
  char webKey[17]; // opens the web page and is the password of the hotspot
  bool apps;       // MeshCore apps may connect over Wi-Fi. They cannot send a password, so it is off at first
  uint32_t pin; // 0: a new one at every start
  bool gps, sleep, autoAdd;
  bool refresh; // the receiver starts anew every few seconds, a strong signal can leave it deaf
  bool log; // what the radio hears and sends goes to the card, with the position
};

struct Status {
  uint8_t key[32];
  int battery;
  bool usb; // on the cable of a computer. The board cannot tell when a plain charger is plugged in
  uint16_t millivolts;
  bool gpsOn, gpsFix;
  int satellites;
  bool clockSure;  // set by somebody who knows. Until then it goes on from the latest contact on the card
  double lat, lon; // 0, 0: unknown
  bool phone;      // a companion app is connected
  Link link;       // what runs now, a change needs a restart
  char address[24]; // of the web page, empty: no network yet
  char hotspot[33]; // name of its own network
  char webKey[17];  // the password that works now
  uint32_t pin;
  uint32_t received, sent, errors, airtimeTx, uptime, freeRam; // airtime and uptime in seconds
  int noise;
  char version[24];
};

struct Trace {
  uint8_t state = 0; // 0 none, 1 waiting, 2 done, 3 no answer
  uint8_t key[32];
  uint8_t hops = 0, hashSize = 1;
  uint8_t hash[32];
  int8_t snr4[17]; // one per hop and the last one, heard by us
  uint32_t ms = 0;
};

enum class Sound : uint8_t { Key, Message, Mention, Good };

class Backend {
public:
  virtual uint32_t ms() = 0;
  virtual uint32_t now() = 0; // unix time
  virtual void setClock(uint32_t t) = 0;

  virtual int contacts() = 0;
  virtual bool contact(int i, Contact &c) = 0;
  /** Number of contacts whose key starts like this; name and full get the best match. */
  virtual int match(const uint8_t *key, uint8_t len, bool relay, char *name, size_t size, uint8_t *full = nullptr) = 0;
  virtual bool advert(const uint8_t *key, Advert &a) = 0;
  virtual int channelSlots() = 0;
  virtual bool channel(int slot, Channel &c) = 0;
  virtual bool muted(const uint8_t *secret) = 0;

  virtual radio::HeardTable &heard() = 0;
  virtual radio::Feed &feed() = 0;
  virtual chat::Store &chats() = 0;
  virtual const Trace &trace() = 0;
  virtual chat::Files &logs() = 0; // for reading the radio log, what waits in memory is written first
  virtual void status(Status &s) = 0;
  virtual void settings(Settings &s) = 0;

  virtual bool sendDirect(const uint8_t *key, const char *text) = 0;
  virtual bool sendChannel(int slot, const char *text) = 0;
  virtual bool sending(uint16_t id, uint8_t &attempt, uint8_t &total) = 0;
  virtual bool cancelSending(const uint8_t *key) = 0; // to this contact; false: nothing was on its way
  virtual void dropSending(const uint8_t *key) = 0; // only to this station, without a trace
  virtual bool sendAdvert(bool flood) = 0;
  virtual bool discover() = 0;
  virtual bool startTrace(const uint8_t *key) = 0;
  virtual bool login(const uint8_t *key, const char *password) = 0;

  virtual void forgetRoute(const uint8_t *key) = 0;
  virtual void setFavourite(const uint8_t *key, bool on) = 0;
  virtual bool removeContact(const uint8_t *key) = 0;
  virtual bool addChannel(const char *name, const uint8_t secret[16]) = 0;
  virtual bool removeChannel(int slot) = 0;
  virtual void setMuted(const uint8_t *secret, bool on) = 0;
  /** The secret of a public "#name" channel, as phones make it. */
  virtual void hashtagSecret(const char *name, uint8_t secret[16]) = 0;

  /** Uses the settings at once; save writes them to the card. */
  virtual void apply(const Settings &s, bool save) = 0;
  virtual bool calibrateBattery(uint16_t millivolts) = 0;
  virtual void sound(Sound s) = 0;

  // Wi-Fi networks, only while Link::WiFi runs
  virtual void restartForWifi() = 0; // comes back with Wi-Fi and the list of networks, once
  virtual void findNetworks() = 0;
  virtual int networks() = 0;        // strongest first, -1: still searching
  virtual bool network(int i, Network &n) = 0;
  virtual void joinNetwork(const char *name, const char *password) = 0; // now, without saving it
  virtual Wifi wifi() = 0;

  virtual void restart() = 0;
  virtual void powerOff() = 0;
};
