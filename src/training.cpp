#include "training.h"
#include <cstdio>

namespace wb {
namespace {
constexpr uint8_t Cap = 10;
constexpr uint8_t Puddle = 4;

bool hasLead(const Journey& j) {
    return j.lead < Count && j.level[j.lead] && j.level[j.lead] <= Cap;
}

// The duel engine owns the move table. Turn one of a duel has exactly
// the requested weather, which stays fixed throughout a wild encounter.
uint8_t basePower(uint8_t id, Weather sky, Action move) {
    State s;
    s.team[0].id[0] = id;
    s.start = sky;
    return power(s, 0, move);
}

int counter(const Encounter& e) {
    if (e.turn % 3 == 0)
        return basePower(e.id, e.sky, Action::Burst) / 2 + 1 + (e.level - 1) / 3;
    return basePower(e.id, e.sky, Action::Strike) - 2 + (e.level - 1) / 4;
}

void reward(Journey& j, Encounter& e) {
    const uint8_t level = j.level[j.lead];
    const uint8_t points = e.result == WildResult::Caught ? 6 + 2 * e.level : 4 + e.level;
    e.earned = gainXP(j, j.lead, points);
    e.leveled = level != j.level[j.lead];
    const char* end = e.result == WildResult::Caught ? "Caught" : "Defeated";
    if (e.earned) {
        std::snprintf(e.log, sizeof e.log, "%s %s! +%d XP%s", end, species(e.id).name,
                      e.earned, e.leveled ? " Level up!" : "");
    } else {
        std::snprintf(e.log, sizeof e.log, "%s %s! Max level.", end, species(e.id).name);
    }
}
} // namespace

uint8_t gainXP(Journey& j, uint8_t id, uint8_t points) {
    if (id >= Count || !j.level[id] || j.level[id] >= Cap) return 0;
    uint8_t& level = j.level[id];
    uint8_t& xp = j.xp[id];
    uint8_t earned = 0;
    // Preserve overflow when crossing a level, but report only points that fit.
    while (level < Cap && points > 0) {
        const int need = xpGoal(level) - xp;
        if (need <= 0) break;
        const int add = points < need ? points : need;
        earned += add;
        xp += add;
        points -= add;
        if (xp == xpGoal(level)) {
            ++level;
            xp = 0;
        }
    }
    return earned;
}

uint8_t xpGoal(uint8_t level) {
    return level && level < Cap ? 5 + 3 * level : 0;
}

uint8_t caught(const Journey& j) {
    uint8_t total = 0;
    for (const uint8_t level : j.level) total += level != 0;
    return total;
}

uint8_t maxHP(uint8_t level) {
    return level && level <= Cap ? 18 + 2 * level : 0;
}

Encounter encounter(const Journey& j, Weather region, uint32_t random) {
    Encounter e;
    uint8_t pool[Count], size = 0;
    // Give a new player something catchable, then favor discoveries 3:1
    // when exactly one species remains to be found in this habitat.
    const bool favorNew = caught(j) == 1 || (j.caches & 2) || (random & 3) != 3;
    for (uint8_t id = 0; id < Count; ++id)
        if (species(id).affinity == region && (j.level[id] == 0) == favorNew) pool[size++] = id;
    if (!size) {
        for (uint8_t id = 0; id < Count; ++id)
            if (species(id).affinity == region) pool[size++] = id;
    }
    if (!size || !hasLead(j)) {
        e.result = WildResult::Lost;
        return e;
    }
    e.sky = region;
    e.charge = (j.caches & 1) ? 1 : 0;
    e.id = pool[(random >> 2) % size];
    e.level = j.level[j.lead];
    if (e.level > 1 && ((random >> 3) & 3) == 0) --e.level;
    e.hp = maxHP(e.level);
    e.playerHP = maxHP(j.level[j.lead]);
    std::snprintf(e.log, sizeof e.log, "%s", !j.level[e.id] ? "Weaken to 1/3 HP for a sure catch!" :
                  xpGoal(j.level[j.lead]) ? "Already caught. Battle for XP!" : "Already caught. Lead at max level.");
    return e;
}

uint8_t chance(const Journey& j, const Encounter& e) {
    const int full = maxHP(e.level);
    if (e.result != WildResult::Playing || e.id >= Count || j.level[e.id] ||
        !e.hp || e.hp > full || !e.playerHP || !hasLead(j)) return 0;
    if (3 * e.hp <= full) return 100;
    // A healthy creature has a 15% chance. Make every point of damage count.
    return 15 + 120 * (full - e.hp) / full;
}

uint8_t damage(const Journey& j, const Encounter& e, WildMove move) {
    if (!hasLead(j)) return 0;
    const int bonus = j.level[j.lead] / 2;
    switch (move) {
        case WildMove::Strike: return basePower(j.lead, e.sky, Action::Strike) + bonus;
        case WildMove::Burst: return basePower(j.lead, e.sky, Action::Burst) + 2 * bonus;
        default: return 0;
    }
}

bool available(const Journey& j, const Encounter& e, WildMove move) {
    if (e.result != WildResult::Playing || e.id >= Count || !hasLead(j) ||
        !e.hp || e.hp > maxHP(e.level) || !e.playerHP || e.playerHP > maxHP(j.level[j.lead]) ||
        e.sky > Weather::Gale || e.charge > 2 || !e.turn || e.turn == 255) return false;
    switch (move) {
        case WildMove::Strike: return true;
        case WildMove::Guard: return !e.guarded;
        case WildMove::Burst: return e.charge == 2;
        case WildMove::Catch: return chance(j, e) != 0;
    }
    return false;
}

CatchHint catchHint(const Journey& j, const Encounter& e, WildMove selected) {
    const int odds = chance(j, e);
    if (odds == 100 || !available(j, e, WildMove::Strike)) return CatchHint::None;
    // Even a disabled move can prompt a Strike. Check the reply before
    // suggesting any attack or telling the player to wait another turn.
    const int reply = counter(e);
    if (reply >= e.playerHP) {
        if (!odds) {
            // An owned foe can't be caught. A finishing hit skips its reply.
            const bool strikeWins = damage(j, e, WildMove::Strike) >= e.hp;
            const bool burstWins = available(j, e, WildMove::Burst) && damage(j, e, WildMove::Burst) >= e.hp;
            if (burstWins && (!strikeWins || selected == WildMove::Burst)) return CatchHint::FinishBurst;
            if (strikeWins) return CatchHint::FinishStrike;
            return available(j, e, WildMove::Guard) ? CatchHint::Guard : CatchHint::Run;
        }
        if (selected != WildMove::Catch && available(j, e, WildMove::Guard))
            return CatchHint::Guard;
        return CatchHint::Risk;
    }
    if (!odds || !available(j, e, selected)) return CatchHint::None;
    const int hit = damage(j, e, selected);
    if (!hit || hit >= e.hp) return CatchHint::None;
    Encounter next = e;
    next.hp -= hit;
    next.playerHP -= reply;
    ++next.turn;
    return available(j, next, WildMove::Catch) && chance(j, next) == 100
        ? CatchHint::SureNext : CatchHint::None;
}

bool playWild(Journey& j, Encounter& e, WildMove move, uint32_t random) {
    if (!available(j, e, move)) return false;
    if (move == WildMove::Catch && random % 100 < chance(j, e)) {
        j.level[e.id] = e.level;
        j.xp[e.id] = 0;
        e.result = WildResult::Caught;
        reward(j, e);
        return true;
    }

    e.guarded = move == WildMove::Guard;
    if (move == WildMove::Burst) e.charge = 0;
    const bool gain = (move == WildMove::Strike || (e.guarded && j.lead == Puddle)) && e.charge < 2;
    if (gain) ++e.charge;
    const int hit = damage(j, e, move);
    if (hit >= e.hp) {
        e.hp = 0;
        e.result = WildResult::Won;
        reward(j, e);
        return true;
    }
    e.hp -= hit;
    const int reply = counter(e);
    if (e.guarded) {
        std::snprintf(e.log, sizeof e.log, "Guard blocked %d!%s", reply, gain ? " +1 charge" : "");
    } else if (reply >= e.playerHP) {
        e.playerHP = 0;
        e.result = WildResult::Lost;
        std::snprintf(e.log, sizeof e.log, "%s fainted. Rest up!", species(j.lead).name);
        return true;
    } else {
        e.playerHP -= reply;
        if (move == WildMove::Catch)
            std::snprintf(e.log, sizeof e.log, "It broke free! Took %d damage.", reply);
        else
            std::snprintf(e.log, sizeof e.log, "Dealt %d. Took %d damage.", hit, reply);
    }
    ++e.turn;
    return true;
}
} // namespace wb
