#if defined(BTD_DISPLAY) || defined(BTD_DETECTOR)
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_system.h>
#include "transfer.h"
#include "pair_local.h"

namespace {
using namespace transfer;
enum class Peer : uint8_t { None, Display, Mini, Cam };
constexpr Peer self =
#if defined(BTD_DISPLAY)
    Peer::Display;
#elif CONFIG_IDF_TARGET_ESP32
    Peer::Cam;
#else
    Peer::Mini;
#endif

const uint8_t* address(Peer p) {
  return p == Peer::Display ? pairing::display : p == Peer::Cam ? pairing::cam : pairing::mini;
}

#ifdef BTD_DISPLAY
using Payload = Reply;
#else
using Payload = Query;
#endif
struct Packet {
  Peer from;
  uint16_t size;
  Payload data;
};
QueueHandle_t inbox;

// This callback runs on the Wi-Fi task. Only copy and enqueue here.
void receive(const uint8_t* mac, const uint8_t* data, int size) {
  Packet packet{};
#ifdef BTD_DISPLAY
  if (size < int(header) || size > int(sizeof(Reply))) return;
  if (memcmp(mac, pairing::cam, 6) == 0) packet.from = Peer::Cam;
  else if (memcmp(mac, pairing::mini, 6) == 0) packet.from = Peer::Mini;
  else return;
#else
  if (size != sizeof(Query) || memcmp(mac, pairing::display, 6) != 0) return;
  packet.from = Peer::Display;
#endif
  memcpy(&packet.data, data, size);
  if (packet.data.signature != magic) return;
  packet.size = size;
  xQueueSend(inbox, &packet, 0);
}

bool addPeer(Peer other) {
  esp_now_peer_info_t info{};
  memcpy(info.peer_addr, address(other), 6);
  const bool cam = self == Peer::Cam || other == Peer::Cam;
  memcpy(info.lmk, cam ? pairing::camKey : pairing::miniKey, ESP_NOW_KEY_LEN);
  info.ifidx = WIFI_IF_STA;
  info.channel = kNowChannel;
  info.encrypt = true;
  return esp_now_add_peer(&info) == ESP_OK;
}

bool beginRadio() {
  // Per-kit, locally administered addresses. No factory eFuse changes, no
  // access point and no plaintext radio discovery or result broadcasts.
  if (esp_base_mac_addr_set(address(self)) != ESP_OK) return false;
  WiFi.persistent(false);
  if (!WiFi.mode(WIFI_STA)) return false;
  // Keep the small C3 radio front ends below maximum output power.
#if CONFIG_IDF_TARGET_ESP32C3
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
#endif
#ifdef BTD_DISPLAY
  WiFi.setSleep(false);
#endif
  uint8_t actual[6];
  if (esp_wifi_get_mac(WIFI_IF_STA, actual) != ESP_OK ||
      memcmp(actual, address(self), 6) != 0 ||
      esp_wifi_set_channel(kNowChannel, WIFI_SECOND_CHAN_NONE) != ESP_OK) return false;
  inbox = xQueueCreate(6, sizeof(Packet));
  if (!inbox || esp_now_init() != ESP_OK || esp_now_set_pmk(pairing::pmk) != ESP_OK)
    return false;
  if (self == Peer::Display) {
    if (!addPeer(Peer::Mini) || !addPeer(Peer::Cam)) return false;
  } else if (!addPeer(Peer::Display)) return false;
  return esp_now_register_recv_cb(receive) == ESP_OK;
}

uint32_t nonzeroRandom() {
  const uint32_t n = esp_random();
  return n ? n : 1;
}
}  // namespace

#ifdef BTD_DISPLAY
namespace scanner {
namespace {
Receiver rx;
Peer linked = Peer::None;
Peer target = Peer::None;
uint32_t lastSeen, lastSent, sequence, command, interval;
bool radioReady;
volatile int miniTx = -1, camTx = -1;
esp_err_t sendError;
void sent(const uint8_t* mac, esp_now_send_status_t status) {
  if (memcmp(mac, pairing::mini, 6) == 0) miniTx = int(status);
  if (memcmp(mac, pairing::cam, 6) == 0) camTx = int(status);
}
}

void begin() {
  radioReady = beginRadio();
  if (radioReady) esp_now_register_send_cb(sent);
  sequence = nonzeroRandom();
  if (!radioReady) rx.state = State::Error;
}

void poll() {
  if (!radioReady) return;
  const uint32_t now = millis();
  Packet packet;
  while (xQueueReceive(inbox, &packet, 0)) {
    if (packet.from != target || !rx.accept(packet.data, packet.size, sequence)) continue;
    linked = target;
    lastSeen = now;
    command = 0;
    interval = rx.state == State::Receiving ? 35 :
               rx.state == State::ResultsReady ? 1000 : 400;
  }
  // BLE scanning and Classic inquiry can temporarily monopolize the antenna.
  const bool busy = rx.state <= State::Classic;
  const uint32_t timeout = busy ? kScanMs + kClassicMs + 5000 : 5000;
  if (linked != Peer::None && now - lastSeen >= timeout) {
    linked = Peer::None;
    rx.reset();
    command = 0;
    interval = 0;
  }
  if (now - lastSent < interval) return;
  if (linked == Peer::None) target = target == Peer::Mini ? Peer::Cam : Peer::Mini;
  else target = linked;
  const Query q = rx.query(++sequence, command);
  sendError = esp_now_send(address(target), reinterpret_cast<const uint8_t*>(&q), sizeof(q));
  lastSent = now;
  interval = 450;  // Missing response: request the same offset/command again.
}

void rescan() {
  if (!radioReady) { ESP.restart(); return; }
  rx.reset();
  command = nonzeroRandom();
  ++sequence;  // reject any in-flight pre-button reply
  interval = 0;
}
State state() { return rx.state; }
uint32_t elapsed() { return rx.elapsed + (millis() - lastSeen); }
const Results& results() { return rx.results; }
uint32_t revision() { return rx.revision; }
unsigned progress() { return rx.progress; }
const char* source() {
  return linked == Peer::Mini ? "MINI" : linked == Peer::Cam ? "CAM" : "WAIT";
}
void printLink() {
  uint8_t channel = 0;
  wifi_second_chan_t secondary;
  esp_wifi_get_channel(&channel, &secondary);
  Serial.printf("link ch=%u send=%d miniTx=%d camTx=%d revision=%lu\n",
                unsigned(channel), int(sendError), miniTx, camTx, (unsigned long)rx.revision);
}
}  // namespace scanner

#else  // Headless detector. No camera, SD card, OLED or Wire initialization.
namespace {
BootButton trigger;
Commands commands;
uint32_t scanId;
uint32_t queries, remoteScans;
bool delivered;
bool radioReady;
volatile int lastTx = -1;

void sent(const uint8_t*, esp_now_send_status_t status) {
  lastTx = int(status);
}

void newScan() {
  if (!++scanId) ++scanId;
  delivered = false;
  scanner::rescan();
}
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(kDetectorPin, INPUT_PULLUP);
  radioReady = beginRadio();
  if (radioReady) esp_now_register_send_cb(sent);
  if (!radioReady) Serial.println("ESP-NOW init failed");
  scanId = nonzeroRandom();
  scanner::begin();
}

void loop() {
  scanner::poll();
  if (trigger.update(digitalRead(kDetectorPin) == LOW, millis()) == Action::Next)
    newScan();
  Packet packet;
  while (radioReady && xQueueReceive(inbox, &packet, 0)) {
    const Query& q = packet.data;
    ++queries;
    if (commands.take(q.command)) {
      ++remoteScans;
      newScan();
    }
    // A request for the next offset acknowledges all preceding rows.
    if (q.scan == scanId && scanner::state() == State::ResultsReady &&
        q.offset == scanner::results().count) delivered = true;
    Reply reply;
    encode(reply, q, scanId, scanner::state(), scanner::elapsed(), scanner::results());
    esp_now_send(pairing::display, reinterpret_cast<const uint8_t*>(&reply), length(reply));
  }
  static State previous = State::Waiting;
  const int diagnostic = Serial.available() ? Serial.read() : -1;
  if (radioReady && diagnostic == 'p') {
    // A one-byte link check is too short to be a result or a scan command.
    const uint8_t ping = 0;
    Serial.printf("ping=%d\n", int(esp_now_send(pairing::display, &ping, 1)));
  }
  if (scanner::state() != previous || diagnostic == '?') {
    previous = scanner::state();
    uint8_t channel = 0, mac[6]{};
    wifi_second_chan_t secondary;
    esp_wifi_get_channel(&channel, &secondary);
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    Serial.printf("detector=%s radio=%s state=%u count=%u queries=%lu delivered=%u remote=%lu ch=%u addr=%u tx=%d\n",
                  self == Peer::Cam ? "CAM" : "MINI", radioReady ? "OK" : "ERROR",
                  unsigned(previous), scanner::results().count, (unsigned long)queries,
                  unsigned(delivered), (unsigned long)remoteScans, unsigned(channel),
                  unsigned(memcmp(mac, address(self), 6) == 0), lastTx);
  }
  delay(2);
}
#endif
#endif
