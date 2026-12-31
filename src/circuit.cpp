#include "circuit.h"
#include "world.h"

namespace wb::circuit {
namespace {
enum Trainer : uint8_t { Pico, Nell, Beck, June, Aero, Mica, Rue, Otis, Dawn };
struct Stop {
    const char *name, *place;
    Pair foe;
    Weather sky;
    const char *intro, *tip, *victory;
};
// The order also identifies the trainer sites on the map.
constexpr Stop tour[] = {
    {"Pico", "Camp", {4,5}, Weather::Sun,
     "Tower's silent! Find 8 signals.",
     "Strike twice, then try Burst.",
     "First signal! Hear the camp bell?"},
    {"Nell", "West Bridge", {0,4}, Weather::Sun,
     "I hooked a note in the reeds!",
     "Guard on turn 3 to block 6 damage.",
     "Two! The reeds whistle again."},
    {"Beck", "South Bridge", {4,3}, Weather::Rain,
     "My Puddle drums on these planks.",
     "Puddle gains charge on Guard too.",
     "Third signal! A steady beat."},
    {"June", "Lake Beacon", {1,0}, Weather::Sun,
     "Let's wake the old foghorn.",
     "Relay keeps charge. Guard on 4!",
     "Four! A low note rolls ashore."},
    {"Aero", "North Meadow", {3,1}, Weather::Sun,
     "I save my Burst for Sun!",
     "Your charge is full? I may Guard.",
     "Five! The whole meadow hums."},
    {"Mica", "Windmill", {2,4}, Weather::Gale,
     "The mill counts your strikes.",
     "Wait out my Guard, then Burst.",
     "Six! The sails creak in time."},
    {"Rue", "Ridge Road", {5,2}, Weather::Rain,
     "Catch me before the wind does!",
     "Guard on 3. Gale Burst hits 14!",
     "Seven! Boots beat on the ridge."},
    {"Otis", "South Ridge", {3,0}, Weather::Gale,
     "Last signal? My old tuning fork.",
     "I always Strike on turn 3.",
     "Eight! Take them to the tower."},
    {"Dawn", "Relay Tower", {1,5}, Weather::Gale,
     "One last duet. We're live in 3...",
     "Guard on turn 3 to block Sun Burst.",
     "The Dawn Chorus is back on air!"},
};
static_assert(sizeof(tour) / sizeof(tour[0]) == Stages, "Missing trainer");

bool owned(const Journey& j, uint8_t id) {
    return id < Count && maxHP(j.level[id]) != 0;
}

int site(uint8_t stage) {
    return stage < Stages ? stage : uint8_t(Dawn);
}
} // namespace

Match next(const Journey& j) {
    const int id = site(j.circuit);
    const Stop& t = tour[id];
    Match m{t.name, t.place, t.intro, t.tip, t.victory,
            uint8_t(world::siteX(id)), uint8_t(world::siteY(id)),
            t.foe, t.sky, j.circuit, j.streak, j.rotation};
    if (j.circuit == Stages) {
        // Stay on the same 30-duo cycle when a run passes its old record.
        // The record still changes the trainer and weather on the next run.
        const int draw = 7 * j.rotation;
        m.foe.lead = draw % Count;
        m.foe.reserve = (m.foe.lead + 1 + draw / Count % (Count - 1)) % Count;
        const int turn = j.streak < MaxStreak ? j.streak : j.rotation;
        m.sky = Weather((turn + j.best + 1) % 3);
        m.name = tour[(turn + 3 * j.best) % Stages].name;
        m.intro = "Live encore! How long can you go?";
        m.tip = species(m.foe.lead).trait;
        m.victory = j.streak == MaxStreak ? "A perfect streak! Take a bow." :
                    j.streak == j.best ? "A new tower record!" : "The crowd calls for more!";
    }
    return m;
}

bool nearby(const Journey& j, const Match& m) {
    return m.stage <= Stages && m.stage == j.circuit && world::trainer(j.x, j.y) == site(m.stage);
}

Pair team(const Journey& j) {
    if (!owned(j, j.lead)) return {Count, Count};
    uint8_t best = Count;
    for (uint8_t i = 0; i < Count; ++i)
        if (i != j.lead && owned(j, i) && (best == Count || j.level[i] > j.level[best]))
            best = i;
    if (best == Count) best = j.lead == 3 ? 0 : 3; // loan Mistfin or Bramble
    return {j.lead, best};
}

State start(const Journey& j, const Match& m, uint8_t reserve) {
    Pair ours = team(j);
    if (reserve != ours.lead && owned(j, reserve)) ours.reserve = reserve;
    State s = startBattle(ours, m.foe, m.sky);
    if (m.stage < Stages && valid(ours) && j.level[ours.lead] >= 4)
        s.team[0].charge = 1;
    return s;
}

Action think(const Match& m, const State& s, uint32_t random) {
    using A = Action;
    const auto can = [&](A a) { return legal(s, 1, a); };
    const auto attack = [&]() { return can(A::Burst) ? A::Burst : A::Strike; };
    if (!can(A::Strike)) return A::Strike;
    // Choose before player input. Each trainer's tip is a real tell, even
    // when the player retries with another team or a different random seed.
    switch (m.stage) {
    case Pico:
        // A safe opening to try Strike, Strike, Burst.
        return s.turn % 3 == 0 && can(A::Relay) ? A::Relay : A::Strike;
    case Nell:
        if (s.turn <= 3) return attack();
        return s.turn % 3 == 1 && can(A::Relay) ? A::Relay : A::Strike;
    case Beck:
        if (s.turn == 6 && can(A::Relay)) return A::Relay;
        if (s.team[1].charge == 0 && can(A::Guard)) return A::Guard;
        return attack();
    case June:
        if ((s.turn == 3 || s.turn == 5) && can(A::Relay)) return A::Relay;
        if (s.turn <= 4) return attack();
        return choose(s, 1, Skill::Rookie, random);
    case Aero:
        if (weather(s) == Weather::Sun && can(A::Burst)) return A::Burst;
        if (s.team[0].charge == 2 && can(A::Guard)) return A::Guard;
        return A::Strike;
    case Mica:
        if (s.team[0].charge == 2 && can(A::Guard)) return A::Guard;
        return attack();
    case Rue:
        // Keep a steady rhythm after the first Burst and Relay.
        if (s.turn == 5 && can(A::Relay)) return A::Relay;
        if (s.turn == 7 && can(A::Guard)) return A::Guard;
        return attack();
    case Otis:
        if (s.turn == 3) return A::Strike;
        if (s.team[0].guarded && can(A::Burst)) return A::Burst;
        return choose(s, 1, Skill::Ranger, random);
    case Dawn:
        if (s.turn <= 3) return attack();
        if (s.turn == 4 && can(A::Relay)) return A::Relay;
        return choose(s, 1, Skill::Ace, random);
    default:
        return choose(s, 1, m.streak < 3 ? Skill::Ranger : Skill::Ace, random);
    }
}

Reward finish(Journey& j, const Match& m, const State& s) {
    Reward reward{};
    if (m.stage != j.circuit || m.stage > Stages || m.streak != j.streak || m.rotation != j.rotation ||
        (s.result != Result::HostWin && s.result != Result::GuestWin)) return reward;
    const Pair ours{s.team[0].id[0], s.team[0].id[1]};
    if (!valid(ours) || ours.lead != j.lead || !owned(j, j.lead) ||
        (!owned(j, ours.reserve) && ours.reserve != team(j).reserve) ||
        s.team[1].id[0] != m.foe.lead || s.team[1].id[1] != m.foe.reserve ||
        s.start != m.sky) return reward;
    if (s.result == Result::GuestWin) {
        if (m.stage == Stages) j.streak = j.rotation = 0;
        return reward;
    }
    if (m.stage < Stages) {
        ++j.circuit;
    } else {
        j.rotation = (j.rotation + 1) % (Count * (Count - 1));
        if (j.streak < MaxStreak) ++j.streak;
        if (j.best < j.streak) j.best = j.streak;
    }
    const uint8_t points = m.stage < Stages ? 8 + m.stage : 10;
    for (int i = 0; i < 2; ++i) {
        const uint8_t id = s.team[0].id[i], before = j.level[id];
        reward.xp[i] = gainXP(j, id, points);
        reward.leveled[i] = j.level[id] > before;
    }
    return reward;
}
} // namespace wb::circuit
