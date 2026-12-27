#include "CardputerDisplay.h"

#include "globals.h"

LGFX::LGFX() {
  {
    auto cfg = bus_instance_.config();
    cfg.spi_host = TFT_SPI_HOST;
    cfg.spi_mode = 0;
    cfg.freq_write = 40000000; // 40 MHz write clock
    cfg.spi_3wire = true;
    cfg.use_lock = true;
    cfg.dma_channel = SPI_DMA_CH_AUTO;
    cfg.pin_sclk = PIN_TFT_SCK;
    cfg.pin_mosi = PIN_TFT_MOSI;
    cfg.pin_miso = -1;
    cfg.pin_dc = PIN_TFT_DC;
    bus_instance_.config(cfg);
    panel_instance_.setBus(&bus_instance_);
  }

  {
    auto cfg = panel_instance_.config();
    cfg.pin_cs = PIN_TFT_CS;
    cfg.pin_rst = PIN_TFT_RST;
    cfg.panel_width = 135;
    cfg.panel_height = 240;
    cfg.offset_x = 52; // values from M5GFX
    cfg.offset_y = 40;
    cfg.readable = false;
    cfg.invert = true;
    // cfg.rgb_order = false;
    // cfg.dlen_16bit = false;
    // cfg.bus_shared = true;
    panel_instance_.config(cfg);
  }

  {
    auto cfg = light_instance_.config();
    cfg.pin_bl = PIN_TFT_BL;
    cfg.invert = false;
    cfg.freq = 256;
    cfg.offset = 16;
    cfg.pwm_channel = 7;
    light_instance_.config(cfg);
    panel_instance_.setLight(&light_instance_);
  }

  setPanel(&panel_instance_);
}

bool CardputerDisplay::begin() {
  if (!LCD.begin()) return false;
  LCD.setRotation(1);
  LCD.setColorDepth(16); // lower SPI bandwidth
  LCD.fillScreen(TFT_BLACK);
  _on = true;
  brightness(_level);
  return true;
}

void CardputerDisplay::brightness(uint8_t level) {
  static const uint8_t DUTY[] = { 4, 6, 14, 26, 42, 62, 88, 120, 160, 205, 255 }; // even steps for the eye
  if (level) _level = level;
  if (_on) LCD.setBrightness(DUTY[level > 10 ? 10 : level]);
}

void CardputerDisplay::turnOn() {
  if (_on) return;
  LCD.wakeup();
  _on = true;
  brightness(_level);
}

void CardputerDisplay::turnOff() {
  if (!_on) return;
  LCD.setBrightness(0);
  LCD.sleep();
  _on = false;
}

void CardputerDisplay::push(gfx::Canvas &c) {
  uint32_t rgb[gfx::W], started = micros();
  uint16_t line[gfx::W];
  LCD.startWrite();
  LCD.setAddrWindow(0, 0, gfx::W, gfx::H);
  for (int y = 0; y < gfx::H; y++) {
    gfx::row(c, y, rgb);
    for (int x = 0; x < gfx::W; x++) line[x] = lgfx::color565(rgb[x] >> 16, rgb[x] >> 8, rgb[x]);
    LCD.writePixels(line, gfx::W, true);
  }
  LCD.endWrite();
  pushTime = micros() - started;
}
