#pragma once
#include "training.h"

namespace wb::circuit {
constexpr uint8_t Stages = 9;
constexpr uint8_t MaxStreak = 99;

// Stage 0..7 recovers a signal, 8 restores the Dawn Chorus, 9 is a
// rotating challenge at the tower. Text fits a single handheld line.
struct Match {
    const char *name, *place, *intro, *tip, *victory;
    uint8_t x, y;
    Pair foe;
    Weather sky;
    uint8_t stage, streak, rotation;
};

Match next(const Journey&);
bool nearby(const Journey&, const Match&);
// Lead plus the highest-level other catch. A lone starter gets a loaner.
Pair team(const Journey&);
// An owned reserve may override the suggestion. The player is host.
State start(const Journey&, const Match&, uint8_t reserve = Count);
Action think(const Match&, const State&, uint32_t random);

struct Reward {
    uint8_t xp[2] = {};       // actual gains in lead, reserve order
    bool leveled[2] = {};
};
// Settle once after a duel. A tower defeat breaks the streak, a draw holds.
Reward finish(Journey&, const Match&, const State&);
} // namespace wb::circuit
