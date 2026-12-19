#include <assert.h>
#include "../src/transfer.h"

using namespace transfer;

static Results sample(unsigned count) {
  Results data{};
  for (unsigned i = 0; i < count; ++i) {
    const uint8_t addr[6] = {1, 2, 3, 4, 5, uint8_t(i)};
    Device* d = data.upsert(addr, i ? -45 : kNoRssi);
    assert(d);
    d->classic = i % 2 == 0;
    d->extended = !d->classic;
    d->cod = d->classic ? 0x0714 : 0;
    d->appearance = i == 1 ? 0x01c0 : 0;
    d->company = 123;
    d->isNew = i == 0;
    snprintf(d->name, sizeof(d->name), "Device %u", i);
  }
  data.compared = true;
  data.added = count ? 1 : 0;
  data.missing = 2;
  return data;
}

static void roundTrip(unsigned count) {
  const Results data = sample(count);
  Receiver rx;
  Reply r;
  uint32_t seq = 0;
  do {
    const Query q = rx.query(++seq, 0);
    assert(q.offset == rx.progress);
    encode(r, q, 37, State::ResultsReady, 70000, data);
    assert(length(r) <= 250);
    assert(!rx.accept(r, length(r) - 1, seq));
    assert(!rx.accept(r, length(r) + 1, seq));
    const Query retry = rx.query(++seq, 0);
    assert(retry.offset == q.offset);
    assert(!rx.accept(r, length(r), seq));
    encode(r, retry, 37, State::ResultsReady, 70000, data);
    assert(rx.accept(r, length(r), seq));
    assert(rx.elapsed == 65535);
    if (rx.progress < count) {
      assert(rx.state == State::Receiving && !rx.results.count && !rx.revision);
      assert(!rx.accept(r, length(r), seq));
    }
  } while (rx.state != State::ResultsReady);
  assert(rx.results.count == count && rx.revision == 1);
  assert(rx.results.added == data.added && rx.results.missing == 2 && rx.results.compared);
  for (unsigned i = 0; i < count; ++i) {
    const Device& a = data.devices[i];
    const Device& b = rx.results.devices[i];
    assert(!memcmp(a.address, b.address, 6) && !strcmp(a.name, b.name));
    assert(a.rssi == b.rssi && a.reports == b.reports && a.company == b.company);
    assert(a.isNew == b.isNew && a.classic == b.classic && a.extended == b.extended);
    assert(a.cod == b.cod && a.appearance == b.appearance && a.type() == b.type());
  }
  encode(r, rx.query(++seq, 0), 37, State::ResultsReady, 0, data);
  assert(length(r) == header && r.offset == count);
  assert(rx.accept(r, header, seq) && rx.revision == 1);
}

int main() {
  for (unsigned count : {0u, 1u, batch, batch + 1, kMaxDevices}) roundTrip(count);
  Commands commands;
  assert(!commands.take(0) && commands.take(91) && !commands.take(91));
  assert(!commands.take(0) && !commands.take(91) && commands.take(92));
  Results data = sample(10);
  Receiver rx;
  Reply r;
  encode(r, rx.query(1, 0), 101, State::Scanning, 321, data);
  assert(length(r) == header && rx.accept(r, header, 1));
  assert(rx.state == State::Scanning && rx.progress == 10 && !rx.results.count);
  encode(r, rx.query(2, 0), 101, State::ResultsReady, 0, data);
  r.signature = 0;
  assert(!rx.accept(r, length(r), 2));
  r.signature = magic;
  r.total = kMaxDevices + 1;
  assert(!rx.accept(r, length(r), 2));
  r.total = 10;
  r.offset = 2;
  assert(!rx.accept(r, length(r), 2));
  r.offset = 0;
  assert(rx.accept(r, length(r), 2));
  encode(r, rx.query(3, 0), 101, State::ResultsReady, 0, data);
  r.total = 9;
  assert(!rx.accept(r, length(r), 3));
  // The detector restarted halfway through a multi-packet transfer.
  data = sample(1);
  data.devices[0].rssi = -30;
  data.overflow = true;
  encode(r, rx.query(4, 0), 102, State::ResultsReady, 0, data);
  assert(r.offset == 0 && rx.accept(r, length(r), 4));
  assert(rx.results.count == 1 && rx.results.devices[0].rssi == -30 && rx.results.overflow);
  rx.reset();
  assert(!rx.scan && !rx.results.count && rx.state == State::Waiting);
  assert(rx.query(5, 95).command == 95 && rx.query(6, 95).offset == 0);
  puts("ESP-NOW transfer tests passed");
}
