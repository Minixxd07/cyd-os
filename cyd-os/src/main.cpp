// CYD-OS - mini OS dla Cheap Yellow Display (ESP32-2432S028)
#include "os.h"
#include "ui.h"
#include "touch.h"
#include "sd_svc.h"
#include "ble_svc.h"
#include "wifi_svc.h"
#include "web_panel.h"
#include "commands.h"

LGFX tft;
Preferences g_prefs;

static String s_serialBuf;

static void serial_poll() {
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\n') {
      String r = cmd_execute(s_serialBuf, SRC_UART);
      s_serialBuf = "";
      if (r.length()) Serial.println(r);
      Serial.print("> ");
    } else if (ch != '\r') {
      if (s_serialBuf.length() < 200) s_serialBuf += ch;
    }
  }
}

void setup() {
  Serial.begin(115200);
  board_init_pins();
  g_log.init();
  g_term.init();
  g_prefs.begin("cydos", false);

  tft.init();
  tft.setRotation(CYD_ROTATION);
  disp_init();
  ui_splash("Start...");
  os_log("CYD-OS v%s (%s) start, panel %s", FW_VERSION, FW_BUILD, CYD_PANEL_NAME);

  touch_begin();

  ui_splash("Karta SD...");
  sd_mount();

  ui_splash("Bluetooth...");
  ble_begin("CYD-OS");

  ui_splash("Wi-Fi...");
  wifi_begin();

  ui_begin();
  os_log("Gotowe. Wpisz 'help' (UART 115200 / BLE / WWW)");
  Serial.print("> ");
}

void loop() {
  serial_poll();

  String cmd;
  while (ble_pop_command(cmd)) {
    String r = cmd_execute(cmd, SRC_BLE);
    if (r.length()) ble_notify_text(r + "\n");
  }

  web_loop();
  wifi_loop();
  cmd_loop();
  ui_loop();
  delay(2);
}
