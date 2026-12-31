#pragma once
#include "battle.h"

namespace wb {
// Browser and room referee exchange the same fields as stateHash, in
// host/guest order. Never send the compiler's in-memory struct layout.
constexpr int SnapshotBytes = 17;

inline void writeSnapshot(const State& s, uint8_t* bytes) {
    *bytes++ = s.turn;
    *bytes++ = uint8_t(s.start);
    *bytes++ = uint8_t(s.result);
    for (const auto& t : s.team) {
        *bytes++ = t.id[0];
        *bytes++ = t.id[1];
        *bytes++ = t.hp[0];
        *bytes++ = t.hp[1];
        *bytes++ = t.active;
        *bytes++ = t.charge;
        *bytes++ = t.guarded;
    }
}

inline bool readSnapshot(State& s, const uint8_t* bytes) {
    s.turn = *bytes++;
    s.start = Weather(*bytes++);
    s.result = Result(*bytes++);
    if (s.start > Weather::Gale || s.result > Result::Draw ||
        s.turn < 1 || s.turn > Limit + 1) return false;
    for (auto& t : s.team) {
        if (!valid({bytes[0], bytes[1]}) || bytes[2] > 20 || bytes[3] > 20 ||
            bytes[4] > 1 || bytes[5] > 2 || bytes[6] > 1) return false;
        t = {{bytes[0], bytes[1]}, {bytes[2], bytes[3]}, bytes[4], bytes[5], bytes[6] != 0};
        bytes += 7;
    }
    // Strike is always legal in an active match. Reuse the rules' checks
    // for live leads and turn limits before offering any client input.
    return s.result != Result::Playing ||
           (legal(s, 0, Action::Strike) && legal(s, 1, Action::Strike));
}
} // namespace wb
