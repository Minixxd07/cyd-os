#pragma once
/*
 * board_config.h  -  JEDYNE miejsce z konfiguracja sprzetu Cheap Yellow Display
 *                    (ESP32-2432S028R).
 *
 * Magistrale SPI (nic sie nie "gryzie"):
 *   TFT   -> HSPI / SPI2   (GPIO 14/13, CS 15, DC 2)  - sterowany przez LovyanGFX
 *   SD    -> VSPI / SPI3   (GPIO 18/19/23, CS 5)       - Arduino SD + SPIClass(VSPI)
 *   Dotyk -> XPT2046 na wlasnych pinach (25/32/39, CS 33) - programowy SPI (bit-bang),
 *            wiec nie zajmuje zadnego kontrolera sprzetowego.
 * Dzieki temu wyswietlacz, karta SD i dotyk dzialaja jednoczesnie bez konfliktow.
 */

#define LGFX_USE_V1
#include <Arduino.h>
#include <LovyanGFX.hpp>

// ---------------------------------------------------------------- ekran
#define CYD_ROTATION   1          // 1 = poziomo, 320x240
#define CYD_SCREEN_W   320
#define CYD_SCREEN_H   240

#define TFT_SCLK       14
#define TFT_MOSI       13
#define TFT_MISO       -1         // GPIO12 jest podpiety, ale pin strapping - nieuzywany
#define TFT_CS         15
#define TFT_DC         2
#define TFT_RST        -1         // reset wspolny z ESP32 (EN)
#define TFT_BL         21         // podswietlenie (PWM)
#define TFT_SPI_FREQ   40000000

#ifndef TFT_RGB_ORDER
#define TFT_RGB_ORDER  0          // 1 jesli czerwony/niebieski sa zamienione
#endif

// Wariant panelu wybierany flaga build (-DCYD_PANEL_ST7789 lub -DCYD_PANEL_ILI9341)
#if defined(CYD_PANEL_ST7789)
  #define CYD_PANEL_NAME      "ST7789"
  #define TFT_DEFAULT_INVERT  1   // runtime: komenda "invert 0|1" lub Settings
  typedef lgfx::Panel_ST7789  CydPanel;
#else
  #define CYD_PANEL_NAME      "ILI9341"
  #define TFT_DEFAULT_INVERT  0
  typedef lgfx::Panel_ILI9341 CydPanel;
#endif

// ---------------------------------------------------------------- dotyk XPT2046
#define TOUCH_CLK      25
#define TOUCH_MOSI     32
#define TOUCH_MISO     39
#define TOUCH_CS       33
#define TOUCH_IRQ      36
// kalibracja (surowe wartosci ADC 0..4095 -> piksele), rotacja 1
#define TOUCH_X_MIN    200
#define TOUCH_X_MAX    3700
#define TOUCH_Y_MIN    240
#define TOUCH_Y_MAX    3800
#define TOUCH_INVERT_X 0
#define TOUCH_INVERT_Y 0
#define TOUCH_Z_THRESHOLD 400

// ---------------------------------------------------------------- karta SD (VSPI)
#define SD_SCLK        18
#define SD_MISO        19
#define SD_MOSI        23
#define SD_CS          5
#define SD_SPI_FREQ    20000000

// ---------------------------------------------------------------- reszta plytki
#define LED_R          4          // RGB LED, aktywna stanem niskim
#define LED_G          16
#define LED_B          17
#define LDR_PIN        34         // fotorezystor
#define SPEAKER_PIN    26         // wyjscie na wzmacniacz glosnika

// ---------------------------------------------------------------- konfiguracja LovyanGFX
class LGFX : public lgfx::LGFX_Device {
  CydPanel        _panel;
  lgfx::Bus_SPI   _bus;
  lgfx::Light_PWM _light;

public:
  LGFX() {
    {
      auto c = _bus.config();
      c.spi_host    = HSPI_HOST;
      c.spi_mode    = 0;
      c.freq_write  = TFT_SPI_FREQ;
      c.freq_read   = 16000000;
      c.spi_3wire   = false;
      c.use_lock    = true;
      c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk    = TFT_SCLK;
      c.pin_mosi    = TFT_MOSI;
      c.pin_miso    = TFT_MISO;
      c.pin_dc      = TFT_DC;
      _bus.config(c);
      _panel.setBus(&_bus);
    }
    {
      auto c = _panel.config();
      c.pin_cs           = TFT_CS;
      c.pin_rst          = TFT_RST;
      c.pin_busy         = -1;
      c.panel_width      = 240;
      c.panel_height     = 320;
      c.memory_width     = 240;
      c.memory_height    = 320;
      c.offset_x         = 0;
      c.offset_y         = 0;
      c.offset_rotation  = 0;
      c.dummy_read_pixel = 8;
      c.dummy_read_bits  = 1;
      c.readable         = false;
      c.invert           = TFT_DEFAULT_INVERT;
      c.rgb_order        = TFT_RGB_ORDER;
      c.dlen_16bit       = false;
      c.bus_shared       = false;
      _panel.config(c);
    }
    {
      auto c = _light.config();
      c.pin_bl      = TFT_BL;
      c.invert      = false;
      c.freq        = 44100;
      c.pwm_channel = 7;
      _light.config(c);
      _panel.setLight(&_light);
    }
    setPanel(&_panel);
  }
};

// Ustawia piny CS w stan nieaktywny jeszcze przed inicjalizacja peryferiow.
static inline void board_init_pins() {
  pinMode(TFT_CS, OUTPUT);   digitalWrite(TFT_CS, HIGH);
  pinMode(SD_CS, OUTPUT);    digitalWrite(SD_CS, HIGH);
  pinMode(TOUCH_CS, OUTPUT); digitalWrite(TOUCH_CS, HIGH);
  pinMode(LED_R, OUTPUT);    digitalWrite(LED_R, HIGH);
  pinMode(LED_G, OUTPUT);    digitalWrite(LED_G, HIGH);
  pinMode(LED_B, OUTPUT);    digitalWrite(LED_B, HIGH);
}
