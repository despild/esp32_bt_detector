#pragma once

#include <stdint.h>

constexpr int kOledSda = 5;
constexpr int kOledScl = 6;
constexpr int kBootPin = 9;  // active low
constexpr uint32_t kScanMs = 6000;
constexpr uint32_t kHoldMs = 1200;
constexpr uint32_t kDebounceMs = 30;
constexpr unsigned kMaxDevices = 256;
constexpr unsigned kRows = 2;
