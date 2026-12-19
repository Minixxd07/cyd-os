// Sterownik XPT2046 po programowym SPI (bit-bang) na osobnych pinach CYD.
// Nie uzywa zadnego sprzetowego kontrolera SPI -> zero konfliktow z TFT i SD.
#include "touch.h"
#include "board_config.h"

static inline void d() { delayMicroseconds(2); }

// CS musi byc juz opuszczony. Zwraca 12-bitowy wynik konwersji.
static uint16_t xpt_xfer(uint8_t cmd) {
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(TOUCH_MOSI, (cmd & 0x80) ? HIGH : LOW);
    cmd <<= 1;
    digitalWrite(TOUCH_CLK, HIGH); d();
    digitalWrite(TOUCH_CLK, LOW);  d();
  }
  uint16_t v = 0;
  for (uint8_t i = 0; i < 16; i++) {
    digitalWrite(TOUCH_CLK, HIGH); d();
    v = (v << 1) | (digitalRead(TOUCH_MISO) ? 1 : 0);
    digitalWrite(TOUCH_CLK, LOW);  d();
  }
  return (v >> 3) & 0x0FFF;
}

static uint16_t median3(uint16_t a, uint16_t b, uint16_t c) {
  if (a > b) { uint16_t t = a; a = b; b = t; }
  if (b > c) { uint16_t t = b; b = c; c = t; }
  if (a > b) { b = a; }
  return b;
}

void touch_begin() {
  pinMode(TOUCH_CS, OUTPUT);   digitalWrite(TOUCH_CS, HIGH);
  pinMode(TOUCH_CLK, OUTPUT);  digitalWrite(TOUCH_CLK, LOW);
  pinMode(TOUCH_MOSI, OUTPUT); digitalWrite(TOUCH_MOSI, LOW);
  pinMode(TOUCH_MISO, INPUT);
  pinMode(TOUCH_IRQ, INPUT);
}

bool touch_read(TouchPoint& p) {
  digitalWrite(TOUCH_CS, LOW);
  d();
  int z1 = xpt_xfer(0xB1);
  int z2 = xpt_xfer(0xC1);
  int z = z1 + 4095 - z2;
  if (z < TOUCH_Z_THRESHOLD) {
    digitalWrite(TOUCH_CS, HIGH);
    return false;
  }
  xpt_xfer(0x91);  // odczyt zaslepka (ustalenie ADC)
  uint16_t xs[3], ys[3];
  for (int i = 0; i < 3; i++) {
    xs[i] = xpt_xfer(0x91);
    ys[i] = xpt_xfer(0xD1);
  }
  xpt_xfer(0x90);  // power-down
  digitalWrite(TOUCH_CS, HIGH);

  int rx = median3(xs[0], xs[1], xs[2]);
  int ry = median3(ys[0], ys[1], ys[2]);

  long x = ((long)(rx - TOUCH_X_MIN) * CYD_SCREEN_W) / (TOUCH_X_MAX - TOUCH_X_MIN);
  long y = ((long)(ry - TOUCH_Y_MIN) * CYD_SCREEN_H) / (TOUCH_Y_MAX - TOUCH_Y_MIN);
  if (TOUCH_INVERT_X) x = CYD_SCREEN_W - 1 - x;
  if (TOUCH_INVERT_Y) y = CYD_SCREEN_H - 1 - y;
  if (x < 0) x = 0;
  if (x >= CYD_SCREEN_W) x = CYD_SCREEN_W - 1;
  if (y < 0) y = 0;
  if (y >= CYD_SCREEN_H) y = CYD_SCREEN_H - 1;
  p.x = (int16_t)x;
  p.y = (int16_t)y;
  return true;
}
