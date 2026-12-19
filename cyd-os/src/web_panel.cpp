#include "web_panel.h"
#include "os.h"
#include "commands.h"
#include "wifi_svc.h"
#include "ble_svc.h"
#include "sd_svc.h"
#include <WebServer.h>

static WebServer s_srv(80);
static bool s_init = false;
static bool s_run = false;

static const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="pl"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CYD-OS</title>
<style>
:root{color-scheme:dark}
body{margin:0;font:14px system-ui,sans-serif;background:#0a0e1a;color:#e8edf8}
header{padding:12px 16px;background:#18203a;display:flex;gap:10px;flex-wrap:wrap;align-items:center}
h1{font-size:18px;margin:0 12px 0 0;color:#46a0ff}
.chip{padding:2px 10px;border-radius:12px;background:#26324f;font-size:12px}
main{padding:16px;max-width:900px;margin:auto}
h2{font-size:13px;color:#7d879b;margin:14px 0 4px;text-transform:uppercase;letter-spacing:.06em}
pre{background:#05070e;border:1px solid #26324f;border-radius:8px;padding:10px;height:220px;overflow:auto;margin:0;white-space:pre-wrap;font:12px ui-monospace,Consolas,monospace}
form{display:flex;gap:8px;margin-top:8px}
input{flex:1;padding:10px;border-radius:8px;border:1px solid #26324f;background:#05070e;color:inherit;font:inherit}
button{padding:10px 14px;border:0;border-radius:8px;background:#2d6ee1;color:#fff;font:inherit;cursor:pointer}
.q{margin-top:8px}.q button{background:#26324f;padding:6px 12px;margin:2px 4px 2px 0}
</style></head><body>
<header><h1>CYD-OS</h1>
<span class="chip" id="s_ver">...</span><span class="chip" id="s_ram"></span>
<span class="chip" id="s_up"></span><span class="chip" id="s_ble"></span>
<span class="chip" id="s_wifi"></span><span class="chip" id="s_sd"></span></header>
<main>
<h2>Terminal</h2>
<pre id="out"></pre>
<form id="f"><input id="c" placeholder="komenda, np. help" autocomplete="off" autofocus><button>Wyslij</button></form>
<div class="q" id="q"></div>
<h2>Logi systemowe</h2>
<pre id="log"></pre>
</main>
<script>
const $=id=>document.getElementById(id);
let since=0;
async function send(c){
  try{
    const r=await fetch('/api/cmd',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'c='+encodeURIComponent(c)});
    const t=await r.text();
    $('out').textContent+='> '+c+'\n'+t+(t.endsWith('\n')?'':'\n');
    $('out').scrollTop=1e9;
  }catch(e){$('out').textContent+='! brak polaczenia\n';}
}
$('f').onsubmit=e=>{e.preventDefault();const v=$('c').value.trim();if(v){send(v);$('c').value='';}};
['help','info','ram','ls','led toggle','wifi','ble','clear'].forEach(c=>{
  const b=document.createElement('button');b.textContent=c;b.onclick=()=>send(c);$('q').appendChild(b);});
async function poll(){
  try{
    const r=await fetch('/api/log?since='+since);const t=await r.text();
    const i=t.indexOf('\n');since=parseInt(t.slice(1,i))||since;
    const body=t.slice(i+1);if(body){$('log').textContent+=body;$('log').scrollTop=1e9;}
  }catch(e){}
}
async function stat(){
  try{
    const s=await (await fetch('/api/status')).json();
    $('s_ver').textContent='v'+s.ver+' ('+s.build+')';
    $('s_ram').textContent='RAM '+Math.round(s.heap/1024)+' kB';
    $('s_up').textContent='up '+Math.floor(s.up/60)+' min';
    $('s_ble').textContent='BLE: '+s.ble;
    $('s_wifi').textContent='Wi-Fi: '+s.wifi+' '+s.ip;
    $('s_sd').textContent='SD: '+(s.sd?'OK':'brak');
  }catch(e){}
}
setInterval(poll,1500);setInterval(stat,3000);poll();stat();
</script></body></html>)HTML";

static bool auth() {
  String pw = g_prefs.getString("webpass", "cyd");
  if (!s_srv.authenticate("admin", pw.c_str())) {
    s_srv.requestAuthentication();
    return false;
  }
  return true;
}

static void h_root() {
  if (!auth()) return;
  s_srv.send_P(200, "text/html", PAGE);
}

static void h_status() {
  if (!auth()) return;
  const char* ble = !ble_enabled() ? "off" : (ble_connected() ? "polaczone" : "reklamuje");
  char b[300];
  snprintf(b, sizeof b,
           "{\"ver\":\"%s\",\"build\":\"%s\",\"heap\":%u,\"up\":%lu,\"ble\":\"%s\",\"wifi\":\"%s\",\"ip\":\"%s\",\"sd\":%s}",
           FW_VERSION, FW_BUILD, (unsigned)ESP.getFreeHeap(), (unsigned long)(millis() / 1000), ble,
           wifi_state_name(), wifi_ip().c_str(), sd_ok() ? "true" : "false");
  s_srv.send(200, "application/json", b);
}

static void h_log() {
  if (!auth()) return;
  uint32_t total = g_log.seq();
  uint32_t since = (uint32_t)s_srv.arg("since").toInt();
  uint32_t first = g_log.firstValid();
  if (since < first) since = first;
  if (total > 60 && since < total - 60) since = total - 60;
  String out;
  out.reserve(1500);
  out += "#";
  out += String(total);
  out += "\n";
  char b[100];
  for (uint32_t i = since; i < total; i++) {
    if (g_log.get(i, b, sizeof b)) {
      out += b;
      out += "\n";
    }
  }
  s_srv.send(200, "text/plain; charset=utf-8", out);
}

static void h_cmd() {
  if (!auth()) return;
  String c = s_srv.arg("c");
  String r = cmd_execute(c, SRC_WEB);
  s_srv.send(200, "text/plain; charset=utf-8", r);
}

static void h_404() { s_srv.send(404, "text/plain", "404"); }

void web_start() {
  if (!s_init) {
    s_srv.on("/", HTTP_GET, h_root);
    s_srv.on("/api/status", HTTP_GET, h_status);
    s_srv.on("/api/log", HTTP_GET, h_log);
    s_srv.on("/api/cmd", HTTP_POST, h_cmd);
    s_srv.onNotFound(h_404);
    s_init = true;
  }
  if (!s_run) {
    s_srv.begin();
    s_run = true;
    os_log("WWW: panel http://%s/ (admin / haslo webpass)", wifi_ip().c_str());
  }
}

void web_stop() {
  if (s_run) {
    s_srv.stop();
    s_run = false;
  }
}

void web_loop() {
  if (s_run) s_srv.handleClient();
}

bool web_running() { return s_run; }
