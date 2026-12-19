#include "commands.h"
#include "os.h"
#include "ble_svc.h"
#include "wifi_svc.h"
#include "web_panel.h"
#include "sd_svc.h"
#include "ui.h"
#include <SD.h>
#include <WiFi.h>

static const char* TAGS[] = {"UART", "BLE", "WEB", "UI"};
static bool s_led = false;

// ------------------------------------------------------------ pomocnicze
static void led_set(bool r, bool g, bool b) {
  digitalWrite(LED_R, r ? LOW : HIGH);
  digitalWrite(LED_G, g ? LOW : HIGH);
  digitalWrite(LED_B, b ? LOW : HIGH);
  s_led = r || g || b;
}

static String fmtUptime() {
  uint32_t s = millis() / 1000;
  char b[32];
  snprintf(b, sizeof b, "%lud %02lu:%02lu:%02lu", (unsigned long)(s / 86400), (unsigned long)((s / 3600) % 24),
           (unsigned long)((s / 60) % 60), (unsigned long)(s % 60));
  return String(b);
}

static String fmtSize(uint64_t v) {
  char s[24];
  if (v < 1024ULL) snprintf(s, sizeof s, "%u B", (unsigned)v);
  else if (v < 1024ULL * 1024) snprintf(s, sizeof s, "%.1f KB", v / 1024.0);
  else if (v < 1024ULL * 1024 * 1024) snprintf(s, sizeof s, "%.1f MB", v / 1048576.0);
  else snprintf(s, sizeof s, "%.2f GB", v / 1073741824.0);
  return String(s);
}

static int tokenize(const String& s, String* tok, int maxTok) {
  int n = 0, i = 0, len = s.length();
  while (i < len && n < maxTok) {
    while (i < len && s[i] == ' ') i++;
    if (i >= len) break;
    String t;
    if (s[i] == '"') {
      i++;
      while (i < len && s[i] != '"') t += s[i++];
      i++;
    } else {
      while (i < len && s[i] != ' ') t += s[i++];
    }
    tok[n++] = t;
  }
  return n;
}

static String restOf(const String& line) {
  int i = line.indexOf(' ');
  if (i < 0) return "";
  String r = line.substring(i + 1);
  r.trim();
  return r;
}

// ------------------------------------------------------------ akcje odroczone
enum Pending : uint8_t { P_NONE, P_REBOOT, P_WIFI_AP, P_WIFI_STA, P_WIFI_OFF };
static Pending s_pend = P_NONE;
static uint32_t s_pendAt = 0;
static String s_pSsid, s_pPass;

static void schedule(Pending p, uint32_t delayMs = 700) {
  s_pend = p;
  s_pendAt = millis() + delayMs;
}

void cmd_loop() {
  if (s_pend == P_NONE || (int32_t)(millis() - s_pendAt) < 0) return;
  Pending p = s_pend;
  s_pend = P_NONE;
  switch (p) {
    case P_REBOOT: os_log("Restart..."); delay(100); ESP.restart(); break;
    case P_WIFI_AP: wifi_start_ap(true); break;
    case P_WIFI_STA: wifi_start_sta(s_pSsid, s_pPass, true); break;
    case P_WIFI_OFF: wifi_stop(true); break;
    default: break;
  }
}

// ------------------------------------------------------------ komendy
static String cmdHelp() {
  return String(
      "Komendy:\n"
      " help, info, ram, uptime, ver\n"
      " log [n], clear, echo <txt>, msg <txt>\n"
      " led <r g b | on | off | toggle>\n"
      " bl <1-100>, invert <0|1>\n"
      " ls [dir], cat <plik>, sd [mount]\n"
      " wifi [ap|sta|off|scan|connect <ssid> [haslo]]\n"
      " ble [on|off], web, webpass <haslo>\n"
      " app <home|term|logs|sd|sys|set>\n"
      " reboot");
}

static String cmdInfo() {
  String o;
  o.reserve(400);
  char b[120];
  snprintf(b, sizeof b, "CYD-OS v%s (%s)\n", FW_VERSION, FW_BUILD);
  o += b;
  snprintf(b, sizeof b, "Chip: %s rev%d, %d MHz\n", ESP.getChipModel(), (int)ESP.getChipRevision(), (int)ESP.getCpuFreqMHz());
  o += b;
  snprintf(b, sizeof b, "Flash: %s, panel: %s\n", fmtSize(ESP.getFlashChipSize()).c_str(), CYD_PANEL_NAME);
  o += b;
  snprintf(b, sizeof b, "RAM: %u kB wolne (min %u kB)\n", (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024));
  o += b;
  o += "Uptime: " + fmtUptime() + "\n";
  snprintf(b, sizeof b, "WiFi: %s %s\n", wifi_state_name(), wifi_ip().c_str());
  o += b;
  snprintf(b, sizeof b, "BLE: %s (%s)\n", ble_name(), !ble_enabled() ? "off" : (ble_connected() ? "polaczone" : "reklamuje"));
  o += b;
  if (sd_ok()) {
    snprintf(b, sizeof b, "SD: OK %s", fmtSize(SD.cardSize()).c_str());
  } else {
    snprintf(b, sizeof b, "SD: brak karty");
  }
  o += b;
  return o;
}

static String cmdLs(const String& path) {
  if (!sd_ok()) return "BLAD: brak karty SD";
  File dir = SD.open(path.length() ? path.c_str() : "/");
  if (!dir) return "BLAD: nie moge otworzyc " + path;
  if (!dir.isDirectory()) { dir.close(); return "BLAD: to nie katalog"; }
  String o;
  int n = 0;
  File f = dir.openNextFile();
  while (f && n < 60) {
    if (f.isDirectory()) {
      o += "[D] " + String(f.name()) + "\n";
    } else {
      o += "    " + String(f.name()) + "  " + fmtSize(f.size()) + "\n";
    }
    n++;
    f.close();
    f = dir.openNextFile();
  }
  if (f) f.close();
  dir.close();
  if (!n) return "(pusto)";
  o.trim();
  return o;
}

static String cmdCat(const String& path) {
  if (!sd_ok()) return "BLAD: brak karty SD";
  if (!path.length()) return "uzycie: cat <plik>";
  File f = SD.open(path.c_str());
  if (!f || f.isDirectory()) { if (f) f.close(); return "BLAD: nie moge otworzyc pliku"; }
  String o;
  int n = 0;
  while (f.available() && n < 1200) {
    char c = f.read();
    if (c != '\r') o += c;
    n++;
  }
  bool more = f.available();
  f.close();
  if (more) o += "\n...(ucieto)";
  return o;
}

static String cmdWifi(String* a, int n) {
  if (n < 2) {
    String o = "WiFi: " + String(wifi_state_name()) + " IP " + wifi_ip();
    String s = wifi_saved_ssid();
    if (s.length()) o += "\nzapisana siec: " + s;
    o += "\nAP: " WIFI_AP_SSID " / " WIFI_AP_PASS;
    return o;
  }
  String sub = a[1];
  sub.toLowerCase();
  if (sub == "ap") {
    schedule(P_WIFI_AP);
    return "Tryb AP '" WIFI_AP_SSID "' (haslo " WIFI_AP_PASS "), panel http://192.168.4.1/";
  }
  if (sub == "off") {
    schedule(P_WIFI_OFF);
    return "Wylaczam Wi-Fi...";
  }
  if (sub == "sta") {
    if (!wifi_saved_ssid().length()) return "BLAD: brak zapisanej sieci, uzyj: wifi connect <ssid> <haslo>";
    s_pSsid = g_prefs.getString("ssid", "");
    s_pPass = g_prefs.getString("wpass", "");
    schedule(P_WIFI_STA);
    return "Lacze z " + s_pSsid + "...";
  }
  if (sub == "connect") {
    if (n < 3) return "uzycie: wifi connect <ssid> [haslo]  (spacje: \"moja siec\")";
    s_pSsid = a[2];
    s_pPass = n > 3 ? a[3] : "";
    schedule(P_WIFI_STA);
    return "Lacze z " + s_pSsid + "... (przy bledzie wroce do AP)";
  }
  if (sub == "scan") {
    if (wifi_state() == NET_OFF) return "BLAD: najpierw wlacz Wi-Fi";
    if (wifi_state() == NET_CONNECTING) return "BLAD: trwa laczenie, sproboj pozniej";
    if (wifi_state() == NET_AP) WiFi.mode(WIFI_AP_STA);
    int cnt = WiFi.scanNetworks();
    if (cnt <= 0) return "brak sieci";
    String o;
    for (int i = 0; i < cnt && i < 12; i++) {
      char b[80];
      snprintf(b, sizeof b, "%ddBm %s%s\n", (int)WiFi.RSSI(i), WiFi.SSID(i).c_str(),
               WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? " (otwarta)" : "");
      o += b;
    }
    WiFi.scanDelete();
    o.trim();
    return o;
  }
  return "uzycie: wifi [ap|sta|off|scan|connect <ssid> [haslo]]";
}

static String dispatch(const String& line) {
  String a[6];
  int n = tokenize(line, a, 6);
  if (!n) return "";
  String c = a[0];
  c.toLowerCase();

  if (c == "help" || c == "?") return cmdHelp();
  if (c == "info" || c == "sys") return cmdInfo();
  if (c == "ver") return String("CYD-OS v") + FW_VERSION + " (" + FW_BUILD + ")";
  if (c == "uptime") return fmtUptime();
  if (c == "ram") {
    char b[100];
    snprintf(b, sizeof b, "wolne %u kB, min %u kB, najw. blok %u kB", (unsigned)(ESP.getFreeHeap() / 1024),
             (unsigned)(ESP.getMinFreeHeap() / 1024), (unsigned)(ESP.getMaxAllocHeap() / 1024));
    return String(b);
  }
  if (c == "echo") return restOf(line);
  if (c == "msg") {
    String t = restOf(line);
    if (!t.length()) return "uzycie: msg <tekst>";
    ui_toast(t.c_str());
    return "OK";
  }
  if (c == "clear") { g_term.clear(); return ""; }
  if (c == "log") {
    int cnt = n > 1 ? a[1].toInt() : 10;
    if (cnt < 1) cnt = 10;
    if (cnt > 30) cnt = 30;
    uint32_t total = g_log.seq();
    uint32_t first = g_log.firstValid();
    uint32_t start = total > (uint32_t)cnt ? total - cnt : 0;
    if (start < first) start = first;
    String o;
    char b[100];
    for (uint32_t i = start; i < total; i++)
      if (g_log.get(i, b, sizeof b)) { o += b; o += "\n"; }
    o.trim();
    return o;
  }
  if (c == "led") {
    String s = n > 1 ? a[1] : "toggle";
    s.toLowerCase();
    if (s == "on") led_set(1, 1, 1);
    else if (s == "off") led_set(0, 0, 0);
    else if (s == "toggle") { if (s_led) led_set(0, 0, 0); else led_set(1, 1, 1); }
    else if (n >= 4) led_set(a[1].toInt() != 0, a[2].toInt() != 0, a[3].toInt() != 0);
    else return "uzycie: led <r g b | on | off | toggle>";
    return s_led ? "LED: wl." : "LED: wyl.";
  }
  if (c == "bl") {
    if (n < 2) { char b[40]; snprintf(b, sizeof b, "jasnosc %u%%", disp_get_brightness()); return String(b); }
    int v = a[1].toInt();
    if (v < 1 || v > 100) return "uzycie: bl <1-100>";
    disp_set_brightness((uint8_t)v);
    return "OK";
  }
  if (c == "invert") {
    if (n < 2) return String("invert ") + (disp_get_invert() ? "1" : "0");
    disp_set_invert(a[1].toInt() != 0);
    return "OK (zapisano)";
  }
  if (c == "ls") return cmdLs(n > 1 ? a[1] : String("/"));
  if (c == "cat") return cmdCat(n > 1 ? a[1] : String(""));
  if (c == "sd") {
    if (n > 1 && a[1] == "mount") sd_mount();
    if (!sd_ok()) return "SD: brak karty";
    return "SD: OK " + fmtSize(sd_used_bytes()) + " / " + fmtSize(sd_total_bytes());
  }
  if (c == "wifi") return cmdWifi(a, n);
  if (c == "ble") {
    if (n > 1) {
      if (a[1] == "on") ble_set_enabled(true);
      else if (a[1] == "off") ble_set_enabled(false);
    }
    return String("BLE ") + ble_name() + ": " + (!ble_enabled() ? "off" : (ble_connected() ? "polaczone" : "reklamuje"));
  }
  if (c == "web") {
    if (!web_running()) return "panel WWW nieaktywny (wlacz Wi-Fi)";
    return "http://" + wifi_ip() + "/  (uzytkownik: admin)";
  }
  if (c == "webpass") {
    if (n < 2 || a[1].length() < 4) return "uzycie: webpass <haslo (min 4 znaki)>";
    g_prefs.putString("webpass", a[1]);
    return "Haslo panelu WWW zapisane";
  }
  if (c == "app") {
    if (n < 2 || !ui_goto(a[1].c_str())) return "uzycie: app <home|term|logs|sd|sys|set>";
    return "OK";
  }
  if (c == "reboot" || c == "restart") {
    schedule(P_REBOOT, 900);
    return "Restart za chwile...";
  }
  return "nieznana komenda '" + a[0] + "' (help)";
}

String cmd_execute(const String& lineIn, CmdSource src) {
  String line = lineIn;
  line.trim();
  if (!line.length()) return "";

  char echo[120];
  snprintf(echo, sizeof echo, "%s> %s", TAGS[src], line.c_str());
  g_term.add(echo, 52);
  os_log("cmd[%s] %s", TAGS[src], line.c_str());

  String out = dispatch(line);
  out.replace("\r", "");

  int len = out.length();
  int s = 0;
  while (s <= len) {
    int e = out.indexOf('\n', s);
    if (e < 0) e = len;
    String part = out.substring(s, e);
    if (part.length() || e < len) g_term.add(part.c_str(), 52);
    s = e + 1;
  }
  return out;
}
