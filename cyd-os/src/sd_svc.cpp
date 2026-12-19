#include "sd_svc.h"
#include "os.h"
#include <SPI.h>
#include <SD.h>

// SD siedzi na VSPI (SPI3) z wlasnymi pinami - wyswietlacz uzywa HSPI (SPI2).
static SPIClass s_spi(VSPI);
static bool s_ok = false;

bool sd_mount() {
  if (s_ok) {
    SD.end();
    s_ok = false;
  }
  s_spi.end();
  s_spi.begin(SD_SCLK, SD_MISO, SD_MOSI, SD_CS);
  s_ok = SD.begin(SD_CS, s_spi, SD_SPI_FREQ);
  if (s_ok && SD.cardType() == CARD_NONE) s_ok = false;
  if (s_ok) {
    os_log("SD: zamontowano, %llu MB", (unsigned long long)(SD.cardSize() / (1024ULL * 1024ULL)));
  } else {
    os_log("SD: WARN brak karty / blad montowania");
  }
  return s_ok;
}

bool sd_ok() { return s_ok; }
uint64_t sd_total_bytes() { return s_ok ? SD.totalBytes() : 0; }
uint64_t sd_used_bytes() { return s_ok ? SD.usedBytes() : 0; }
