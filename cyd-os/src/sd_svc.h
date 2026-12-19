#pragma once
#include <Arduino.h>

bool     sd_mount();         // (re)montuje karte na VSPI
bool     sd_ok();
uint64_t sd_total_bytes();
uint64_t sd_used_bytes();
