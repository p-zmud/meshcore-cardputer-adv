#pragma once

#include "CardputerMesh.h"
#include "ui/App.h"

class WebTask;

/** Joins the screens (App) and the web page with the mesh, the keyboard, the panel and the speaker. */
class CardputerUITask : public Backend, public MeshEvents {
public:
  App app{ *this };

  /** Before anything else runs: only the panel is needed. */
  bool beginScreen();
  void splash(const char *line, bool problem = false);
  /** entropy: 32 random bytes from the radio noise. */
  void begin(Link running, const uint8_t entropy[32]);
  void loop();
  bool screenOff() const { return !display_on; }
  bool quiet() const { return !display_on && !restartAt && !speakerOn; }
  void random(uint8_t *dst, size_t n);
  uint32_t pin = 0;
  volatile uint32_t webStack = 0; // what the web server never used of its stack
  const char *address = "", *hotspot = "", *webKey = ""; // kept up to date by the web part

  WebTask *web = nullptr;

  // MeshEvents
  bool showing(bool channel, const uint8_t *key) override { return display_on && app.showsChat(channel, key); }
  void arrived(bool channel, const uint8_t *key, const char *title, const char *text, bool mention) override;
  void delivered() override { sound(Sound::Good); }
  void notSaved() override { app.toast("The card cannot be written. New messages are not kept", gfx::BAD, 8000); }
  void loginResult(bool ok, bool answered) override;
  void changed() override { app.changed(); }

  // Backend
  uint32_t ms() override { return millis(); }
  uint32_t now() override;
  void setClock(uint32_t t) override;
  int contacts() override { return the_mesh_cp.contactCount(); }
  bool contact(int i, Contact &c) override;
  int match(const uint8_t *key, uint8_t len, bool relay, char *name, size_t size, uint8_t *full) override;
  bool advert(const uint8_t *key, Advert &a) override { return the_mesh_cp.advertOf(key, a); }
  int channelSlots() override { return MAX_GROUP_CHANNELS; }
  bool channel(int slot, Channel &c) override;
  bool muted(const uint8_t *secret) override { return muteIndex(secret) >= 0; }
  radio::HeardTable &heard() override { return the_mesh_cp.heard; }
  radio::Feed &feed() override { return the_mesh_cp.feed; }
  chat::Store &chats() override { return the_mesh_cp.chats; }
  const Trace &trace() override { return the_mesh_cp.trace; }
  chat::Files &logs() override;
  void status(Status &s) override;
  void settings(Settings &s) override;
  bool sendDirect(const uint8_t *key, const char *text) override { return the_mesh_cp.sendDirect(key, text); }
  bool sendChannel(int slot, const char *text) override { return the_mesh_cp.sendChannel(slot, text); }
  bool sending(uint16_t id, uint8_t &attempt, uint8_t &total) override { return the_mesh_cp.sending(id, attempt, total); }
  bool cancelSending(const uint8_t *key) override { return the_mesh_cp.cancelSending(key); }
  void dropSending(const uint8_t *key) override { the_mesh_cp.dropSending(key); }
  bool sendAdvert(bool flood) override { return the_mesh_cp.sendAdvert(flood); }
  bool discover() override { return the_mesh_cp.discover(); }
  bool startTrace(const uint8_t *key) override { return the_mesh_cp.startTrace(key); }
  bool login(const uint8_t *key, const char *password) override { return the_mesh_cp.login(key, password); }
  void forgetRoute(const uint8_t *key) override { the_mesh_cp.forgetRoute(key); }
  void setFavourite(const uint8_t *key, bool on) override { the_mesh_cp.setFavourite(key, on); }
  bool removeContact(const uint8_t *key) override { return the_mesh_cp.deleteContact(key); }
  bool addChannel(const char *name, const uint8_t secret[16]) override;
  bool removeChannel(int slot) override;
  void setMuted(const uint8_t *secret, bool on) override;
  void hashtagSecret(const char *name, uint8_t secret[16]) override;
  void apply(const Settings &s, bool save) override;
  bool calibrateBattery(uint16_t millivolts) override;
  void sound(Sound s) override;
  void restartForWifi() override;
  void findNetworks() override;
  int networks() override;
  bool network(int i, Network &n) override;
  void joinNetwork(const char *name, const char *password) override;
  Wifi wifi() override;
  void restart() override { if (!restartAt) restartAt = (millis() + 1200) | 1; }
  void powerOff() override;

private:
  bool display_on = true, dimmed = false;
  uint32_t lastTouch = 0, restartAt = 0, batteryAt = 0, refreshAt = 0, logAt = 0;
  bool wifiOn = false;
  uint32_t soundAt = 0, soundFor = 0;
  bool speakerOn = true;
  int noise = 0;
  float batteryMv = 0;
  Link link = Link::Bluetooth;
  uint8_t pool[32] = { 0 };
  uint32_t drawn = 0;

  Keyboard::Event held; // repeats while the key stays down
  uint32_t repeatAt = 0;
  uint16_t repeats = 0;

  bool playing() const { return soundFor && millis() - soundAt < soundFor; }
  void wake();
  void keys();
  void press(Keyboard::Event &e);
  void console();
  void readBattery();
  int muteIndex(const uint8_t *secret) const;
};

extern CardputerUITask ui_task;
