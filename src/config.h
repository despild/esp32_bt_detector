#pragma once

#include <stdint.h>

#if defined(CONFIG_IDF_TARGET_ESP32) && CONFIG_IDF_TARGET_ESP32
constexpr int kOledSda = 21;
constexpr int kOledScl = 22;
constexpr int kBootPin = 0;
constexpr int kDetectorPin = 13;  // AI-Thinker CAM, momentary switch to GND, no SD
#else
constexpr int kOledSda = 5;
constexpr int kOledScl = 6;
constexpr int kBootPin = 9;  // active low
constexpr int kDetectorPin = kBootPin;
#endif
constexpr uint8_t kNowChannel = 6;
constexpr int kNoRssi = -128;
constexpr uint32_t kClassicMs = 6400;
constexpr uint32_t kScanMs = 6000;
constexpr uint32_t kHoldMs = 1200;
constexpr uint32_t kDebounceMs = 30;
constexpr unsigned kMaxDevices = 256;
constexpr unsigned kRows = 2;
