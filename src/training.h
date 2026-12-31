#pragma once
#include "battle.h"

namespace wb {

// Only the journey persists. Battles always start at full health.
struct Journey {
    uint8_t x = 0, y = 0, facing = 0, lead = 0;
    uint8_t level[Count] = {}, xp[Count] = {}; // 0 = not caught, 1..10 = companion
    uint32_t steps = 0;
    bool firstGrass = true;
    uint8_t safeSteps = 0, grassSteps = 0;
    uint8_t circuit = 0, caches = 0; // Trainers cleared and three tuned signal boxes.
    uint8_t streak = 0, best = 0;    // Tower rematches.
    uint8_t rotation = 0;            // Encore opponent, independent of the streak cap.
};

uint8_t gainXP(Journey&, uint8_t id, uint8_t points);
uint8_t xpGoal(uint8_t level); // 0 for an empty slot or a maxed companion
uint8_t caught(const Journey&);
uint8_t maxHP(uint8_t level);

enum class WildMove : uint8_t { Strike, Guard, Burst, Catch };
enum class WildResult : uint8_t { Playing, Caught, Won, Lost };
struct Encounter {
    uint8_t id = 0, level = 0, hp = 0, playerHP = 0, charge = 0, turn = 1;
    Weather sky = Weather::Sun;
    WildResult result = WildResult::Playing;
    uint8_t earned = 0;
    bool leveled = false;
    bool guarded = false;
    char log[40] = {};
};

Encounter encounter(const Journey&, Weather region, uint32_t random);
uint8_t chance(const Journey&, const Encounter&); // Catch percent, zero if already owned
uint8_t damage(const Journey&, const Encounter&, WildMove); // attack power before clipping
bool available(const Journey&, const Encounter&, WildMove);
enum class CatchHint : uint8_t { None, Guard, Risk, SureNext, FinishStrike, FinishBurst, Run };
CatchHint catchHint(const Journey&, const Encounter&, WildMove selected);
// A rejected move has no effects. Successful captures and wins award XP once.
bool playWild(Journey&, Encounter&, WildMove, uint32_t random);

} // namespace wb
