#pragma once
#include <Arduino.h>

// Kolowy bufor linii tekstu, bezpieczny miedzy watkami (BLE / loop / WWW).
class LineRing {
public:
  static constexpr int N = 64;   // liczba linii
  static constexpr int W = 100;  // maks. dlugosc linii (z '\0')

  void     init();
  void     add(const char* line, int wrap = 0);  // wrap>0: tnie dluzsze linie
  uint32_t seq();                                // laczna liczba dodanych linii
  uint32_t firstValid();                         // najstarsza dostepna linia
  bool     get(uint32_t index, char* out, size_t outLen);
  void     clear();

private:
  uint32_t _fv() const;
  char     _l[N][W];
  uint32_t _total = 0;
  uint32_t _first = 0;
  SemaphoreHandle_t _m = nullptr;
};

extern LineRing g_log;   // logi systemowe
extern LineRing g_term;  // terminal (komendy + odpowiedzi)

void os_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
