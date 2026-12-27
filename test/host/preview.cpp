// Walks through every screen with made-up data: preview <folder> writes one .ppm per state.
#include "demo.h"

static Fake f;
static App app(f);
static Hands h{ app };
static Probe look{ app };
static std::string dir;
static int number_ = 0;

static void shot(const char *name) {
  static lgfx::LGFX_Sprite out;
  static bool ready = (out.setColorDepth(24), out.createSprite(gfx::W, gfx::H));
  if (!ready) return;
  app.changed();
  app.tick();
  app.canvas.pushSprite(&out, 0, 0);
  char p[300];
  snprintf(p, sizeof p, "%s/%02d_%s.ppm", dir.c_str(), ++number_, name);
  FILE *o = fopen(p, "wb");
  fprintf(o, "P6 240 135 255\n");
  for (int y = 0; y < gfx::H; y++) for (int x = 0; x < gfx::W; x++) { auto c = out.readPixelRGB(x, y); fputc(c.r, o); fputc(c.g, o); fputc(c.b, o); }
  fclose(o);
}

int main(int, char **v) {
  dir = v[1];
  if (!app.begin()) return 1;
  shot("empty_chats");
  h.tab(); shot("empty_nodes");
  h.tab(); shot("empty_heard");
  h.tab(); shot("empty_live");
  h.esc();

  demo::fill(f);
  const uint8_t *marta = f.list[2].key;

  shot("chats");
  h.down(2); shot("chats_moved"); h.up(2);
  h.enter(); shot("channel");
  h.type("On my way, "); shot("channel_typing");
  h.type("I will be at the top around noon and stay for the afternoon if the weather holds. Who else is coming today?"); shot("channel_long_typing");
  h.key(Keyboard::ARROW_LEFT, true); h.key(Keyboard::ARROW_LEFT, true); h.back(200);
  for (int i = 0; i < 100; i++) h.key(Keyboard::ARROW_RIGHT, true);
  h.back(5);
  h.up(2); shot("channel_selected"); h.enter(); shot("message_sent");
  h.esc(); h.up(1); h.enter(); shot("message_received"); h.enter(); shot("reply");
  h.type("yes"); h.enter(); shot("sent_waiting");
  h.opt(); shot("menu_channel"); h.esc(); h.esc(); shot("chats_after");
  app.openChat(false, marta); shot("direct");
  h.type("Leaving now"); h.enter(); shot("direct_sending"); h.up(1); h.enter(); shot("message_sending"); h.esc(); h.esc(); h.esc();
  h.tab(); shot("nodes"); h.type("tow"); shot("nodes_search"); h.esc();
  look.point("Sort by distance"); shot("menu_nodes"); h.enter(); shot("nodes_distance");
  h.enter(); shot("node"); h.right(); h.right(); shot("node_actions"); h.left(); h.enter(); shot("node_3");
  h.esc(); h.tab(); shot("heard"); h.enter(); shot("node_heard"); look.press("Ping"); shot("node_ping");
  f.tr.state = 2; f.tr.hops = 1; f.tr.hashSize = 2; f.tr.hash[0] = 0x33; f.tr.hash[1] = 0xC6; f.tr.snr4[0] = 13; f.tr.snr4[1] = 22; f.tr.ms = 1240; shot("node_ping_done");
  h.esc(); h.tab(); shot("live"); h.tab(); shot("status"); h.down(6); shot("status_end");
  look.menu("Show my contact (QR)"); shot("qr"); h.esc();
  h.opt(); shot("menu"); h.esc();
  look.openSettings(); shot("settings");
  look.setting(Probe::Set::Preset); shot("settings_radio"); h.enter(); shot("country"); h.esc();
  look.setting(Probe::Set::Bright); shot("settings_screen"); look.setting(Probe::Set::WebKey); shot("settings_link"); look.setting(Probe::Set::Battery); shot("settings_end");
  look.setting(Probe::Set::Name); h.enter(); shot("edit_name"); h.esc(); h.esc();
  look.menu("Open on a phone or computer"); shot("web_switch"); h.esc();
  f.stat.link = Link::Hotspot; strcpy(f.stat.address, "192.168.4.1"); look.menu("Open on a phone or computer"); shot("web_hotspot"); h.esc();
  f.stat.link = Link::WiFi; strcpy(f.stat.address, "192.168.1.57"); look.menu("Open on a phone or computer"); shot("web_wifi"); h.esc(); shot("status_wifi"); f.stat.link = Link::Bluetooth; f.stat.address[0] = 0;
  app.toast("Marta: Are you still up there? It is getting dark", gfx::ACC); shot("toast"); f.t += 6000;
  look.menu("Power off"); shot("confirm"); h.esc();
  look.menu("Add a channel"); shot("add_channel"); h.esc();
  f.set.light = true; gfx::theme(app.canvas, true); h.esc(); shot("light_chats"); h.enter(); shot("light_channel"); h.esc(); h.tab(); h.tab(); shot("light_heard");
  printf("%d screens\n", number_);
  return 0;
}
