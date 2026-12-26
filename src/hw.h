#pragma once
// Perangkat keras Wio Tracker L2 Pro. Pin mengikuti variant Meshtastic seeed_wio_tracker_L2.
#define LGFX_USE_V1
#include <Arduino.h>
#include <Wire.h>
#include <LovyanGFX.hpp>

#define PIN_SDA 47
#define PIN_SCL 48

inline void i2cReg(uint8_t a, uint8_t r, uint8_t v) {
  Wire.beginTransmission(a); Wire.write(r); Wire.write(v); Wire.endTransmission();
}

inline void i2cReg16(uint8_t a, uint16_t r, uint8_t v) {
  Wire.beginTransmission(a); Wire.write(r >> 8); Wire.write(r & 0xFF); Wire.write(v); Wire.endTransmission();
}

// IO expander PCA9555 (0x21)
static uint8_t exOut[2] = {0xFF, 0xFF}, exDir[2] = {0xFF, 0xFF};
inline void exWrite(int pin, bool v) {
  uint8_t p = pin / 8, b = 1 << (pin % 8);
  if (v) exOut[p] |= b; else exOut[p] &= ~b;
  i2cReg(0x21, 2 + p, exOut[p]);
}
inline void exMode(int pin, bool output) {
  uint8_t p = pin / 8, b = 1 << (pin % 8);
  if (output) exDir[p] &= ~b; else exDir[p] |= b;
  i2cReg(0x21, 6 + p, exDir[p]);
}
inline void exOutput(int pin, bool v) { exWrite(pin, v); exMode(pin, true); }
inline bool exRead(int pin) {
  Wire.beginTransmission(0x21); Wire.write(pin / 8); Wire.endTransmission(false);
  if (Wire.requestFrom(0x21, 1) != 1) return true;
  return Wire.read() & (1 << (pin % 8));
}
enum { EX_BTN = 0, EX_TP_INT = 3, EX_LCD_CS = 4, EX_LCD_PWR = 5, EX_LCD_RST = 6, EX_GROVE = 7,
       EX_TP_RST = 8, EX_GNSS_RST = 9, EX_LED = 10, EX_OTG = 11, EX_PA = 12, EX_GNSS_PWR = 13,
       EX_SD_PWR = 14, EX_BAT_EN = 15 };

inline void powerUp() {
  Wire.begin(PIN_SDA, PIN_SCL); Wire.setClock(100000);
  exOutput(EX_OTG, 0); exOutput(EX_PA, 0); exOutput(EX_GNSS_PWR, 1); exOutput(EX_SD_PWR, 1);
  exOutput(EX_BAT_EN, 1); exOutput(EX_GNSS_RST, 1); delay(10); exWrite(EX_GNSS_RST, 0);
  exOutput(EX_LED, 0); exOutput(EX_GROVE, 0);
  exOutput(EX_LCD_PWR, 1); delay(50);
  exOutput(EX_LCD_RST, 1); delay(5); exWrite(EX_LCD_RST, 0); delay(10); exWrite(EX_LCD_RST, 1); delay(500);
  exOutput(EX_LCD_CS, 1); delay(10);
  exOutput(EX_TP_RST, 0); exOutput(EX_TP_INT, 0); delay(11); exWrite(EX_TP_RST, 1); delay(60);
}

// Baterai lewat ADS1115 kanal 0 (pembagi tegangan 1:2)
inline float batteryVolt() {
  Wire.beginTransmission(0x48); Wire.write(1); Wire.write(0xC3); Wire.write(0x83);
  if (Wire.endTransmission()) return 0;
  delay(10);
  Wire.beginTransmission(0x48); Wire.write(0); Wire.endTransmission(false);
  if (Wire.requestFrom(0x48, 2) != 2) return 0;
  int16_t raw = Wire.read() << 8; raw |= Wire.read();
  return raw * 0.000125f * 2.0f;
}
inline int batteryPercent(float v) {
  static const int ocv[] = {4180,4040,3864,3800,3745,3710,3687,3663,3623,3482,3300};
  int mv = v * 1000;
  if (mv >= ocv[0]) return 100;
  for (int i = 1; i < 11; i++)
    if (mv >= ocv[i]) return 100 - i * 10 + 10 * (mv - ocv[i]) / (ocv[i-1] - ocv[i]);
  return 0;
}

// Lampu latar LP5814 (0x2C)
class Backlight : public lgfx::v1::ILight {
 public:
  bool init(uint8_t b) override {
    i2cReg(0x2C, 0x00, 0x01); i2cReg(0x2C, 0x01, 0x01); i2cReg(0x2C, 0x02, 0x00);
    i2cReg(0x2C, 0x04, 0x4E); i2cReg(0x2C, 0x05, 0xF0);
    for (int i = 0; i < 4; i++) i2cReg(0x2C, 0x14 + i, 200);
    i2cReg(0x2C, 0x02, 0x0F); i2cReg(0x2C, 0x0F, 0x55); delay(5);
    setBrightness(b); return true;
  }
  void setBrightness(uint8_t b) override { for (int i = 0; i < 4; i++) i2cReg(0x2C, 0x18 + i, b); }
};

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_NV3031B _panel; lgfx::Bus_SPI _bus; lgfx::Touch_GT911 _touch; Backlight _light;
 public:
  Backlight &backlight() { return _light; }
  LGFX() {
    { auto c = _bus.config();
      c.spi_host = SPI3_HOST; c.spi_mode = 3; c.freq_write = 75000000; c.freq_read = 16000000;
      c.pin_sclk = 42; c.pin_io0 = 41; c.pin_io1 = 40; c.pin_io2 = 39; c.pin_io3 = 38;
      _bus.config(c); _panel.setBus(&_bus); }
    { auto c = _panel.config();
      c.pin_cs = 46; c.pin_rst = -1; c.pin_busy = -1;
      c.panel_width = 240; c.panel_height = 320; c.memory_width = 240; c.memory_height = 320;
      c.offset_rotation = 1; c.invert = true; c.rgb_order = true; c.bus_shared = false;
      _panel.config(c); }
    { auto c = _touch.config();
      c.x_min = 0; c.x_max = 239; c.y_min = 0; c.y_max = 319; c.pin_int = -1; c.offset_rotation = 2;
      c.i2c_port = 0; c.i2c_addr = 0x5D; c.pin_sda = PIN_SDA; c.pin_scl = PIN_SCL;
      c.freq = 100000; c.bus_shared = false;
      _touch.config(c); _panel.setTouch(&_touch); }
    _panel.setLight(&_light);
    setPanel(&_panel);
  }
};
