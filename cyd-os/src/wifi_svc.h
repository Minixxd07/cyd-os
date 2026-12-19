#pragma once
#include <Arduino.h>

enum NetState : uint8_t { NET_OFF = 0, NET_AP = 1, NET_CONNECTING = 2, NET_STA = 3 };

#define WIFI_AP_SSID "CYD-OS"
#define WIFI_AP_PASS "cyd12345"

void        wifi_begin();                 // wg zapisanych ustawien
void        wifi_loop();
NetState    wifi_state();
const char* wifi_state_name();
String      wifi_ip();
String      wifi_saved_ssid();
void        wifi_start_ap(bool persist = true);
void        wifi_start_sta(const String& ssid, const String& pass, bool persist = true);
void        wifi_stop(bool persist = true);
