#pragma once

#include <algorithm>
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "device_type.h"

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
  char name[30];
  bool complete;
  bool isNew;
  bool extended;
  uint16_t company;
  uint16_t appearance;
  uint16_t reports;
  uint32_t cod;
  bool classic;

  DeviceType type() const { return classify(appearance, cod); }

  // Parse the advertisement and the scan response separately. Prefer a complete
  // local name (0x09) to a shortened name (0x08), even across different reports.
  void readFields(const uint8_t* data, size_t size) {
    while (size > 1) {
      const size_t length = data[0];
      if (length == 0 || length >= size) break;
      const uint8_t type = data[1];
      if (type == 0xff && length >= 3) {
        company = data[2] | (uint16_t(data[3]) << 8);
      } else if (type == 0x19 && length == 3) {
        appearance = data[2] | (uint16_t(data[3]) << 8);
      } else if (!complete && (type == 0x08 || type == 0x09) && length > 1) {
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
    if (type() != DeviceType::Unknown) {
      snprintf(out, sizeof(out), "%s", typeLabel(type()).title);
      return;
    }
    size_t n = 0;
    bool readable = false;
    for (const unsigned char c : name) {
      if (!c || n == sizeof(out) - 1) break;
      if ((c & 0xc0) == 0x80) continue;
      out[n++] = c < 127 ? static_cast<char>(c) : '?';
      readable |= c > 32 && c < 127;
    }
    out[n] = '\0';
    if (!readable) {
      if (company == 0x01ab || company == 0x058e) snprintf(out, sizeof(out), "Meta %04X", company);
      else if (company == 0x03c2) snprintf(out, sizeof(out), "Snap %04X", company);
      else if (company != 0xffff) snprintf(out, sizeof(out), "ID %04X", company);
      else snprintf(out, sizeof(out), "No name");
    }
  }

  unsigned bars() const {
    return 1 + (rssi >= -85) + (rssi >= -70) + (rssi >= -55);
  }
};

struct Results {
  Device devices[kMaxDevices];
  unsigned count = 0;
  bool overflow = false;
  bool compared = false;
  unsigned added = 0, missing = 0;

  void clear() {
    count = 0;
    overflow = false;
    compared = false;
    added = missing = 0;
  }

  Device* upsert(const uint8_t* address, int rssi) {
    unsigned i = 0;
    while (i < count && memcmp(devices[i].address, address, 6) != 0) ++i;
    if (i == count) {
      if (count == kMaxDevices) {
        overflow = true;
        return nullptr;
      }
      Device& device = devices[count++];
      device = {};
      device.company = 0xffff;
      memcpy(device.address, address, 6);
      device.rssi = rssi;
    }
    Device& device = devices[i];
    device.rssi = std::max(device.rssi, rssi);
    ++device.reports;
    return &device;
  }

  void record(const uint8_t* address, int rssi, const uint8_t* data,
              size_t length, bool extended = false) {
    Device* device = upsert(address, rssi);
    if (!device) return;
    device->extended |= extended;
    device->readFields(data, length);
  }

  void recordClassic(const uint8_t* address, uint32_t cod, int rssi = kNoRssi,
                     const uint8_t* data = nullptr, size_t length = 0) {
    Device* device = upsert(address, rssi);
    if (!device) return;
    device->classic = true;
    if (cod) device->cod = cod;
    device->readFields(data, length);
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

struct Summary {
  unsigned counts[unsigned(DeviceType::Count)] = {};
  DeviceType visible[unsigned(DeviceType::Count)] = {};
  unsigned visibleCount = 0;
  unsigned classic = 0;
  static constexpr unsigned perPage = 6;

  explicit Summary(const Results& results) {
    for (unsigned i = 0; i < results.count; ++i) {
      const Device& device = results.devices[i];
      ++counts[unsigned(device.type())];
      classic += device.classic;
    }
    for (unsigned i = 1; i < unsigned(DeviceType::Count); ++i) {
      if (counts[i] || i == unsigned(DeviceType::Earbud) || i == unsigned(DeviceType::Monitor))
        visible[visibleCount++] = DeviceType(i);
    }
  }
  unsigned pages() const { return (visibleCount + perPage - 1) / perPage; }
};

// Keep only the addresses from the last completed scan. A restart during
// scanning must not replace the baseline with a partial list.
class ScanHistory {
 public:
  void finish(Results& current) {
    current.compared = valid_ && !current.overflow;
    current.added = 0;
    current.missing = current.compared ? count_ : 0;
    for (unsigned i = 0; i < current.count; ++i) {
      Device& device = current.devices[i];
      device.isNew = current.compared && !contains(device.address);
      if (device.isNew) ++current.added;
      else if (current.compared) --current.missing;
    }
    valid_ = !current.overflow;
    count_ = valid_ ? current.count : 0;
    for (unsigned i = 0; i < count_; ++i) {
      memcpy(addresses_[i], current.devices[i].address, 6);
    }
  }

 private:
  bool contains(const uint8_t* address) const {
    for (unsigned i = 0; i < count_; ++i) {
      if (memcmp(addresses_[i], address, 6) == 0) return true;
    }
    return false;
  }

  uint8_t addresses_[kMaxDevices][6];
  unsigned count_ = 0;
  bool valid_ = false;
};
