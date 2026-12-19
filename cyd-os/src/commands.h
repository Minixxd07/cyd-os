#pragma once
#include <Arduino.h>

enum CmdSource : uint8_t { SRC_UART = 0, SRC_BLE = 1, SRC_WEB = 2, SRC_TOUCH = 3 };

// Wykonuje komende tekstowa, zwraca odpowiedz (moze byc wieloliniowa, bez konca '\n').
// Wywolywac TYLKO z glownej petli (loop) - komendy dotykaja wyswietlacza.
String cmd_execute(const String& line, CmdSource src);

// Obsluga akcji odroczonych (restart, zmiana trybu Wi-Fi) - wolac w loop().
void cmd_loop();
