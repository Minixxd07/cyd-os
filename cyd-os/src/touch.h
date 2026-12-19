#pragma once
#include <Arduino.h>

struct TouchPoint {
  int16_t x;
  int16_t y;
};

void touch_begin();
bool touch_read(TouchPoint& p);  // true = ekran dotkniety, p w pikselach (rotacja 1)
