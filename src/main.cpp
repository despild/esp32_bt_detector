#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>
#include "scanner.h"

namespace {
using scanner::State;
U8G2_SSD1306_72X40_ER_F_SW_I2C oled(U8G2_R0, kOledScl, kOledSda, U8X8_PIN_NONE);
BootButton button;
bool displayReady;
unsigned page;
uint32_t lastProbe;

bool initDisplay() {
  lastProbe = millis();
  if (!Wire.begin(kOledSda, kOledScl)) return false;
  Wire.setTimeOut(50);
  uint8_t address = 0;
  for (uint8_t candidate = 0x3c; candidate <= 0x3d; ++candidate) {
    Wire.beginTransmission(candidate);
    if (Wire.endTransmission() == 0) {
      address = candidate;
      break;
    }
  }
  // Release the bus before U8g2 software I²C takes over on the HW-675.
  Wire.end();
  if (!address) return false;
  oled.setI2CAddress(address << 1);
  oled.setBusClock(100000);
  oled.begin();
  oled.setContrast(95);
  return true;
}

void center(int y, const char* text) {
  oled.drawStr((72 - oled.getStrWidth(text)) / 2, y, text);
}

void drawList(const Results& results) {
  char line[20];
  snprintf(line, sizeof(line), "BLE %u/%u", page, results.pages());
  oled.setFont(u8g2_font_5x7_tr);
  oled.drawStr(0, 6, line);
  oled.drawStr(57, 6, "dBm");
  oled.drawHLine(0, 7, 72);
  const unsigned first = (page - 1) * kRows;
  for (unsigned row = 0; row < kRows && first + row < results.count; ++row) {
    const Device& device = results.devices[first + row];
    char label[12], address[13];
    device.label(label);
    device.addressText(address);
    const int y = 15 + 16 * row;
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(0, y, label);
    for (unsigned bar = 0; bar < 4; ++bar) {
      const int height = bar < device.bars() ? 2 + bar : 1;
      oled.drawBox(58 + 4 * bar, y - height, 2, height);
    }
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(0, y + 7, address);
    snprintf(line, sizeof(line), "%d", device.rssi);
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(72 - oled.getStrWidth(line), y + 7, line);
  }
}

void printList() {
  if (scanner::state() != State::ResultsReady) return;
  const Results& r = scanner::results();
  for (unsigned i = 0; i < r.count; ++i) {
    const Device& d = r.devices[i];
    char address[13];
    d.addressText(address);
    Serial.printf("%s %d dBm\n", address, d.rssi);
  }
  Serial.println("END");
}

// Render the actual 72x40 SSD1306 page buffer for serial diagnostics.
void printScreen() {
  if (!displayReady) return;
  const uint8_t* pixels = oled.getBufferPtr();
  for (unsigned y = 0; y < 40; ++y) {
    char line[73] = {};
    for (unsigned x = 0; x < 72; ++x) {
      line[x] = pixels[72 * (y / 8) + x] & (1 << (y % 8)) ? '#' : '.';
    }
    Serial.println(line);
  }
}

void render() {
  const Results& results = scanner::results();
  const State state = scanner::state();
  oled.clearBuffer();
  oled.setFont(u8g2_font_5x7_tr);
  if (state == State::Error) {
    center(15, "BLE ERROR");
    center(31, "HOLD: RETRY");
  } else if (state == State::ResultsReady && page) {
    drawList(results);
  } else {
    const bool ready = state == State::ResultsReady;
    center(6, ready ? "BLE DEVICES" : "SCANNING");
    char total[12];
    snprintf(total, sizeof(total), "%u%s", results.count, results.overflow ? "+" : "");
    oled.setFont(u8g2_font_helvB18_tn);
    center(29, total);
    if (ready) {
      oled.setFont(u8g2_font_4x6_tr);
      center(39, results.count ? "TAP: LIST" : "HOLD: RESCAN");
    } else {
      const uint32_t ms = state == State::Stopping ? kScanMs :
                          state == State::Scanning ? scanner::elapsed() : 0;
      oled.drawFrame(1, 34, 70, 6);
      oled.drawBox(3, 36, 66 * std::min(ms, kScanMs) / kScanMs, 2);
    }
  }
  oled.sendBuffer();
}

void printStatus() {
  const Results& r = scanner::results();
  const State state = scanner::state();
  const char* status = state == State::ResultsReady ? "ready" :
                       state == State::Error ? "error" : "scanning";
  Serial.printf("BLE state=%s count=%u%s page=%u/%u oled=%s\n", status, r.count,
                r.overflow ? "+" : "", page, r.pages(), displayReady ? "OK" : "MISSING");
}
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(kBootPin, INPUT_PULLUP);
  delay(200);
  displayReady = initDisplay();
  if (displayReady) render();
  scanner::begin();
}

void loop() {
  static State previous = State::Starting;
  static uint32_t lastFrame = 0;
  scanner::poll();
  const uint32_t now = millis();
  Action action = button.update(digitalRead(kBootPin) == LOW, now);
  if (Serial.available()) {
    const int command = Serial.read();
    if (command == '?') printStatus();
    if (command == 'l') printList();
    if (command == 'v') printScreen();
    if (command == 'n') action = Action::Next;
    if (command == 'r') action = Action::Rescan;
  }
  bool refresh = false;
  if (action == Action::Rescan) {
    page = 0;
    scanner::rescan();
    refresh = true;
  } else if (action == Action::Next && scanner::state() == State::ResultsReady) {
    page = scanner::results().nextPage(page);
    refresh = true;
  }
  if (!displayReady && now - lastProbe >= 3000) {
    displayReady = initDisplay();
    refresh = true;
  }
  const State state = scanner::state();
  if (state != previous || refresh) printStatus();
  if (displayReady && (refresh || state != previous ||
                       (state == State::Scanning && now - lastFrame >= 150))) {
    render();
    lastFrame = now;
  }
  previous = state;
  delay(2);
}
