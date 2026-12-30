#include "CardputerDataStore.h"
#include "CardputerMesh.h"
#include "CardputerUITask.h"
#include "target.h"
#include "WebTask.h"

#include <Arduino.h>
#include <Mesh.h>
#include <SD.h>
#include <esp_bt_main.h>
#include <esp_bt.h>
#include <helpers/MultiSerialInterface.h>
#include <helpers/esp32/SerialBLEInterface.h>
#include <helpers/wifi/SerialWifiInterface.h>

SET_LOOP_TASK_STACK_SIZE(12 * 1024);

static SemaphoreHandle_t lock; // held by the main loop while it works, see WebTask
static MultiSerialInterface interface_manager;
static StdRNG fast_rng;
static SimpleMeshTables tables;
static CardputerDataStore store(SD, rtc_clock);
static Link running = Link::Bluetooth;

CardputerUITask ui_task;
CardputerMesh the_mesh_cp(radio_driver, fast_rng, rtc_clock, tables, store, ui_task);
static WebTask web_task(ui_task, lock);

bool CardputerMesh::phoneConnected() const { return interface_manager.isConnected(); }

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(20); // nobody has to listen
  board.begin();
  lock = xSemaphoreCreateMutex();
  xSemaphoreTake(lock, portMAX_DELAY);
  if (ui_task.beginScreen()) ui_task.splash("Starting the radio");

  while (!radio_init()) {
    ui_task.splash("No answer from the radio. Switch the Cardputer off, attach the LoRa cap with its antenna and switch it on again.", true);
    delay(3000);
  }
  uint8_t entropy[32];
  esp_fill_random(entropy, sizeof entropy);
  radio_noise(entropy, 16); // the generator of the chip is only good while its own radio runs
  fast_rng.begin(radio_get_rng_seed());

  // the radio has set up the SPI bus already
  bool late = false;
  while (!SD.begin(PIN_SD_CS, SPI, 25000000)) {
    late = true;
    ui_task.splash("Insert an SD card formatted as FAT32. Your identity, contacts and messages are kept on it.", true);
    delay(1500);
  }
  if (late) { // it may not sit firmly yet, and a failed read would look like a card without an identity
    delay(1000);
    ESP.restart();
  }
  ui_task.splash("Reading the card");
  board.readKeyboardLayout(SD);
  if (!store.identitySafe()) {
    ui_task.splash("Cannot read your identity on the card. If this stays, restore the folder \"identity\" from a copy.", true);
    delay(4000);
    ESP.restart();
  }
  store.begin();
  the_mesh_cp.begin();
  NodePrefs *prefs = the_mesh_cp.getNodePrefs();
  const bool findWifi = the_mesh_cp.ui.findWifi;
  if (findWifi) { the_mesh_cp.ui.findWifi = false; the_mesh_cp.savePrefs(); } // once, the next start is a normal one
  running = findWifi ? Link::WiFi : the_mesh_cp.ui.hotspot ? Link::Hotspot : prefs->wifi_enabled && prefs->wifi_ssid[0] ? Link::WiFi : Link::Bluetooth;
  ui_task.begin(running, entropy);

  if (running == Link::Bluetooth) {
    uint32_t pin = prefs->ble_pin ? prefs->ble_pin : BLE_PIN_CODE != 123456 ? BLE_PIN_CODE : 0;
    if (!pin) { ui_task.random((uint8_t *)&pin, sizeof pin); pin = 100000 + pin % 900000; }
    ui_task.pin = pin;
    the_mesh_cp.setBLEPin(pin);
    ui_task.splash("Starting Bluetooth");
    auto *bluetooth = new SerialBLEInterface();
    bluetooth->begin(BLE_NAME_PREFIX, prefs->node_name, pin);
    interface_manager.addInterface(InterfaceType::Bluetooth, bluetooth);
  } else {
    ui_task.splash(running == Link::WiFi ? "Starting Wi-Fi" : "Starting the hotspot");
    board.setInhibitSleep(true);
    esp_bt_mem_release(ESP_BT_MODE_BLE); // until the restart that a change of the connection needs
    Settings s;
    uint8_t cookie[16];
    ui_task.settings(s);
    if (findWifi) s.ssid[0] = 0; // first a network has to be chosen
    ui_task.web = &web_task;
    ui_task.random(cookie, sizeof cookie);
    if (!web_task.begin(running, s, the_mesh_cp.self_id.pub_key, cookie)) ui_task.app.toast("The web page could not start", gfx::BAD, 6000);
    ui_task.address = web_task.address();
    ui_task.hotspot = web_task.hotspot();
    ui_task.webKey = web_task.key();
    web_task.stackLeft = &ui_task.webStack;
    if (running == Link::Hotspot || the_mesh_cp.ui.apps) { // on the hotspot everybody has given the password already
      auto *wifi = new SerialWifiInterface();
      wifi->begin(TCP_PORT);
      interface_manager.addInterface(InterfaceType::WiFi, wifi);
    }
  }
  the_mesh_cp.startInterface(interface_manager);
  if (findWifi) ui_task.app.showNetworks();

  sensors.begin();
#if ENV_INCLUDE_GPS == 1
  the_mesh_cp.applyGpsPrefs();
#endif
  board.onBootComplete();
  xSemaphoreGive(lock);
}

void loop() {
  xSemaphoreTake(lock, portMAX_DELAY);
  the_mesh_cp.loop();
  interface_manager.loop();
  sensors.loop();
  web_task.loop();
  ui_task.loop();
  rtc_clock.tick();
  board.loop();
  // A connection would not survive the sleep, so it waits until no phone is there.
  bool sleep = running == Link::Bluetooth && the_mesh_cp.custom.power_save && !the_mesh_cp.phoneConnected() && ui_task.quiet() && the_mesh_cp.idle();
  xSemaphoreGive(lock);
  if (sleep) board.enterLightSleep(the_mesh_cp.getNodePrefs()->agc_reset_interval * 4); // the receiver is refreshed in between
  else delay(1); // lets the web page in and saves power
}
