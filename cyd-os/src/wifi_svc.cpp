#include "wifi_svc.h"
#include "os.h"
#include "web_panel.h"
#include <WiFi.h>

static NetState s_state = NET_OFF;
static uint32_t s_t0 = 0;

NetState wifi_state() { return s_state; }

const char* wifi_state_name() {
  switch (s_state) {
    case NET_AP: return "AP";
    case NET_CONNECTING: return "CONNECTING";
    case NET_STA: return "STA OK";
    default: return "OFF";
  }
}

String wifi_ip() {
  if (s_state == NET_AP) return WiFi.softAPIP().toString();
  if (s_state == NET_STA) return WiFi.localIP().toString();
  return "-";
}

String wifi_saved_ssid() { return g_prefs.getString("ssid", ""); }

void wifi_start_ap(bool persist) {
  web_stop();
  WiFi.disconnect(true);
  delay(50);
  WiFi.mode(WIFI_AP);
  bool ok = WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASS);
  s_state = ok ? NET_AP : NET_OFF;
  if (persist) g_prefs.putString("wmode", "ap");
  if (ok) {
    os_log("WiFi: AP '%s' (haslo %s) IP %s", WIFI_AP_SSID, WIFI_AP_PASS, WiFi.softAPIP().toString().c_str());
    web_start();
  } else {
    os_log("WiFi: ERR start AP nieudany");
  }
}

void wifi_start_sta(const String& ssid, const String& pass, bool persist) {
  web_stop();
  WiFi.disconnect(true);
  delay(50);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), pass.c_str());
  s_state = NET_CONNECTING;
  s_t0 = millis();
  if (persist) {
    g_prefs.putString("wmode", "sta");
    g_prefs.putString("ssid", ssid);
    g_prefs.putString("wpass", pass);
  }
  os_log("WiFi: lacze z '%s'...", ssid.c_str());
}

void wifi_stop(bool persist) {
  web_stop();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  s_state = NET_OFF;
  if (persist) g_prefs.putString("wmode", "off");
  os_log("WiFi: wylaczone");
}

void wifi_begin() {
  WiFi.persistent(false);
  String mode = g_prefs.getString("wmode", "ap");
  if (mode == "off") {
    wifi_stop(false);
  } else if (mode == "sta" && g_prefs.getString("ssid", "").length()) {
    wifi_start_sta(g_prefs.getString("ssid", ""), g_prefs.getString("wpass", ""), false);
  } else {
    wifi_start_ap(false);
  }
}

void wifi_loop() {
  if (s_state == NET_CONNECTING) {
    if (WiFi.status() == WL_CONNECTED) {
      s_state = NET_STA;
      os_log("WiFi: polaczono, IP %s", WiFi.localIP().toString().c_str());
      web_start();
    } else if (millis() - s_t0 > 20000) {
      os_log("WiFi: WARN brak polaczenia, wracam do trybu AP");
      wifi_start_ap(false);
    }
  } else if (s_state == NET_STA && WiFi.status() != WL_CONNECTED) {
    s_state = NET_CONNECTING;
    s_t0 = millis();
    os_log("WiFi: WARN utracono polaczenie");
  }
}
