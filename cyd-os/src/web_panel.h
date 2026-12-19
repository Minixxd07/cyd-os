#pragma once
#include <Arduino.h>

void web_start();   // idempotentne; wolane gdy Wi-Fi jest gotowe
void web_stop();
void web_loop();
bool web_running();
