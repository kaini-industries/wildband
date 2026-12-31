#include "battle.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <utility>

using namespace wb;
using A = Action;

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "%s:%d failed: %s\n", __FILE__, __LINE__, #expr); \
    std::abort(); \
} } while (0)

static State opening() {
    return startBattle({0, 2}, {1, 2}, Weather::Sun);
}

static void expectRejected(State s, A host, A guest) {
    const uint32_t before = stateHash(s);
    CHECK(!resolve(s, host, guest));
    CHECK(stateHash(s) == before);
}

static void rosterAndValidation() {
    CHECK(Count == 6);
    const char* names[] = {"Mistfin", "Sunchime", "Kitecap", "Bramble", "Puddle", "Whistle"};
    const int strikes[] = {4, 4, 4, 5, 3, 4};
    const int normal[] = {8, 8, 8, 6, 8, 6};
    const int boosted[] = {12, 12, 12, 10, 12, 14};
    for (uint8_t id = 0; id < Count; ++id) {
        CHECK(std::strcmp(species(id).name, names[id]) == 0);
        CHECK(std::strlen(species(id).trait) <= 26);
        CHECK(!valid({id, id}));
        for (int w = 0; w < 3; ++w) {
            const State s = startBattle({id, uint8_t((id + 1) % Count)}, {0, 1}, Weather(w));
            CHECK(power(s, 0, A::Strike) == strikes[id]);
            CHECK(power(s, 0, A::Guard) == 0 && power(s, 0, A::Relay) == 0);
            CHECK(power(s, 0, A::Burst) == (Weather(w) == species(id).affinity ?
                                           boosted[id] : normal[id]));
        }
    }
    CHECK(!valid({0, 6}) && !valid({255, 0}));
    CHECK(!legal(opening(), 2, A::Strike));
    expectRejected(startBattle({0, 0}, {0, 1}, Weather::Sun), A::Strike, A::Strike);
    expectRejected(startBattle({1, 2}, {0, 1}, Weather(3)), A::Strike, A::Strike);
    expectRejected(opening(), A::Strike, A(255));
    expectRejected(opening(), A::Strike, A::Burst);
    State bad = opening();
    bad.team[0].active = 2;
    expectRejected(bad, A::Strike, A::Strike);
    CHECK(power(bad, 0, A::Strike) == 0);
    bad = opening();
    bad.team[1].id[0] = 6;
    expectRejected(bad, A::Guard, A::Strike);
    bad = opening();
    bad.team[0].hp[1] = 0;
    expectRejected(bad, A::Relay, A::Guard);
}

static void examples() {
    State s = opening();
    CHECK(weather(s) == Weather::Sun);
    CHECK(resolve(s, A::Strike, A::Strike));
    CHECK(weather(s) == Weather::Sun);
    CHECK(resolve(s, A::Strike, A::Strike));
    CHECK(weather(s) == Weather::Rain && s.turn == 3);
    CHECK(s.team[0].charge == 2 && s.team[1].charge == 2);

    State mutual = s;
    CHECK(resolve(mutual, A::Burst, A::Burst));
    CHECK(mutual.team[0].hp[0] == 4 && mutual.team[1].hp[0] == 0);
    CHECK(mutual.team[1].active == 1 && mutual.team[1].hp[1] == 20);
    CHECK(!mutual.team[0].charge && !mutual.team[1].charge);
    State blocked = s;
    CHECK(resolve(blocked, A::Burst, A::Guard));
    CHECK(blocked.team[1].hp[0] == 6 && blocked.team[1].charge == 2);
    expectRejected(blocked, A::Strike, A::Guard);
    CHECK(resolve(blocked, A::Strike, A::Strike));
    CHECK(legal(blocked, 1, A::Guard) && blocked.team[1].charge == 2);
    State relay = s;
    CHECK(resolve(relay, A::Burst, A::Relay));
    CHECK(relay.team[1].hp[0] == 12 && relay.team[1].hp[1] == 8);
    CHECK(relay.team[1].active == 1 && relay.team[1].charge == 2);

    State puddle = startBattle({4, 0}, {3, 2}, Weather::Rain);
    CHECK(resolve(puddle, A::Guard, A::Strike));
    CHECK(puddle.team[0].charge == 1 && puddle.team[1].charge == 1);
    CHECK(puddle.team[0].hp[0] == 20);
    CHECK(resolve(puddle, A::Strike, A::Strike));
    CHECK(puddle.team[1].hp[0] == 17);
    CHECK(resolve(puddle, A::Guard, A::Burst));
    CHECK(puddle.team[0].charge == 2 && puddle.team[0].hp[0] == 15);
}

static void endings() {
    State s = opening();
    for (Team& team : s.team) {
        team.hp[0] = 3;
        team.hp[1] = 0;
    }
    CHECK(resolve(s, A::Strike, A::Strike));
    CHECK(s.result == Result::Draw && s.turn == 2);
    expectRejected(s, A::Strike, A::Strike);

    s = opening();
    for (int turn = 1; turn < Limit; ++turn) {
        CHECK(s.result == Result::Playing && s.turn == turn);
        CHECK(weather(s) == Weather(((turn - 1) / 2) % 3));
        CHECK(resolve(s, A::Relay, A::Relay));
    }
    const State last = s;
    CHECK(resolve(s, A::Relay, A::Relay));
    CHECK(s.turn == Limit + 1 && s.result == Result::Draw);
    expectRejected(s, A::Strike, A::Strike);
    s = last;
    CHECK(resolve(s, A::Strike, A::Relay));
    CHECK(s.result == Result::HostWin);
    s = last;
    CHECK(resolve(s, A::Relay, A::Strike));
    CHECK(s.result == Result::GuestWin);
}

// Match the 108 fixed-policy +4 outcomes in research/forecast.py.
static void forecast() {
    int tally[4] = {};
    int turns[Limit + 1] = {};
    for (uint8_t a = 0; a < 3; ++a) for (uint8_t b = 0; b < 3; ++b)
    for (uint8_t c = 0; c < 3; ++c) for (uint8_t d = 0; d < 3; ++d) {
        if (a == b || c == d) continue;
        for (int w = 0; w < 3; ++w) {
            State s = startBattle({a, b}, {c, d}, Weather(w));
            while (s.result == Result::Playing) {
                const A act = s.turn % 3 ? A::Strike : A::Burst;
                CHECK(resolve(s, act, act));
            }
            ++tally[int(s.result)];
            ++turns[s.turn - 1];
        }
    }
    CHECK(tally[1] == 33 && tally[2] == 33 && tally[3] == 42);
    CHECK(turns[6] == 33 && turns[7] == 48 && turns[8] == 27);
}

static State reverse(State s) {
    std::swap(s.team[0], s.team[1]);
    if (s.result == Result::HostWin) s.result = Result::GuestWin;
    else if (s.result == Result::GuestWin) s.result = Result::HostWin;
    return s;
}

// Every ordered pair of distinct creatures against every other pair, all
// three initial weather conditions, six opponent combinations. Use the same
// public state on both sides and independently replay with host/guest reversed.
static void opponents() {
    std::mt19937 random(9876);
    for (int i = 0; i < 3; ++i) for (int j = i; j < 3; ++j) {
        int wins[4] = {};
        int played = 0;
        for (uint8_t a = 0; a < Count; ++a) for (uint8_t b = 0; b < Count; ++b)
        for (uint8_t c = 0; c < Count; ++c) for (int w = 0; w < 3; ++w)
        for (uint8_t d = 0; d < Count; ++d) {
            if (a == b || c == d) continue;
            State s = startBattle({a, b}, {c, d}, Weather(w));
            State other = reverse(s);
            while (s.result == Result::Playing) {
                const A host = choose(s, 0, Skill(i), random());
                const A guest = choose(s, 1, Skill(j), random());
                CHECK(resolve(s, host, guest));
                CHECK(resolve(other, guest, host));
                CHECK(stateHash(s) == stateHash(reverse(other)));
                CHECK(s.turn <= Limit + 1);
            }
            ++wins[int(s.result)];
            ++played;
        }
        CHECK(played == 2700);
        if (i != j) CHECK(wins[2] > wins[1]);
        std::printf("Skills %d v %d: %d host, %d guest, %d drawn\n",
                    i, j, wins[1], wins[2], wins[3]);
    }
}

int main() {
    rosterAndValidation();
    examples();
    endings();
    forecast();
    opponents();
    std::puts("Battle tests passed, including 108 forecast fixtures and 16,200 AI duels.");
}
