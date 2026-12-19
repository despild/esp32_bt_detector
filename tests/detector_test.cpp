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
  results.record(a, -79, adv, sizeof(adv));
  assert(strcmp(results.devices[0].name, "Bud") == 0);
  results.record(a, -43, both, 4);
  results.record(a, -44, both + 4, 6);
  results.record(a, -63, adv, sizeof(adv));
  assert(results.count == 1 && results.devices[0].rssi == -43);
  assert(strcmp(results.devices[0].name, "Buds") == 0);
  results.record(b, -22, broken, sizeof(broken));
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
  results.record(a, -50, hangul, sizeof(hangul));
  results.devices[0].label(label);
  assert(strcmp(label, "No name") == 0);
  results.clear();
  uint8_t longest[31] = {30, 9};
  memset(longest + 2, 'X', 29);
  results.record(a, -32, longest, sizeof(longest));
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
    results.record(address, -80, data, 1);
    assert(results.pages() == i / kRows + 1);
    assert(results.nextPage(0) == 1);
    assert(results.nextPage(results.pages()) == 0);
    if (i == kRows) assert(results.nextPage(1) == 2);
  }
  assert(results.count == kMaxDevices && !results.overflow);
  const uint8_t extra[] = {9, 9, 9, 9, 9, 9};
  results.record(extra, -42, data, 1);
  assert(results.count == kMaxDevices && results.overflow);
  const uint8_t first[] = {1, 2, 3, 4, 0, 0};
  results.record(first, -41, data, 1);
  assert(results.devices[0].rssi == -41);
  results.clear();
  assert(results.count == 0 && !results.overflow && results.nextPage(0) == 0);
}

static void testChanges() {
  ScanHistory history;
  Results r{};
  const uint8_t a[] = {1, 0, 0, 0, 0, 1};
  const uint8_t b[] = {1, 0, 0, 0, 0, 2};
  const uint8_t c[] = {1, 0, 0, 0, 0, 3};
  r.record(a, -30, nullptr, 0);
  r.record(b, -72, nullptr, 0);
  history.finish(r);
  assert(!r.compared && !r.devices[0].isNew);
  r.clear();
  r.record(c, -50, nullptr, 0);  // abandoned scan
  r.clear();
  r.record(c, -48, nullptr, 0);
  r.record(a, -32, nullptr, 0);
  r.record(c, -36, nullptr, 0);
  r.sortBySignal();
  history.finish(r);
  assert(r.count == 2 && r.compared && r.added == 1 && r.missing == 1);
  assert(!r.devices[0].isNew && r.devices[1].isNew);
  r.clear();
  history.finish(r);
  assert(r.compared && r.missing == 2 && r.added == 0);
  r.clear();
  r.record(a, -20, nullptr, 0);
  history.finish(r);
  assert(r.compared && r.added == 1 && r.missing == 0 && r.devices[0].isNew);
  r.overflow = true;
  history.finish(r);
  assert(!r.compared && !r.devices[0].isNew);
  r.clear();
  history.finish(r);
  assert(!r.compared);
}

static void testAdvertisingFields() {
  Results r{};
  const uint8_t a[] = {0x23, 0x45, 0x67, 0x89, 0xab, 0xcd};
  const uint8_t meta[] = {3, 0xff, 0x8e, 0x05};
  const uint8_t earbud[] = {3, 0x19, 0x41, 0x09};
  const uint8_t malformed[] = {2, 0xff, 0, 3, 0x19, 0xc0};
  char label[12];
  r.record(a, -45, meta, sizeof(meta));
  const Device& d = r.devices[0];
  d.label(label);
  assert(strcmp(label, "Meta 058E") == 0 && d.type() == DeviceType::Unknown);
  r.record(a, -46, malformed, sizeof(malformed));
  assert(d.company == 0x058e && d.appearance == 0 && d.reports == 2);
  r.record(a, -42, earbud, sizeof(earbud));
  d.label(label);
  assert(strcmp(label, "Earbud") == 0 && d.type() == DeviceType::Earbud);
  r.clear();
  // The name is complete before the appearance field, beyond legacy byte 31.
  uint8_t extended[43] = {38, 9};
  memset(extended + 2, 'A', 37);
  const uint8_t glasses[] = {3, 0x19, 0xc0, 0x01};
  memcpy(extended + 39, glasses, sizeof(glasses));
  r.record(a, -55, extended, sizeof(extended), true);
  assert(Summary(r).counts[unsigned(DeviceType::Glasses)] == 1 && d.extended && d.company == 0xffff);
  assert(d.reports == 1 && strlen(d.name) == 29);
  d.label(label);
  assert(strcmp(label, "GLASSES") == 0);
}

static void testTypesAndClassic() {
  using T = DeviceType;
  assert(classify(0x01c0, 0) == T::Glasses);
  assert(classify(0x01ff, 0) == T::Glasses);
  assert(classify(0x0200, 0) == T::Tag);
  assert(classify(0, 0x200714) == T::Glasses);
  assert(classify(0, 0x0704) == T::Watch);
  assert(classify(0, 0x0438) == T::Monitor);
  assert(classify(0, 0x240418) == T::Headphones);
  assert(classify(0, 0x240404) == T::Headset);
  assert(classify(0x0a02, 0) == T::Monitor);
  assert(classify(0x0941, 0) == T::Earbud);
  assert(classify(0x03c2, 0) == T::Mouse);
  assert(classify(0, 0) == T::Unknown);
  const uint8_t glasses[] = {0xab, 0xcd, 0xef, 0x12, 0x34, 0x56};
  Results r{};
  r.recordClassic(glasses, 0x200714);
  assert(r.devices[0].rssi == kNoRssi);
  r.record(glasses, -31, nullptr, 0);
  assert(r.count == 1 && r.devices[0].rssi == -31 && r.devices[0].type() == T::Glasses);
  const uint16_t codes[] = {0x0941, 0x0a02, 0x0942, 0x0841, 0x0040, 0x0080, 0x00c0, 0};
  for (unsigned i = 0; i < 8; ++i) {
    const uint8_t addr[] = {1, 2, 3, 4, 5, uint8_t(i)};
    const uint8_t ad[] = {3, 0x19, uint8_t(codes[i]), uint8_t(codes[i] >> 8)};
    r.record(addr, -72, ad, sizeof(ad));
  }
  const Summary s(r);
  assert(s.classic == 1 && s.pages() == 2 && s.visibleCount == 8);
  assert(s.counts[unsigned(T::Earbud)] == 1 && s.counts[unsigned(T::Monitor)] == 1);
  assert(s.counts[unsigned(T::Unknown)] == 1 && s.counts[unsigned(T::Glasses)] == 1);
  unsigned total = 0;
  for (unsigned n : s.counts) total += n;
  assert(total == r.count);
}

int main() {
  testButton();
  testReports();
  testPagesAndCapacity();
  testChanges();
  testAdvertisingFields();
  testTypesAndClassic();
  puts("PASS: BOOT, BLE, RSSI, paging, changes, Classic, type totals and glasses");
}
