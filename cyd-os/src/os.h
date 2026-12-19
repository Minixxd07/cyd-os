#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "board_config.h"
#include "os_log.h"

#ifndef FW_VERSION
#define FW_VERSION "1.0.0"
#endif
#ifndef FW_BUILD
#define FW_BUILD "dev"
#endif

extern LGFX tft;            // wyswietlacz (definicja w main.cpp)
extern Preferences g_prefs; // ustawienia w NVS, namespace "cydos"
