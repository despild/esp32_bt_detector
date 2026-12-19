#pragma once

#include <stdint.h>

// Bluetooth SIG Assigned Numbers, Appearance (2.6) and Class of Device (2.8).
// Keep categories exclusive so the summary always adds up to the total.
enum class DeviceType : uint8_t {
  Glasses, Earbud, Monitor, Headset, Headphones, Speaker, TV, Display,
  Phone, Computer, Watch, Keyboard, Mouse, Controller, Camera, Audio,
  Sensor, Tag, Remote, Unknown, Count
};

struct TypeLabel { const char* code; const char* title; };
inline TypeLabel typeLabel(DeviceType type) {
  static const TypeLabel labels[] = {
    {"GLS", "GLASSES"}, {"BUD", "Earbud"}, {"MON", "Monitor"},
    {"HST", "Headset"}, {"HP", "Headphones"}, {"SPK", "Speaker"},
    {"TV", "TV"}, {"DSP", "Display"}, {"PHN", "Phone"}, {"PC", "Computer"},
    {"WCH", "Watch"}, {"KEY", "Keyboard"}, {"MSE", "Mouse"},
    {"PAD", "Gamepad"}, {"CAM", "Camera"}, {"AUD", "Audio"},
    {"SNS", "Sensor"}, {"TAG", "Tag"}, {"REM", "Remote"}, {"UNK", "Unknown"}
  };
  static_assert(sizeof(labels) / sizeof(labels[0]) == unsigned(DeviceType::Count),
                "Every device type must have a display label");
  return labels[unsigned(type)];
}

inline DeviceType classify(uint16_t appearance, uint32_t cod) {
  using T = DeviceType;
  const unsigned major = (cod >> 8) & 31;
  const unsigned minor = (cod >> 2) & 63;
  if ((appearance >> 6) == 7 || (major == 7 && minor == 5)) return T::Glasses;
  switch (appearance) {
    case 0x0941: return T::Earbud;
    case 0x0942: return T::Headset;
    case 0x0943: return T::Headphones;
    case 0x0841: return T::Speaker;
    case 0x0a01: return T::TV;
    case 0x0a02: return T::Monitor;
    case 0x03c1: return T::Keyboard;
    case 0x03c2: return T::Mouse;
    case 0x03c3: case 0x03c4: return T::Controller;
  }
  switch (major) {
    case 1: return T::Computer;
    case 2: return T::Phone;
    case 4:
      switch (minor) {
        case 1: case 2: return T::Headset;
        case 5: return T::Speaker;
        case 6: return T::Headphones;
        case 7: case 8: case 10: return T::Audio;
        case 12: case 13: return T::Camera;
        case 14: return T::Monitor;
        case 15: return T::Display;
      }
      break;
    case 5:
      if ((minor >> 4) == 1) return T::Keyboard;
      if ((minor >> 4) == 2) return T::Mouse;
      if (minor == 1 || minor == 2) return T::Controller;
      if (minor == 3) return T::Remote;
      break;
    case 7: if (minor == 1) return T::Watch; break;
  }
  switch (appearance >> 6) {
    case 1: return T::Phone;
    case 2: return T::Computer;
    case 3: return T::Watch;
    case 5: case 0x28: return T::Display;
    case 6: return T::Remote;
    case 8: return T::Tag;
    case 0x15: return T::Sensor;
    case 0x21: case 0x22: case 0x25: return T::Audio;
    default: return T::Unknown;
  }
}
