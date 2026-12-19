#pragma once

#include "detector.h"

namespace scanner {
enum class State { Starting, Scanning, Stopping, Classic, ResultsReady, Error };

void begin();
void poll();
void rescan();
State state();
uint32_t elapsed();
const Results& results();
}  // namespace scanner
