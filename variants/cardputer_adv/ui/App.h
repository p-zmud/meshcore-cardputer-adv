#pragma once
/* All screens and what the keys do. Knows nothing about the hardware: it draws on a canvas
 * and talks to a Backend, so test/host can run it on a computer. */
#include "Backend.h"
#include "Gfx.h"
#include "core/textbox.h"
#include "hw/KeyCodes.h"

struct KeyInput {
  Keyboard::Key key = Keyboard::KEY_NONE;
  Keyboard::Modifiers mod;
  const char *text = "";  // what the key types in the current layout
  const char *plain = ""; // what it types in the built-in one
};

class App {
public:
  explicit App(Backend &backend) : b(backend) {}
  bool begin();
  void key(const KeyInput &k);
  /** Draws when something changed. True: the canvas holds a new picture. */
  bool tick();

  void changed() { dirty = true; }
  void settingsChanged(); // by the web page or a phone
  void splash(const char *line, bool problem); // while the device starts
  void toast(const char *t, gfx::Color c = gfx::ACC, uint32_t ms = 2500);
  void messageArrived(bool channel, const uint8_t *key, const char *title, const char *text, bool mention);
  bool showsChat(bool channel, const uint8_t *key) const;
  void openChat(bool channel, const uint8_t *key);
  void showNetworks();

  gfx::Canvas canvas;

private:
  friend struct Probe; // test/host looks inside
  enum class Page : uint8_t { Chats, Nodes, Heard, Live, Status, Chat, Message, Node, Qr, Menu, Settings, Pick, Edit, Confirm, Legend, Wifi };
  static constexpr int TABS = 5;
  enum class Do : uint8_t {
    None, AdvertFlood, AdvertNear, Discover, AddChannel, ShowQr, WebPage, WebSwitch, OpenSettings, Restart, PowerOff,
    SortRecent, SortName, SortDistance, ShowAll, ShowPeople, ShowRepeaters, ShowRooms,
    NodeInfo, Mute, Unmute, ChannelQr, RemoveChannel, RemoveChat, ClearHistory, CancelSending,
    Message, Ping, Join, ForgetRoute, Star, Unstar, RemoveContact, Reply, Resend, ToBox, Legend, Wifi, WifiSwitch, WifiSearch, WifiHidden,
  };
  struct Item { const char *label; Do what; };
  struct ListPos {
    int sel = 0, top = 0;
    bool moved = false, known = false; // by the user; key is valid
    uint8_t key[8];                    // of the chosen entry as it was drawn
  };
  enum class Set : uint8_t {
    HYou, Name, SharePos, Tz, Clock, HRadio, Preset, Freq, Bw, Sf, Cr, Power, Hash, Scope, Refresh, HScreen, Bright, Off, Theme, Wake,
    HSound, Volume, Clicks, HLink, Link, Ssid, Password, WebKey, Apps, Pin, HDevice, Gps, Sleep, AutoAdd, Log, Battery, COUNT
  };
  enum class Ask : uint8_t { Setting, ChannelName, ChannelKey, RoomPassword, WifiName, WifiPassword };

  Backend &b;
  bool dirty = true;
  uint32_t lastDraw = 0;

  Page stack[8] = { Page::Chats };
  int depth = 0, tab = 0;
  Page page() const { return stack[depth]; }
  void push(Page p);
  void pop();
  void home();
  bool goingHome = false;
  void setTab(int t);

  char toastText[96];
  gfx::Color toastColor = gfx::ACC;
  uint32_t toastUntil = 0;
  bool toastOn = false;

  // lists
  static constexpr int MAXC = 360, MAXROWS = 112;
  ListPos chatsPos, nodesPos, heardPos, menuPos, setPos, pickPos;
  TextBox filter;
  int16_t rows[MAXROWS]; // >= 0: channel slot, < 0: -1 - index of the conversation
  int rowCount = 0;
  uint32_t rowsRev = 0xFFFFFFFF;
  uint16_t order[MAXC];
  uint32_t orderKey[MAXC];
  int orderCount = 0;
  uint32_t orderAt = 0;
  Do sortBy = Do::SortRecent, showOnly = Do::ShowAll;
  void buildRows();
  void buildNodes();
  void moveIn(ListPos &p, int count, int visible, int delta);
  bool listKey(const KeyInput &k, ListPos &p, int count, int visible);
  /** Lists change their order on their own. Finds the chosen entry again, false when it is gone.
   *  A choice nobody has moved stays at the top of the list, but a key press always means what was drawn. */
  template <typename F> bool follow(ListPos &p, int n, F keyOf, bool pressed) {
    if (!p.known) return true;
    uint8_t k[8];
    for (int i = -1; i < n; i++) {
      int at = i < 0 ? p.sel : i;
      if (at >= n) continue;
      keyOf(at, k);
      if (memcmp(k, p.key, 8)) continue;
      if (pressed || p.moved) p.sel = at;
      return true;
    }
    p.known = false;
    return false;
  }
  template <typename F> void hold(ListPos &p, int n, F keyOf) { if ((p.known = p.sel < n)) keyOf(p.sel, p.key); }
  void chatRowKey(int i, uint8_t k[8]);
  void nodeRowKey(int i, uint8_t k[8]);
  static void heardKey(const radio::Station &st, uint8_t k[8]);

  // conversation
  bool isChannel = false;
  uint8_t chatKey[32];
  int chatSlot = -1;
  char chatName[33];
  uint8_t chatType = 0;
  int sel = -1, scroll = 0;
  uint32_t dropped = 0;
  void keepSelection();
  TextBox box;
  char lastSent[chat::TEXT_MAX] = { 0 };
  uint8_t draftKey[32];
  bool draftChannel = false;
  bool loadChatInfo();
  void send();
  chat::Message picked; // shown on the message page

  // details
  uint8_t nodeKey[32];
  uint8_t nodeKeyLen = 0;
  bool nodeRelay = true;
  int action = 0, textScroll = 0, textHeight = 0;
  Item items[24];
  int itemCount = 0;
  void nodeActions(const Contact *c);
  void messageActions();
  void refreshActions();
  void openNode(const uint8_t *key, uint8_t len, bool relay = true); // relay: it passes packets on, so no person

  // menu, choices, questions
  void openMenu();
  char removeLabel[48];
  void add(const char *label, Do what);
  void run(Do what);
  Do confirmWhat = Do::None;
  bool confirmed = false; // only while an answered question is carried out
  char confirmText[128];
  void confirm(const char *text, Do what);
  Set pickFor = Set::Preset;
  int pickCount() const;
  void pickLabel(int i, char *t, size_t n) const;
  void pickTake(int i);
  Ask ask = Ask::Setting;
  Set editing = Set::Name;
  TextBox field;
  char editTitle[40], editHint[80];
  char newChannel[33];
  void openEdit(Ask a, const char *title, const char *hint, const char *value, size_t limit);
  void editDone();
  char qrText[176], qrTitle[34], qrNote[80];
  void showQr(const char *title, const char *text, const char *note);
  void showWebPage();
  // Wi-Fi networks
  ListPos wifiPos;
  char netName[33] = { 0 }, netPassword[64] = { 0 };
  bool joining = false;
  void openWifi();
  void searchNetworks();
  void askWifiPassword();
  void join();
  void watchJoining();
  void leaveWifi();
  bool rejoin();
  bool anyUnread();
  int legendTop = 0;
  void openLegend();
  void scrollLegend(int delta);

  // settings
  Settings s;
  bool unsaved = false, restartNeeded = false;
  uint32_t saveAt = 0;
  void openSettings();
  void settingValue(Set i, char *t, size_t n);
  void settingStep(Set i, int d);
  void settingEnter(Set i);
  void settingChanged();
  void saveSettings();
  static bool isHeader(Set i);

  // drawing
  void draw();
  void header(const char *title, const char *side = nullptr);
  void drawToast();
  void drawChats();
  void drawNodes();
  void drawHeard();
  void drawLive();
  void drawStatus();
  void drawChat();
  void drawMessage();
  void drawNode();
  void drawQr();
  void drawMenu();
  void drawSettings();
  void drawPick();
  void drawEdit();
  void drawConfirm();
  void drawLegend();
  void drawWifi();
  void drawActions();
  void emptyNote(const char *big, const char *small);
  void scrollbar(int count, int visible, int top, int y0, int h);
  int paraY = 0, paraBottom = 0;
  void paraBegin(int bottom);
  void para(const char *label, const char *t, gfx::Color c = gfx::TXT, const gfx::Font &f = gfx::S);
  void paraEnd();

  struct Bubble { int h, w, lines; bool day, name, metaBelow, cut; };
  void bubbleText(int i, char *t, size_t n, char *name, size_t nameSize);
  void bubbleMeta(const chat::Message &m, char *t, size_t n, gfx::Color &c);
  Bubble measure(int i, gfx::Line *lines);
  void drawBubble(int i, int y, bool selected);

  void hashName(const uint8_t *hash, uint8_t len, char *t, size_t n, bool relay = true);
  void routeText(uint8_t pathLen, const uint8_t *path, size_t room, char *t, size_t n);
  static void hopsText(uint8_t pathLen, char *t, size_t n);
  void ago(uint32_t ms, char *t, size_t n);
  bool ownPosition(double &lat, double &lon);
  bool distanceTo(const Contact &c, double &km, double *deg = nullptr);
  static gfx::Icon typeIcon(uint8_t type);
  static const char *typeName(uint8_t type);
  static gfx::Color snrColor(int n);
};
