#pragma once

#include <algorithm>
#include <stdio.h>
#include <string.h>
#include "config.h"

enum class Action { None, Next, Rescan };

class BootButton {
 public:
  Action update(bool down, uint32_t now) {
    if (down != raw_) {
      raw_ = down;
      changed_ = now;
    }
    if (raw_ != pressed_ && now - changed_ >= kDebounceMs) {
      pressed_ = raw_;
      if (pressed_) {
        start_ = changed_;
        fired_ = false;
      } else if (!fired_) {
        return changed_ - start_ >= kHoldMs ? Action::Rescan : Action::Next;
      }
    }
    if (pressed_ && raw_ && !fired_ && now - start_ >= kHoldMs) {
      fired_ = true;
      return Action::Rescan;
    }
    return Action::None;
  }

 private:
  bool raw_ = false, pressed_ = false, fired_ = false;
  uint32_t changed_ = 0, start_ = 0;
};

struct Device {
  uint8_t address[6];
  int rssi;
  char name[30];  // A legacy AD field has at most 29 bytes of name data.
  bool complete;

  // Parse the advertisement and the scan response separately. Prefer a complete
  // local name (0x09) to a shortened name (0x08), even across different reports.
  void readName(const uint8_t* data, size_t size) {
    while (size > 1 && !complete) {
      const size_t length = data[0];
      if (length == 0 || length >= size) break;
      const uint8_t type = data[1];
      if ((type == 0x08 || type == 0x09) && length > 1) {
        const size_t n = std::min(length - 1, sizeof(name) - 1);
        for (size_t i = 0; i < n; ++i) {
          const uint8_t c = data[2 + i];
          name[i] = c < 32 || c == 127 ? ' ' : static_cast<char>(c);
        }
        name[n] = '\0';
        complete = type == 0x09;
      }
      data += length + 1;
      size -= length + 1;
    }
  }

  // Twelve hexadecimal digits leave room for a four-character RSSI and a gap.
  void addressText(char (&out)[13]) const {
    snprintf(out, sizeof(out), "%02X%02X%02X%02X%02X%02X", address[0],
             address[1], address[2], address[3], address[4], address[5]);
  }

  void label(char (&out)[12]) const {
    size_t n = 0;
    bool readable = false;
    for (const unsigned char c : name) {
      if (!c || n == sizeof(out) - 1) break;
      if ((c & 0xc0) == 0x80) continue;
      out[n++] = c < 127 ? static_cast<char>(c) : '?';
      readable |= c > 32 && c < 127;
    }
    out[n] = '\0';
    if (!readable) memcpy(out, "No name", sizeof("No name"));
  }

  unsigned bars() const {
    return 1 + (rssi >= -85) + (rssi >= -70) + (rssi >= -55);
  }
};

struct Results {
  Device devices[kMaxDevices];
  unsigned count = 0;
  bool overflow = false;

  void clear() {
    count = 0;
    overflow = false;
  }

  void record(const uint8_t* address, int rssi, const uint8_t* data,
              size_t advLength, size_t responseLength) {
    unsigned i = 0;
    while (i < count && memcmp(devices[i].address, address, 6) != 0) ++i;
    if (i == count) {
      if (count == kMaxDevices) {
        overflow = true;
        return;
      }
      Device& device = devices[count++];
      memcpy(device.address, address, 6);
      device.rssi = rssi;
      device.name[0] = '\0';
      device.complete = false;
    }
    Device& device = devices[i];
    device.rssi = std::max(device.rssi, rssi);
    device.readName(data, advLength);
    device.readName(data + advLength, responseLength);
  }

  void sortBySignal() {
    std::sort(devices, devices + count, [](const Device& a, const Device& b) {
      if (a.rssi != b.rssi) return a.rssi > b.rssi;
      return memcmp(a.address, b.address, 6) < 0;
    });
  }

  unsigned pages() const { return (count + kRows - 1) / kRows; }
  unsigned nextPage(unsigned current) const {
    return current >= pages() ? 0 : current + 1;
  }
};
