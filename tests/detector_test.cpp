#include <assert.h>
#include "../src/detector.h"

static void testButton() {
  BootButton button;
  assert(button.update(true, 0) == Action::None);
  assert(button.update(false, 8) == Action::None);
  assert(button.update(false, 80) == Action::None);
  assert(button.update(true, 100) == Action::None);
  assert(button.update(true, 145) == Action::None);
  assert(button.update(false, 160) == Action::None);
  assert(button.update(false, 200) == Action::Next);
  assert(button.update(false, 250) == Action::None);

  assert(button.update(true, 500) == Action::None);
  assert(button.update(true, 500 + kHoldMs - 1) == Action::None);
  assert(button.update(true, 500 + kHoldMs) == Action::Rescan);
  assert(button.update(true, 5000) == Action::None);
  assert(button.update(false, 5010) == Action::None);
  assert(button.update(false, 5100) == Action::None);

  // Releasing just before the threshold still counts as a tap after debounce.
  button.update(true, 6000);
  button.update(true, 6100);
  button.update(false, 6000 + kHoldMs - 1);
  assert(button.update(false, 6000 + kHoldMs + 50) == Action::Next);
  // A delayed loop can sample release before seeing the long-press threshold.
  button.update(true, 8000);
  button.update(true, 8100);
  button.update(false, 8000 + kHoldMs + 1);
  assert(button.update(false, 8000 + kHoldMs + 40) == Action::Rescan);
  button.update(true, UINT32_MAX - 100);
  button.update(true, UINT32_MAX - 60);
  assert(button.update(true, kHoldMs - 101) == Action::Rescan);
}

static void testReports() {
  Results results{};
  const uint8_t a[] = {0x1a, 0, 3, 4, 5, 0xf0};
  const uint8_t b[] = {0x1b, 0, 3, 4, 5, 0xf0};
  const uint8_t adv[] = {2, 1, 6, 4, 8, 'B', 'u', 'd'};
  const uint8_t both[] = {2, 1, 6, 0, 5, 9, 'B', 'u', 'd', 's'};
  const uint8_t broken[] = {7, 9, 'x'};
  results.record(a, -79, adv, sizeof(adv), 0);
  assert(strcmp(results.devices[0].name, "Bud") == 0);
  results.record(a, -43, both, 4, 6);
  results.record(a, -63, adv, sizeof(adv), 0);
  assert(results.count == 1 && results.devices[0].rssi == -43);
  assert(strcmp(results.devices[0].name, "Buds") == 0);
  results.record(b, -22, broken, sizeof(broken), 0);
  results.sortBySignal();
  assert(results.count == 2 && results.devices[0].rssi == -22);
  char label[12], address[13];
  results.devices[0].label(label);
  assert(strcmp(label, "No name") == 0);
  results.devices[0].addressText(address);
  assert(strcmp(address, "1B00030405F0") == 0);
  results.devices[1].label(label);
  assert(strcmp(label, "Buds") == 0);
  results.devices[1].addressText(address);
  assert(strcmp(address, "1A00030405F0") == 0);
  assert(results.devices[1].rssi == -43 && results.devices[1].bars() == 4);
  results.clear();
  const uint8_t hangul[] = {4, 9, 0xea, 0xb0, 0x80};
  results.record(a, -50, hangul, sizeof(hangul), 0);
  results.devices[0].label(label);
  assert(strcmp(label, "No name") == 0);
  results.clear();
  uint8_t longest[31] = {30, 9};
  memset(longest + 2, 'X', 29);
  results.record(a, -32, longest, sizeof(longest), 0);
  results.devices[0].label(label);
  assert(strlen(results.devices[0].name) == 29 && strlen(label) == 11);
  Device& d = results.devices[0];
  for (int signal = -110; signal < 0; ++signal) {
    d.rssi = signal;
    assert(d.bars() == (signal < -85 ? 1u : signal < -70 ? 2u : signal < -55 ? 3u : 4u));
  }
}

static void testPagesAndCapacity() {
  Results results{};
  assert(results.pages() == 0 && results.nextPage(0) == 0);
  const uint8_t data[] = {0};
  for (unsigned i = 0; i < kMaxDevices; ++i) {
    const uint8_t address[] = {1, 2, 3, 4, uint8_t(i >> 8), uint8_t(i)};
    results.record(address, -80, data, 1, 0);
    assert(results.pages() == i / kRows + 1);
    assert(results.nextPage(0) == 1);
    assert(results.nextPage(results.pages()) == 0);
    if (i == kRows) assert(results.nextPage(1) == 2);
  }
  assert(results.count == kMaxDevices && !results.overflow);
  const uint8_t extra[] = {9, 9, 9, 9, 9, 9};
  results.record(extra, -42, data, 1, 0);
  assert(results.count == kMaxDevices && results.overflow);
  const uint8_t first[] = {1, 2, 3, 4, 0, 0};
  results.record(first, -41, data, 1, 0);
  assert(results.devices[0].rssi == -41);
  results.clear();
  assert(results.count == 0 && !results.overflow && results.nextPage(0) == 0);
}

int main() {
  testButton();
  testReports();
  testPagesAndCapacity();
  puts("PASS: BOOT, BLE reports, labels, RSSI, paging, capacity and reset");
}
