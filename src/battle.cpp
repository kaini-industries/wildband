#include "battle.h"

namespace wb {
namespace {

// Array order is part of the wireless ruleset. Both boards derive stats from IDs.
struct Definition {
    Species info;
    uint8_t strike, burst, boosted;
    bool chargeOnGuard;
};
constexpr Definition roster[] = {
    {{"Mistfin",  Weather::Rain, "Burst 12 in Rain"},          4, 8, 12, false},
    {{"Sunchime", Weather::Sun,  "Burst 12 in Sun"},           4, 8, 12, false},
    {{"Kitecap",  Weather::Gale, "Burst 12 in Gale"},          4, 8, 12, false},
    {{"Bramble",  Weather::Sun,  "Strike 5, Burst 6/10"},      5, 6, 10, false},
    {{"Puddle",   Weather::Rain, "Strike 3, Guard +1 charge"}, 3, 8, 12, true},
    {{"Whistle",  Weather::Gale, "Burst 6, 14 in Gale"},       4, 6, 14, false},
};
static_assert(sizeof(roster) / sizeof(roster[0]) == Count, "Missing creature");

int total(const Team& t) { return t.hp[0] + t.hp[1]; }

}  // namespace

const Species& species(uint8_t id) {
    static constexpr Species unknown{"Unknown", Weather::Sun, ""};
    return id < Count ? roster[id].info : unknown;
}

bool valid(Pair pair) {
    return pair.lead < Count && pair.reserve < Count && pair.lead != pair.reserve;
}

State startBattle(Pair host, Pair guest, Weather first) {
    State s;
    if (!valid(host) || !valid(guest) || first > Weather::Gale) {
        s.result = Result::Draw;
        return s;
    }
    s.team[0].id[0] = host.lead;
    s.team[0].id[1] = host.reserve;
    s.team[1].id[0] = guest.lead;
    s.team[1].id[1] = guest.reserve;
    s.start = first;
    return s;
}

Weather weather(const State& s) {
    const int step = (int(s.turn) - 1) / 2;
    return Weather((int(s.start) + step) % 3);
}

bool legal(const State& s, uint8_t side, Action a) {
    if (side > 1 || s.result != Result::Playing || s.turn < 1 || s.turn > Limit ||
        s.start > Weather::Gale) return false;
    const Team& t = s.team[side];
    if (!valid({t.id[0], t.id[1]}) || t.active > 1 || !t.hp[t.active] ||
        t.hp[0] > 20 || t.hp[1] > 20 || t.charge > 2) return false;
    switch (a) {
        case Action::Strike: return true;
        case Action::Guard:  return !t.guarded;
        case Action::Burst:  return t.charge == 2;
        case Action::Relay:  return t.hp[1 - t.active] != 0;
    }
    return false;
}

uint8_t power(const State& s, uint8_t side, Action a) {
    if (side > 1) return 0;
    const Team& t = s.team[side];
    if (t.active > 1 || t.id[t.active] >= Count) return 0;
    const Definition& def = roster[t.id[t.active]];
    if (a == Action::Strike) return def.strike;
    if (a == Action::Burst) return weather(s) == def.info.affinity ? def.boosted : def.burst;
    return 0;
}

bool resolve(State& s, Action host, Action guest) {
    if (!legal(s, 0, host) || !legal(s, 1, guest)) return false;
    // Both hits come from the same snapshot, even on a simultaneous knockout.
    const Action moves[] = {host, guest};
    const int hit[] = {power(s, 0, host), power(s, 1, guest)};
    for (int i = 0; i < 2; ++i) {
        Team& t = s.team[i];
        const Action a = moves[i];
        const Definition& def = roster[t.id[t.active]];
        t.guarded = a == Action::Guard;
        if (a == Action::Relay) t.active = 1 - t.active;
        if (a == Action::Burst) t.charge = 0;
        if ((a == Action::Strike || (t.guarded && def.chargeOnGuard)) && t.charge < 2)
            ++t.charge;

        const int damage = hit[1 - i] - (t.guarded ? 6 : 0);
        uint8_t& hp = t.hp[t.active];
        if (damage > 0) hp = damage >= hp ? 0 : hp - damage;
        if (!hp && t.hp[1 - t.active]) t.active = 1 - t.active;
    }
    ++s.turn;
    const int left = total(s.team[0]), right = total(s.team[1]);
    if (!left || !right || s.turn > Limit) {
        s.result = left == right ? Result::Draw : left > right ? Result::HostWin : Result::GuestWin;
    }
    return true;
}

uint32_t stateHash(const State& s) {
    // FNV-1a for detecting divergence only. Excludes struct padding and local UI state.
    uint32_t h = 2166136261u;
    auto add = [&](uint8_t v) { h = (h ^ v) * 16777619u; };
    add(s.turn);
    add(uint8_t(s.start));
    add(uint8_t(s.result));
    for (const Team& t : s.team) {
        add(t.id[0]); add(t.id[1]);
        add(t.hp[0]); add(t.hp[1]);
        add(t.active); add(t.charge); add(t.guarded ? 1 : 0);
    }
    return h;
}

namespace {

int points(const State& s, uint8_t side) {
    const Team& t = s.team[side];
    // A ready Burst is more valuable under the *next* turn's forecast.
    const int threat = t.charge == 2 ? (power(s, side, Action::Burst) - 6) * 2 : 0;
    return total(t) * 8 + t.charge * 6 + threat + (t.hp[1 - t.active] ? 5 : 0)
           - (t.guarded ? 2 : 0);
}

int value(const State& s, uint8_t side) {
    if (s.result == Result::Playing) return points(s, side) - points(s, 1 - side);
    if (s.result == Result::Draw) return 0;
    return (s.result == Result::HostWin) == (side == 0) ? 1000 : -1000;
}

struct Choices {
    Action moves[4];
    int count = 0;
    Choices(const State& s, uint8_t side) {
        for (int i = 0; i < 4; ++i)
            if (legal(s, side, Action(i))) moves[count++] = Action(i);
    }
};

// Approximate simultaneous play with fictitious play. Grow a frequency table
// of best replies to the accumulated opposing choices. Discard the first few
// samples so the initial Strike guess never forces an avoidable loss.
constexpr int samples = 32;
struct Strategy {
    int frequency[4] = {};
    int score = 0;
};

Strategy plan(const State& s, uint8_t side, int depth) {
    const Choices us(s, side), them(s, 1 - side);
    int payoff[4][4];
    for (int i = 0; i < us.count; ++i) {
        for (int j = 0; j < them.count; ++j) {
            State next = s;
            const Action a = us.moves[i], b = them.moves[j];
            resolve(next, side ? b : a, side ? a : b);
            payoff[i][j] = depth > 1 && next.result == Result::Playing
                ? plan(next, side, depth - 1).score : value(next, side);
        }
    }
    Strategy mix;
    int rows[4] = {}, cols[4] = {}, row = 0, col = 0;
    constexpr int warmup = 8;
    for (int k = 0; k < warmup + samples; ++k) {
        for (int i = 0; i < us.count; ++i) rows[i] += payoff[i][col];
        for (int j = 0; j < them.count; ++j) cols[j] += payoff[row][j];
        row = col = 0;
        for (int i = 1; i < us.count; ++i) if (rows[i] > rows[row]) row = i;
        for (int j = 1; j < them.count; ++j) if (cols[j] < cols[col]) col = j;
        if (k >= warmup) ++mix.frequency[int(us.moves[row])];
    }
    mix.score = (rows[row] + cols[col]) / (2 * (warmup + samples));
    return mix;
}

}  // namespace

Action choose(const State& s, uint8_t side, Skill skill, uint32_t random) {
    if (side > 1 || !legal(s, side, Action::Strike) || !legal(s, 1 - side, Action::Strike))
        return Action::Strike;
    if (skill == Skill::Rookie) {
        // Telegraph a mostly offensive rhythm with occasional mistakes.
        const uint32_t roll = random % 100;
        if (roll < 70 && legal(s, side, Action::Burst)) return Action::Burst;
        if (roll >= 80 && roll < 95 && legal(s, side, Action::Guard)) return Action::Guard;
        if (roll >= 95 && legal(s, side, Action::Relay)) return Action::Relay;
        return Action::Strike;
    }
    // Ranger looks only at this turn. Ace also considers the next turn's
    // responses, weather transition and charge. Neither sees the human's move.
    const Strategy mix = plan(s, side, skill == Skill::Ace ? 2 : 1);
    int ticket = int(random % samples);
    for (int i = 0; i < 4; ++i) {
        ticket -= mix.frequency[i];
        if (ticket < 0) return Action(i);
    }
    return Action::Strike;
}

}  // namespace wb
