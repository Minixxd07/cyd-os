#pragma once
#include <Arduino.h>

// --- ekran / podswietlenie (ustawienia zapisywane w NVS)
void    disp_init();                       // po tft.init() i setRotation()
void    disp_set_brightness(uint8_t pct);  // 1..100
uint8_t disp_get_brightness();
void    disp_set_invert(bool inv);
bool    disp_get_invert();

// --- interfejs
void ui_begin();
void ui_splash(const char* status);
void ui_loop();
void ui_toast(const char* text);
bool ui_goto(const char* name);  // home|term|logs|sd|sys|set
