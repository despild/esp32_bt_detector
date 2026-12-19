#ifndef BTD_DETECTOR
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
uint32_t summarySince;
constexpr uint32_t kSummaryMs = 3000;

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
#ifdef BTD_DISPLAY
  snprintf(line, sizeof(line), page >= 100 ? "%s%u/%u" : "%s %u/%u",
           scanner::source(), page, results.pages());
#else
  snprintf(line, sizeof(line), "BT %u/%u", page, results.pages());
#endif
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
    if (device.isNew) {
      oled.drawBox(0, y - 6, 7, 7);
      oled.setDrawColor(0);
      oled.drawHLine(1, y - 3, 5);
      oled.drawVLine(3, y - 5, 5);
      oled.setDrawColor(1);
      label[9] = '\0';
    }
    oled.drawStr(device.isNew ? 9 : 0, y, label);
    if (device.classic) oled.drawStr(61, y, "BT");
    for (unsigned bar = 0; !device.classic && bar < 4; ++bar) {
      const int height = bar < device.bars() ? 2 + bar : 1;
      oled.drawBox(58 + 4 * bar, y - height, 2, height);
    }
    oled.setFont(u8g2_font_4x6_tr);
    oled.drawStr(0, y + 7, address);
    if (device.rssi == kNoRssi) snprintf(line, sizeof(line), "--");
    else snprintf(line, sizeof(line), "%d", device.rssi);
    oled.setFont(u8g2_font_5x7_tr);
    oled.drawStr(72 - oled.getStrWidth(line), y + 7, line);
  }
}

void printList(bool details) {
  if (scanner::state() != State::ResultsReady) return;
  const Results& r = scanner::results();
  for (unsigned i = 0; i < r.count; ++i) {
    const Device& d = r.devices[i];
    if (details) {
      Serial.printf("#%u rssi=%d reports=%u ext=%u company=%04X appearance=%04X new=%u type=%s classic=%u\n",
                    i + 1, d.rssi, d.reports, unsigned(d.extended), d.company,
                    d.appearance, unsigned(d.isNew), typeLabel(d.type()).code, unsigned(d.classic));
    } else {
      char address[13];
      d.addressText(address);
      if (d.rssi == kNoRssi) Serial.printf("%s -- dBm\n", address);
      else Serial.printf("%s %d dBm\n", address, d.rssi);
    }
  }
  Serial.println("END");
}

void drawSummary(const Results& results) {
  const Summary summary(results);
  const unsigned group = ((millis() - summarySince) / kSummaryMs) % summary.pages();
  char text[24];
  oled.setFont(u8g2_font_5x7_tr);
  oled.drawBox(0, 0, 36, 8);
  oled.setDrawColor(0);
  snprintf(text, sizeof(text), results.overflow ? "ALL%u+" : "ALL%4u", results.count);
  oled.drawStr(1, 7, text);
  oled.setDrawColor(1);
  snprintf(text, sizeof(text), "GLS%4u", summary.counts[unsigned(DeviceType::Glasses)]);
  oled.drawStr(37, 7, text);
  for (unsigned cell = 0; cell < Summary::perPage; ++cell) {
    const unsigned i = group * Summary::perPage + cell;
    if (i >= summary.visibleCount) break;
    const DeviceType type = summary.visible[i];
    snprintf(text, sizeof(text), "%-3s%4u", typeLabel(type).code,
             summary.counts[unsigned(type)]);
    oled.drawStr(1 + (cell % 2) * 36, 15 + (cell / 2) * 8, text);
  }
  oled.setFont(u8g2_font_4x6_tr);
  if (results.compared) {
    snprintf(text, sizeof(text), "+%u NEW -%u MISS", results.added, results.missing);
    center(39, text);
  } else {
    center(39, results.count ? "TAP: LIST" : "HOLD: RESCAN");
  }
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
  if (state == State::Waiting) {
    center(7, "ESP-NOW");
    oled.drawDisc(36, 22, 1);
    for (unsigned radius : {5u, 9u}) {
      oled.drawCircle(36, 22, radius, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
    }
    center(37, "WAIT DETECTOR");
  } else if (state == State::Error) {
#ifdef BTD_DISPLAY
    center(15, "LINK / BT ERR");
#else
    center(15, "BT ERROR");
#endif
    center(31, "HOLD: RETRY");
  } else if (state == State::ResultsReady) {
    if (page) drawList(results);
    else drawSummary(results);
  } else {
    const bool classic = state == State::Classic;
    center(6, state == State::Receiving ? "RECEIVING" :
              classic ? "BT CLASSIC" : "BLE SCANNING");
    char total[12];
#ifdef BTD_DISPLAY
    snprintf(total, sizeof(total), "%u", scanner::progress());
#else
    snprintf(total, sizeof(total), "%u%s", results.count, results.overflow ? "+" : "");
#endif
    oled.setFont(u8g2_font_helvB18_tn);
    center(29, total);
    const uint32_t duration = classic ? kClassicMs : kScanMs;
    const uint32_t ms = state == State::Stopping ? kScanMs :
                        state == State::Starting ? 0 : scanner::elapsed();
    if (state != State::Receiving) {
      oled.drawFrame(1, 34, 70, 6);
      oled.drawBox(3, 36, 66 * std::min(ms, duration) / duration, 2);
    }
  }
  oled.sendBuffer();
}

void printStatus() {
  const Results& r = scanner::results();
  const State state = scanner::state();
  const char* status = state == State::ResultsReady ? "ready" :
                       state == State::Waiting ? "waiting" :
                       state == State::Receiving ? "receiving" :
                       state == State::Error ? "error" : "scanning";
  const Summary summary(r);
  Serial.printf("BLE state=%s count=%u%s page=%u/%u oled=%s added=%d missing=%d classic=%u glasses=%u source=%s\n",
                status, r.count, r.overflow ? "+" : "", page, r.pages(),
                displayReady ? "OK" : "MISSING", r.compared ? int(r.added) : -1,
                r.compared ? int(r.missing) : -1, summary.classic,
                summary.counts[unsigned(DeviceType::Glasses)],
#ifdef BTD_DISPLAY
                scanner::source());
#else
                "LOCAL");
#endif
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
#ifdef BTD_DISPLAY
    if (command == 'p') scanner::printLink();
#endif
    if (command == 'l' || command == 'i') printList(command == 'i');
    if (command == 'v') printScreen();
    if (command == 'n') action = Action::Next;
    if (command == 'r') action = Action::Rescan;
  }
  bool refresh = false;
#ifdef BTD_DISPLAY
  static uint32_t revision;
  if (revision != scanner::revision() || scanner::state() != State::ResultsReady) {
    page = 0;
    if (revision != scanner::revision()) refresh = true;
    revision = scanner::revision();
  }
#endif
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
  if (!page && (refresh || state != previous)) summarySince = now;
  const bool rotate = state == State::ResultsReady && !page &&
      now - lastFrame >= kSummaryMs && Summary(scanner::results()).pages() > 1;
  if (state != previous || refresh) printStatus();
  if (displayReady && (refresh || state != previous || rotate ||
                       ((state == State::Scanning || state == State::Classic ||
                         state == State::Receiving) &&
                        now - lastFrame >= 150))) {
    render();
    lastFrame = now;
  }
  previous = state;
  delay(2);
}
#endif
