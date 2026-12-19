// Interfejs mini OS: pasek statusu + ekran glowny + aplikacje (dotykowe).
// Czcionki wbudowane LovyanGFX sa ASCII - teksty UI bez polskich znakow.
#include "ui.h"
#include "os.h"
#include "commands.h"
#include "ble_svc.h"
#include "wifi_svc.h"
#include "sd_svc.h"
#include "touch.h"
#include <SD.h>

#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
static const uint16_t C_BG = RGB(10, 14, 26);
static const uint16_t C_PANEL = RGB(24, 32, 54);
static const uint16_t C_PANEL2 = RGB(38, 50, 80);
static const uint16_t C_ACCENT = RGB(70, 160, 255);
static const uint16_t C_TEXT = RGB(235, 240, 250);
static const uint16_t C_DIM = RGB(125, 135, 155);
static const uint16_t C_OFF = RGB(60, 66, 84);
static const uint16_t C_OK = RGB(60, 200, 110);
static const uint16_t C_WARN = RGB(255, 170, 40);
static const uint16_t C_ERR = RGB(240, 85, 85);
static const uint16_t C_BLUE = RGB(45, 110, 225);

// ------------------------------------------------------------ ekran: jasnosc / inwersja
static uint8_t s_bl_pct = 80;
static bool s_invert = false;

void disp_set_brightness(uint8_t pct) {
  if (pct < 1) pct = 1;
  if (pct > 100) pct = 100;
  s_bl_pct = pct;
  tft.setBrightness((uint8_t)((uint16_t)pct * 255 / 100));
  g_prefs.putUChar("blp", pct);
}
uint8_t disp_get_brightness() { return s_bl_pct; }

void disp_set_invert(bool inv) {
  s_invert = inv;
  tft.invertDisplay(inv);
  g_prefs.putChar("inv", inv ? 1 : 0);
}
bool disp_get_invert() { return s_invert; }

void disp_init() {
  s_bl_pct = g_prefs.getUChar("blp", 80);
  int8_t inv = g_prefs.getChar("inv", -1);
  s_invert = inv < 0 ? (TFT_DEFAULT_INVERT != 0) : (inv != 0);
  tft.setBrightness((uint8_t)((uint16_t)s_bl_pct * 255 / 100));
  if (inv >= 0) tft.invertDisplay(s_invert);
}

// ------------------------------------------------------------ stan UI
enum Screen : uint8_t { S_HOME, S_TERM, S_LOGS, S_SD, S_SYS, S_SET, S_REBOOT };

struct Btn { int16_t x, y, w, h; };
static Btn mk(int x, int y, int w, int h) {
  Btn b;
  b.x = x; b.y = y; b.w = w; b.h = h;
  return b;
}
static bool inBtn(const Btn& b, int px, int py) {
  return px >= b.x && px < b.x + b.w && py >= b.y && py < b.y + b.h;
}

static Screen s_cur = S_HOME;
static bool s_needFull = true;
static LGFX_Sprite s_bar(&tft);

static char s_toast[48];
static uint32_t s_toastUntil = 0;

static uint32_t s_lastTermSeq = 0xFFFFFFFF, s_lastLogSeq = 0xFFFFFFFF;
static int s_logScroll = 0;
static uint32_t s_setSig = 0;
static uint32_t s_lastTick = 0, s_lastTouch = 0;
static bool s_down = false;
static uint8_t s_releaseCnt = 0;

struct SdEnt { char name[28]; uint32_t size; bool dir; };
static SdEnt s_sdEnts[40];
static int s_sdCount = 0, s_sdTop = 0;

// ------------------------------------------------------------ pomocnicze rysowanie
static void txt(const lgfx::IFont* f, uint16_t fg, uint16_t bg, textdatum_t d = textdatum_t::top_left, int pad = 0) {
  tft.setFont(f);
  tft.setTextSize(1);
  tft.setTextColor(fg, bg);
  tft.setTextDatum(d);
  tft.setTextPadding(pad);
}

static void drawBtn(const Btn& b, const char* label, uint16_t fill = C_PANEL2, uint16_t fg = C_TEXT) {
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 6, fill);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 6, C_ACCENT);
  txt(&fonts::Font2, fg, fill, textdatum_t::middle_center);
  tft.drawString(label, b.x + b.w / 2, b.y + b.h / 2);
}

static Btn navBtn(int i) { return i == 0 ? mk(4, 214, 72, 24) : mk(82 + (i - 1) * 76, 214, 70, 24); }

static void drawNav(const char* e1 = nullptr, const char* e2 = nullptr, const char* e3 = nullptr) {
  tft.fillRect(0, 212, CYD_SCREEN_W, 28, C_BG);
  drawBtn(navBtn(0), "< Home");
  if (e1) drawBtn(navBtn(1), e1);
  if (e2) drawBtn(navBtn(2), e2);
  if (e3) drawBtn(navBtn(3), e3);
}

// ------------------------------------------------------------ pasek statusu
static uint8_t btState() { return !ble_enabled() ? 0 : (ble_connected() ? 2 : 1); }

struct BarSnap {
  uint8_t bt, net, sd;
  uint32_t heapK, up;
  bool operator==(const BarSnap& o) const {
    return bt == o.bt && net == o.net && sd == o.sd && heapK == o.heapK && up == o.up;
  }
};
static BarSnap s_lastBar = {255, 255, 255, 0xFFFFFFFF, 0xFFFFFFFF};

static void chip(int x, int w, const char* t, uint16_t fill, uint16_t fg) {
  s_bar.fillRoundRect(x, 2, w, 18, 4, fill);
  s_bar.setFont(&fonts::Font2);
  s_bar.setTextSize(1);
  s_bar.setTextColor(fg, fill);
  s_bar.setTextDatum(textdatum_t::middle_center);
  s_bar.setTextPadding(0);
  s_bar.drawString(t, x + w / 2, 11);
}

static void updateBar(bool force) {
  BarSnap s;
  s.bt = btState();
  s.net = (uint8_t)wifi_state();
  s.sd = sd_ok() ? 1 : 0;
  s.heapK = ESP.getFreeHeap() / 1024;
  s.up = millis() / 1000;
  if (!force && s == s_lastBar) return;
  s_lastBar = s;

  s_bar.fillSprite(C_PANEL);
  uint16_t bt = s.bt == 0 ? C_OFF : (s.bt == 1 ? C_BLUE : C_OK);
  chip(4, 32, "BT", bt, s.bt == 0 ? C_DIM : C_TEXT);
  uint16_t nc = s.net == NET_OFF ? C_OFF : (s.net == NET_AP ? C_WARN : (s.net == NET_CONNECTING ? RGB(200, 200, 60) : C_OK));
  chip(40, 46, "WiFi", nc, s.net == NET_OFF ? C_DIM : TFT_BLACK);
  chip(90, 32, "SD", s.sd ? C_OK : C_OFF, s.sd ? TFT_BLACK : C_DIM);

  char t[40];
  uint32_t m = s.up / 60;
  if (m < 60) snprintf(t, sizeof t, "RAM %luk  %02lu:%02lu", (unsigned long)s.heapK, (unsigned long)m, (unsigned long)(s.up % 60));
  else snprintf(t, sizeof t, "RAM %luk  %luh%02lum", (unsigned long)s.heapK, (unsigned long)(m / 60), (unsigned long)(m % 60));
  s_bar.setFont(&fonts::Font2);
  s_bar.setTextColor(C_TEXT, C_PANEL);
  s_bar.setTextDatum(textdatum_t::middle_right);
  s_bar.setTextPadding(0);
  s_bar.drawString(t, 316, 11);
  s_bar.pushSprite(0, 0);
}

// ------------------------------------------------------------ ekran glowny
struct Tile { const char* icon; const char* label; Screen scr; };
static const Tile TILES[6] = {
    {">_", "Terminal", S_TERM}, {"LOG", "Logs", S_LOGS}, {"SD", "Files", S_SD},
    {"i", "System", S_SYS},     {"CFG", "Settings", S_SET}, {"PWR", "Restart", S_REBOOT}};

static Btn tileRect(int i) { return mk(8 + (i % 3) * 104, 30 + (i / 3) * 92, 96, 84); }

static void drawHome() {
  for (int i = 0; i < 6; i++) {
    Btn r = tileRect(i);
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 8, C_PANEL);
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 8, C_PANEL2);
    txt(&fonts::Font4, i == 5 ? C_ERR : C_ACCENT, C_PANEL, textdatum_t::middle_center);
    tft.drawString(TILES[i].icon, r.x + r.w / 2, r.y + 32);
    txt(&fonts::Font2, C_TEXT, C_PANEL, textdatum_t::middle_center);
    tft.drawString(TILES[i].label, r.x + r.w / 2, r.y + 65);
  }
}

// ------------------------------------------------------------ terminal
static const char* QUICK[5] = {"info", "ram", "ls", "led", "clear"};
static Btn quickBtn(int i) { return mk(4 + i * 62, 174, 58, 34); }

static void drawTermStatic() {
  for (int i = 0; i < 5; i++) drawBtn(quickBtn(i), QUICK[i]);
  drawNav();
  txt(&fonts::Font0, C_DIM, C_BG, textdatum_t::middle_left);
  tft.drawString("BLE: Nordic UART  |  UART 115200  |  WWW", 84, 226);
}

static void refreshTerm(bool force) {
  uint32_t total = g_term.seq();
  if (!force && total == s_lastTermSeq) return;
  s_lastTermSeq = total;
  const int rows = 14;
  txt(&fonts::Font0, C_TEXT, C_BG, textdatum_t::top_left, 320);
  int64_t first = g_term.firstValid();
  for (int r = 0; r < rows; r++) {
    int64_t idx = (int64_t)total - rows + r;
    char b[100];
    b[0] = 0;
    if (idx >= first && idx < (int64_t)total) g_term.get((uint32_t)idx, b, sizeof b);
    bool echo = false;
    for (int k = 0; k < 6 && b[k]; k++)
      if (b[k] == '>') echo = true;
    tft.setTextColor(echo ? C_ACCENT : C_TEXT, C_BG);
    tft.drawString(b, 2, 26 + r * 10);
  }
}

// ------------------------------------------------------------ logi
static void refreshLogs(bool force) {
  uint32_t total = g_log.seq();
  if (!force && total == s_lastLogSeq) return;
  s_lastLogSeq = total;
  const int rows = 18;
  int64_t first = g_log.firstValid();
  int64_t maxScroll = (int64_t)total - first - rows;
  if (maxScroll < 0) maxScroll = 0;
  if (s_logScroll > maxScroll) s_logScroll = (int)maxScroll;
  txt(&fonts::Font0, C_TEXT, C_BG, textdatum_t::top_left, 320);
  for (int r = 0; r < rows; r++) {
    int64_t idx = (int64_t)total - rows - s_logScroll + r;
    char b[100];
    b[0] = 0;
    if (idx >= first && idx < (int64_t)total) g_log.get((uint32_t)idx, b, sizeof b);
    uint16_t col = C_TEXT;
    if (strstr(b, "ERR") || strstr(b, "BLAD")) col = C_ERR;
    else if (strstr(b, "WARN")) col = C_WARN;
    tft.setTextColor(col, C_BG);
    tft.drawString(b, 2, 26 + r * 10);
  }
}

// ------------------------------------------------------------ pliki SD
static void sdScan() {
  s_sdCount = 0;
  s_sdTop = 0;
  if (!sd_ok()) return;
  File root = SD.open("/");
  if (!root) return;
  File f = root.openNextFile();
  while (f && s_sdCount < 40) {
    strlcpy(s_sdEnts[s_sdCount].name, f.name(), sizeof s_sdEnts[0].name);
    s_sdEnts[s_sdCount].size = f.size();
    s_sdEnts[s_sdCount].dir = f.isDirectory();
    s_sdCount++;
    f.close();
    f = root.openNextFile();
  }
  if (f) f.close();
  root.close();
}

static void drawSd() {
  tft.fillRect(0, 22, CYD_SCREEN_W, 190, C_BG);
  txt(&fonts::Font2, sd_ok() ? C_OK : C_ERR, C_BG);
  char b[64];
  if (sd_ok()) snprintf(b, sizeof b, "SD OK - %d wpisow w /", s_sdCount);
  else snprintf(b, sizeof b, "Brak karty SD (Mount = ponow)");
  tft.drawString(b, 6, 26);
  for (int i = 0; i < 9; i++) {
    int k = s_sdTop + i;
    if (k >= s_sdCount) break;
    int y = 46 + i * 18;
    txt(&fonts::Font2, s_sdEnts[k].dir ? C_ACCENT : C_TEXT, C_BG);
    char nm[28];
    snprintf(nm, sizeof nm, "%s%s", s_sdEnts[k].dir ? "/" : "", s_sdEnts[k].name);
    tft.drawString(nm, 6, y);
    if (!s_sdEnts[k].dir) {
      char sz[16];
      uint32_t v = s_sdEnts[k].size;
      if (v < 1024) snprintf(sz, sizeof sz, "%u B", (unsigned)v);
      else if (v < 1048576) snprintf(sz, sizeof sz, "%.1f KB", v / 1024.0);
      else snprintf(sz, sizeof sz, "%.1f MB", v / 1048576.0);
      txt(&fonts::Font2, C_DIM, C_BG, textdatum_t::top_right);
      tft.drawString(sz, 314, y);
    }
  }
  drawNav("Up", "Down", "Mount");
}

// ------------------------------------------------------------ system
static void refreshSys() {
  char b[64];
  int y = 28;
  auto line = [&](const char* k, const char* v) {
    txt(&fonts::Font2, C_DIM, C_BG);
    tft.drawString(k, 8, y);
    txt(&fonts::Font2, C_TEXT, C_BG, textdatum_t::top_left, 200);
    tft.drawString(v, 110, y);
    y += 17;
  };
  snprintf(b, sizeof b, "v%s (%s)", FW_VERSION, FW_BUILD);
  line("Firmware", b);
  snprintf(b, sizeof b, "%s rev%d, %d MHz", ESP.getChipModel(), (int)ESP.getChipRevision(), (int)ESP.getCpuFreqMHz());
  line("Chip", b);
  snprintf(b, sizeof b, "%u MB, panel %s", (unsigned)(ESP.getFlashChipSize() / 1048576), CYD_PANEL_NAME);
  line("Flash", b);
  snprintf(b, sizeof b, "%u kB wolne", (unsigned)(ESP.getFreeHeap() / 1024));
  line("RAM", b);
  snprintf(b, sizeof b, "%u kB (min)", (unsigned)(ESP.getMinFreeHeap() / 1024));
  line("RAM min", b);
  uint32_t s = millis() / 1000;
  snprintf(b, sizeof b, "%lud %02lu:%02lu:%02lu", (unsigned long)(s / 86400), (unsigned long)((s / 3600) % 24),
           (unsigned long)((s / 60) % 60), (unsigned long)(s % 60));
  line("Uptime", b);
  line("Wi-Fi", wifi_state_name());
  line("IP", wifi_ip().c_str());
  snprintf(b, sizeof b, "%s - %s", ble_name(), !ble_enabled() ? "off" : (ble_connected() ? "connected" : "advertising"));
  line("BLE", b);
  if (sd_ok()) snprintf(b, sizeof b, "OK %llu MB", (unsigned long long)(SD.cardSize() / 1048576ULL));
  else snprintf(b, sizeof b, "brak karty");
  line("SD", b);
}

// ------------------------------------------------------------ ustawienia
static int rowY(int i) { return 30 + i * 44; }

static uint32_t settingsSig() {
  return (uint32_t)wifi_state() | ((uint32_t)btState() << 4) | ((uint32_t)s_bl_pct << 8) | ((uint32_t)s_invert << 16);
}

static void drawSettings() {
  tft.fillRect(0, 22, CYD_SCREEN_W, 190, C_BG);
  char b[48];
  txt(&fonts::Font2, C_TEXT, C_BG);
  snprintf(b, sizeof b, "Brightness: %u%%", s_bl_pct);
  tft.drawString(b, 8, rowY(0) + 9);
  drawBtn(mk(200, rowY(0), 50, 34), "-");
  drawBtn(mk(258, rowY(0), 50, 34), "+");

  txt(&fonts::Font2, C_TEXT, C_BG);
  snprintf(b, sizeof b, "Wi-Fi: %s", wifi_state_name());
  tft.drawString(b, 8, rowY(1) + 9);
  drawBtn(mk(160, rowY(1), 46, 34), "AP");
  drawBtn(mk(212, rowY(1), 46, 34), "STA");
  drawBtn(mk(264, rowY(1), 46, 34), "OFF");

  txt(&fonts::Font2, C_TEXT, C_BG);
  snprintf(b, sizeof b, "Bluetooth: %s", ble_enabled() ? "ON" : "OFF");
  tft.drawString(b, 8, rowY(2) + 9);
  drawBtn(mk(200, rowY(2), 108, 34), ble_enabled() ? "Turn off" : "Turn on");

  txt(&fonts::Font2, C_TEXT, C_BG);
  snprintf(b, sizeof b, "Invert colors: %s", s_invert ? "ON" : "OFF");
  tft.drawString(b, 8, rowY(3) + 9);
  drawBtn(mk(200, rowY(3), 108, 34), "Toggle");
  drawNav();
  s_setSig = settingsSig();
}

// ------------------------------------------------------------ restart
static void drawReboot() {
  tft.fillRect(0, 22, CYD_SCREEN_W, 190, C_BG);
  txt(&fonts::Font4, C_TEXT, C_BG, textdatum_t::middle_center);
  tft.drawString("Restart device?", 160, 80);
  drawBtn(mk(40, 120, 110, 48), "Yes", C_ERR);
  drawBtn(mk(170, 120, 110, 48), "No");
  drawNav();
}

// ------------------------------------------------------------ przelaczanie ekranow
static void setScreen(Screen s) {
  s_cur = s;
  s_needFull = true;
  s_logScroll = 0;
  s_lastTermSeq = s_lastLogSeq = 0xFFFFFFFF;
  if (s == S_SD) sdScan();
}

static void drawFull() {
  tft.fillRect(0, 22, CYD_SCREEN_W, 218, C_BG);
  switch (s_cur) {
    case S_HOME: drawHome(); break;
    case S_TERM: drawTermStatic(); refreshTerm(true); break;
    case S_LOGS: drawNav("Up", "Down", "Clear"); refreshLogs(true); break;
    case S_SD: drawSd(); break;
    case S_SYS: drawNav(); refreshSys(); break;
    case S_SET: drawSettings(); break;
    case S_REBOOT: drawReboot(); break;
  }
}

static void drawToast() {
  tft.fillRoundRect(16, 92, 288, 52, 8, C_PANEL2);
  tft.drawRoundRect(16, 92, 288, 52, 8, C_WARN);
  txt(&fonts::Font2, C_TEXT, C_PANEL2, textdatum_t::middle_center);
  tft.drawString(s_toast, 160, 118);
}

void ui_toast(const char* t) {
  strlcpy(s_toast, t, sizeof s_toast);
  s_toastUntil = millis() + 3500;
  if (!s_toastUntil) s_toastUntil = 1;
  drawToast();
}

bool ui_goto(const char* n) {
  String s = n;
  s.toLowerCase();
  if (s == "home") setScreen(S_HOME);
  else if (s == "term") setScreen(S_TERM);
  else if (s == "logs") setScreen(S_LOGS);
  else if (s == "sd") setScreen(S_SD);
  else if (s == "sys") setScreen(S_SYS);
  else if (s == "set") setScreen(S_SET);
  else return false;
  return true;
}

// ------------------------------------------------------------ obsluga dotyku
static void handleTap(int x, int y) {
  if (s_toastUntil) {  // dotkniecie zamyka komunikat
    s_toastUntil = 0;
    s_needFull = true;
    return;
  }
  if (s_cur == S_HOME) {
    for (int i = 0; i < 6; i++)
      if (inBtn(tileRect(i), x, y)) { setScreen(TILES[i].scr); return; }
    return;
  }
  if (inBtn(navBtn(0), x, y)) { setScreen(S_HOME); return; }

  switch (s_cur) {
    case S_TERM:
      for (int i = 0; i < 5; i++) {
        if (!inBtn(quickBtn(i), x, y)) continue;
        if (i == 4) g_term.clear();
        else cmd_execute(i == 3 ? "led toggle" : QUICK[i], SRC_TOUCH);
        s_lastTermSeq = 0xFFFFFFFF;
        return;
      }
      break;
    case S_LOGS:
      if (inBtn(navBtn(1), x, y)) { s_logScroll += 9; s_lastLogSeq = 0xFFFFFFFF; }
      else if (inBtn(navBtn(2), x, y)) { s_logScroll = s_logScroll > 9 ? s_logScroll - 9 : 0; s_lastLogSeq = 0xFFFFFFFF; }
      else if (inBtn(navBtn(3), x, y)) { g_log.clear(); s_logScroll = 0; s_lastLogSeq = 0xFFFFFFFF; }
      break;
    case S_SD:
      if (inBtn(navBtn(1), x, y)) { s_sdTop = s_sdTop > 8 ? s_sdTop - 9 : 0; s_needFull = true; }
      else if (inBtn(navBtn(2), x, y)) { if (s_sdTop + 9 < s_sdCount) s_sdTop += 9; s_needFull = true; }
      else if (inBtn(navBtn(3), x, y)) { sd_mount(); sdScan(); s_needFull = true; }
      break;
    case S_SET:
      if (inBtn(mk(200, rowY(0), 50, 34), x, y)) { disp_set_brightness(s_bl_pct > 15 ? s_bl_pct - 10 : 5); s_needFull = true; }
      else if (inBtn(mk(258, rowY(0), 50, 34), x, y)) { disp_set_brightness(s_bl_pct < 91 ? s_bl_pct + 10 : 100); s_needFull = true; }
      else if (inBtn(mk(160, rowY(1), 46, 34), x, y)) { cmd_execute("wifi ap", SRC_TOUCH); }
      else if (inBtn(mk(212, rowY(1), 46, 34), x, y)) {
        String r = cmd_execute("wifi sta", SRC_TOUCH);
        if (r.startsWith("BLAD")) ui_toast("No saved network: wifi connect");
      }
      else if (inBtn(mk(264, rowY(1), 46, 34), x, y)) { cmd_execute("wifi off", SRC_TOUCH); }
      else if (inBtn(mk(200, rowY(2), 108, 34), x, y)) { cmd_execute(ble_enabled() ? "ble off" : "ble on", SRC_TOUCH); s_needFull = true; }
      else if (inBtn(mk(200, rowY(3), 108, 34), x, y)) { disp_set_invert(!s_invert); s_needFull = true; }
      break;
    case S_REBOOT:
      if (inBtn(mk(40, 120, 110, 48), x, y)) cmd_execute("reboot", SRC_TOUCH);
      else if (inBtn(mk(170, 120, 110, 48), x, y)) setScreen(S_HOME);
      break;
    default: break;
  }
}

static void pollTouch() {
  TouchPoint p;
  if (touch_read(p)) {
    s_releaseCnt = 0;
    if (!s_down) {
      s_down = true;
      handleTap(p.x, p.y);
    }
  } else if (s_down) {
    if (++s_releaseCnt >= 3) s_down = false;
  }
}

// ------------------------------------------------------------ API
void ui_splash(const char* status) {
  tft.fillScreen(C_BG);
  txt(&fonts::Font4, C_ACCENT, C_BG, textdatum_t::middle_center);
  tft.drawString("CYD-OS", 160, 90);
  txt(&fonts::Font2, C_DIM, C_BG, textdatum_t::middle_center);
  char b[48];
  snprintf(b, sizeof b, "v%s  (%s)", FW_VERSION, FW_BUILD);
  tft.drawString(b, 160, 118);
  txt(&fonts::Font2, C_TEXT, C_BG, textdatum_t::middle_center, 300);
  tft.drawString(status, 160, 170);
}

void ui_begin() {
  s_bar.setColorDepth(16);
  s_bar.createSprite(CYD_SCREEN_W, 22);
  s_cur = S_HOME;
  s_needFull = true;
  tft.fillScreen(C_BG);
  updateBar(true);
}

void ui_loop() {
  uint32_t now = millis();
  if (s_toastUntil && (int32_t)(now - s_toastUntil) >= 0) {
    s_toastUntil = 0;
    s_needFull = true;
  }
  if (s_needFull) {
    s_needFull = false;
    drawFull();
    if (s_toastUntil) drawToast();
  }
  if (now - s_lastTouch >= 20) {
    s_lastTouch = now;
    pollTouch();
  }
  if (now - s_lastTick >= 500) {
    s_lastTick = now;
    updateBar(false);
    if (!s_toastUntil) {
      if (s_cur == S_SYS && (now / 500) % 2 == 0) refreshSys();
      if (s_cur == S_SET && settingsSig() != s_setSig) s_needFull = true;
    }
  }
  if (!s_toastUntil && !s_needFull) {
    if (s_cur == S_TERM) refreshTerm(false);
    else if (s_cur == S_LOGS) refreshLogs(false);
  }
}
