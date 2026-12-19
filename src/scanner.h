#pragma once

#include "detector.h"

namespace scanner {
enum class State : uint8_t { Starting, Scanning, Stopping, Classic, ResultsReady, Error,
                             Waiting, Receiving };

void begin();
void poll();
void rescan();
State state();
uint32_t elapsed();
const Results& results();
#ifdef BTD_DISPLAY
const char* source();
void printLink();
uint32_t revision();
unsigned progress();
#endif
}  // namespace scanner
