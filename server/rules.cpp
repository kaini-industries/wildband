// Synchronous scratch buffer for server/rules.cjs. Each call reads or
// writes one snapshot in stateHash order, independent of C++ struct layout.
#include "online.h"

namespace {
uint8_t bytes[wb::SnapshotBytes];
}

extern "C" {
uint8_t* snapshot() { return bytes; }

bool valid(uint8_t lead, uint8_t reserve) {
    return wb::valid({lead, reserve});
}

bool start(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t weather) {
    auto s = wb::startBattle({a, b}, {c, d}, wb::Weather(weather));
    if (s.result != wb::Result::Playing) return false;
    wb::writeSnapshot(s, bytes);
    return true;
}

bool legal(uint8_t side, uint8_t move) {
    wb::State s;
    return wb::readSnapshot(s, bytes) && wb::legal(s, side, wb::Action(move));
}

bool resolve(uint8_t host, uint8_t guest) {
    wb::State s;
    if (!wb::readSnapshot(s, bytes) || !wb::resolve(s, wb::Action(host), wb::Action(guest))) return false;
    wb::writeSnapshot(s, bytes);
    return true;
}
}
