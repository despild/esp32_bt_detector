#pragma once

#include <stddef.h>
#include "scanner.h"

// Both boards use ESP-NOW v1, little endian. Do not send Device's compiler-
// dependent bool sizes, alignment or padding over the radio.
namespace transfer {
using scanner::State;
constexpr uint32_t magic = 0x01445442;  // BTD, protocol 1
constexpr unsigned batch = 4;
constexpr uint8_t overflow = 1, compared = 2;
constexpr uint8_t classic = 1, extended = 2, fresh = 4;

#pragma pack(push, 1)
struct Query {
  uint32_t signature, sequence, command, scan;
  uint16_t offset;
};
struct Row {
  uint8_t address[6];
  int8_t rssi;
  uint8_t flags;
  uint16_t company, appearance, reports;
  uint32_t cod;
  char name[30];
};
struct Reply {
  uint32_t signature, sequence, scan;
  uint16_t offset, total, added, missing, elapsed;
  uint8_t flags;
  State state;
  Row rows[batch];
};
#pragma pack(pop)
constexpr size_t header = offsetof(Reply, rows);
static_assert(sizeof(Reply) <= 250 && sizeof(Query) == 18, "Unexpected ESP-NOW layout");
static_assert(kMaxDevices <= UINT16_MAX, "Scan counts must fit in the wire format");

inline unsigned rowsIn(const Reply& reply) {
  if (reply.state != State::ResultsReady || reply.offset >= reply.total) return 0;
  return std::min<unsigned>(batch, reply.total - reply.offset);
}
inline size_t length(const Reply& reply) { return header + rowsIn(reply) * sizeof(Row); }

inline void encode(Reply& out, const Query& q, uint32_t scan, State state,
                   uint32_t elapsed, const Results& r) {
  out = {};
  out.signature = magic;
  out.sequence = q.sequence;
  out.scan = scan;
  out.state = state;
  out.elapsed = uint16_t(std::min<uint32_t>(elapsed, 65535));
  out.total = uint16_t(r.count);
  if (state != State::ResultsReady) return;
  out.flags = (r.overflow ? overflow : 0) | (r.compared ? compared : 0);
  out.added = uint16_t(r.added);
  out.missing = uint16_t(r.missing);
  // A changed scan ID always restarts at row zero, including after a reboot.
  if (q.scan == scan && q.offset <= r.count) out.offset = q.offset;
  for (unsigned i = 0; i < rowsIn(out); ++i) {
    const Device& d = r.devices[out.offset + i];
    Row& w = out.rows[i];
    memcpy(w.address, d.address, 6);
    w.rssi = int8_t(d.rssi);
    w.flags = (d.classic ? classic : 0) | (d.extended ? extended : 0) | (d.isNew ? fresh : 0);
    w.company = d.company;
    w.appearance = d.appearance;
    w.reports = d.reports;
    w.cod = d.cod;
    memcpy(w.name, d.name, sizeof(w.name));
  }
}

struct Commands {
  uint32_t last = 0;
  bool take(uint32_t id) {
    if (!id || id == last) return false;
    last = id;
    return true;
  }
};

class Receiver {
 public:
  Results results{};
  State state = State::Waiting;
  uint32_t scan = 0;
  uint32_t revision = 0;
  uint16_t elapsed = 0;
  unsigned progress = 0;

  void reset() {
    scan = progress = next_ = 0;
    state = State::Waiting;
    results.clear();
  }
  Query query(uint32_t sequence, uint32_t command) const {
    return {magic, sequence, command, scan, next_};
  }
  bool accept(const Reply& r, size_t size, uint32_t expected) {
    if (size < header || r.signature != magic || r.sequence != expected || !r.scan ||
        r.state > State::Error || r.total > kMaxDevices || r.offset > r.total ||
        r.added > r.total || r.missing > kMaxDevices || size != length(r)) return false;
    const bool changed = scan != r.scan;
    if (r.offset != (changed ? 0 : next_)) return false;
    if (!changed && next_ && (r.total != total_ || r.state != State::ResultsReady))
      return false;
    if (changed) reset();
    scan = r.scan;
    elapsed = r.elapsed;
    total_ = r.total;
    if (r.state != State::ResultsReady) {
      state = r.state;
      progress = r.total;
      return true;
    }
    if (state == State::ResultsReady) return true;  // metadata-only heartbeat
    for (unsigned i = 0; i < rowsIn(r); ++i) {
      const Row& w = r.rows[i];
      Device& d = results.devices[next_++];
      d = {};
      memcpy(d.address, w.address, 6);
      d.rssi = w.rssi;
      d.classic = w.flags & classic;
      d.extended = w.flags & extended;
      d.isNew = w.flags & fresh;
      d.company = w.company;
      d.appearance = w.appearance;
      d.reports = w.reports;
      d.cod = w.cod;
      memcpy(d.name, w.name, sizeof(d.name) - 1);
    }
    progress = next_;
    state = State::Receiving;
    if (next_ == total_) {
      // Only publish the snapshot once every row has arrived.
      results.count = total_;
      results.overflow = r.flags & overflow;
      results.compared = r.flags & compared;
      results.added = r.added;
      results.missing = r.missing;
      state = State::ResultsReady;
      ++revision;
    }
    return true;
  }
 private:
  uint16_t next_ = 0, total_ = 0;
};
}  // namespace transfer
