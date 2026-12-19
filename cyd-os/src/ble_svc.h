#pragma once
#include <Arduino.h>

// BLE przez NimBLE, profil Nordic UART Service (NUS):
//   Service  6E400001-B5A3-F393-E0A9-E50E24DCCA9E
//   RX (zapis z telefonu)   6E400002-...
//   TX (notyfikacje do tel) 6E400003-...
void        ble_begin(const char* name);
void        ble_set_enabled(bool on);
bool        ble_enabled();
bool        ble_connected();
const char* ble_name();
bool        ble_pop_command(String& out);      // komenda odebrana przez BLE (kolejka)
void        ble_notify_text(const String& s);  // wysyla tekst do podlaczonego klienta
