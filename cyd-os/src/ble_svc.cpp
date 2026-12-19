#include "ble_svc.h"
#include "os_log.h"
#include <NimBLEDevice.h>

#define NUS_SERVICE "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX      "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_TX      "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

static NimBLEServer*         s_server = nullptr;
static NimBLECharacteristic* s_tx = nullptr;
static NimBLEAdvertising*    s_adv = nullptr;
static volatile int          s_clients = 0;
static volatile uint16_t     s_handle = 0;
static bool                  s_enabled = true;
static QueueHandle_t         s_q = nullptr;
static char                  s_name[24] = "CYD-OS";

static void push_cmd(const std::string& raw) {
  std::string s = raw;
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
  size_t b = 0;
  while (b < s.size() && (s[b] == ' ' || s[b] == '\t')) b++;
  s = s.substr(b);
  if (s.empty() || s.size() > 200) return;
  char* p = strdup(s.c_str());
  if (!p) return;
  if (!s_q || xQueueSend(s_q, &p, 0) != pdTRUE) free(p);
}

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* srv, ble_gap_conn_desc* desc) override {
    s_clients = s_clients + 1;
    s_handle = desc->conn_handle;
    os_log("BLE: klient polaczony");
  }
  void onDisconnect(NimBLEServer* srv) override {
    if (s_clients > 0) s_clients = s_clients - 1;
    os_log("BLE: klient rozlaczony");
    if (s_enabled) NimBLEDevice::startAdvertising();
  }
};

class RxCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue();
    std::string cur;
    for (char ch : v) {
      if (ch == '\n' || ch == '\r') {
        push_cmd(cur);
        cur.clear();
      } else {
        cur += ch;
      }
    }
    push_cmd(cur);
  }
};

void ble_begin(const char* name) {
  strlcpy(s_name, name, sizeof s_name);
  s_q = xQueueCreate(8, sizeof(char*));
  NimBLEDevice::init(s_name);
  NimBLEDevice::setPower(ESP_PWR_LVL_P3);
  NimBLEDevice::setMTU(247);

  s_server = NimBLEDevice::createServer();
  s_server->setCallbacks(new ServerCb());

  NimBLEService* svc = s_server->createService(NUS_SERVICE);
  s_tx = svc->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* rx =
      svc->createCharacteristic(NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new RxCb());
  svc->start();

  s_adv = NimBLEDevice::getAdvertising();
  s_adv->addServiceUUID(NUS_SERVICE);
  s_adv->setScanResponse(true);
  s_adv->start();
  s_enabled = true;
  os_log("BLE: reklamuje jako '%s' (Nordic UART)", s_name);
}

void ble_set_enabled(bool on) {
  if (!s_adv) return;
  s_enabled = on;
  if (on) {
    s_adv->start();
    os_log("BLE: wlaczone");
  } else {
    s_adv->stop();
    if (s_clients > 0 && s_server) s_server->disconnect(s_handle);
    os_log("BLE: wylaczone");
  }
}

bool ble_enabled() { return s_enabled; }
bool ble_connected() { return s_clients > 0; }
const char* ble_name() { return s_name; }

bool ble_pop_command(String& out) {
  char* p = nullptr;
  if (s_q && xQueueReceive(s_q, &p, 0) == pdTRUE && p) {
    out = p;
    free(p);
    return true;
  }
  return false;
}

void ble_notify_text(const String& s) {
  if (!s_tx || s_clients <= 0) return;
  const size_t CH = 20;  // bezpieczny rozmiar dla ATT_MTU 23
  size_t n = s.length();
  for (size_t i = 0; i < n; i += CH) {
    size_t l = n - i;
    if (l > CH) l = CH;
    s_tx->setValue((const uint8_t*)(s.c_str() + i), l);
    s_tx->notify();
    delay(15);
  }
}
