#include "os_log.h"
#include <stdarg.h>

LineRing g_log;
LineRing g_term;

void LineRing::init() {
  if (!_m) _m = xSemaphoreCreateMutex();
}

uint32_t LineRing::_fv() const {
  uint32_t f = _total > (uint32_t)N ? _total - N : 0;
  return f > _first ? f : _first;
}

void LineRing::add(const char* s, int wrap) {
  if (!_m || !s) return;
  size_t len = strlen(s);
  size_t chunk = (wrap > 0 && wrap < W - 1) ? (size_t)wrap : (size_t)(W - 1);
  xSemaphoreTake(_m, portMAX_DELAY);
  size_t pos = 0;
  do {
    size_t n = len - pos;
    if (n > chunk) n = chunk;
    char* dst = _l[_total % N];
    memcpy(dst, s + pos, n);
    dst[n] = 0;
    _total++;
    pos += n;
  } while (pos < len);
  xSemaphoreGive(_m);
}

uint32_t LineRing::seq() { return _total; }

uint32_t LineRing::firstValid() {
  if (!_m) return 0;
  xSemaphoreTake(_m, portMAX_DELAY);
  uint32_t f = _fv();
  xSemaphoreGive(_m);
  return f;
}

bool LineRing::get(uint32_t index, char* out, size_t outLen) {
  if (!_m || !out || !outLen) return false;
  xSemaphoreTake(_m, portMAX_DELAY);
  bool ok = index >= _fv() && index < _total;
  if (ok) strlcpy(out, _l[index % N], outLen);
  xSemaphoreGive(_m);
  return ok;
}

void LineRing::clear() {
  if (!_m) return;
  xSemaphoreTake(_m, portMAX_DELAY);
  _first = _total;
  xSemaphoreGive(_m);
}

void os_log(const char* fmt, ...) {
  char msg[128];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);
  uint32_t s = millis() / 1000;
  char line[160];
  snprintf(line, sizeof line, "%02u:%02u %s", (unsigned)((s / 60) % 100), (unsigned)(s % 60), msg);
  Serial.println(line);
  g_log.add(line);
}
