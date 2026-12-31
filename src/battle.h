#pragma once
#include <cstdint>

namespace wb {
enum class Action : uint8_t { Strike, Guard, Burst, Relay };
enum class Weather : uint8_t { Sun, Rain, Gale };
enum class Result : uint8_t { Playing, HostWin, GuestWin, Draw };
enum class Skill : uint8_t { Rookie, Ranger, Ace };
constexpr uint8_t Count = 6;
constexpr uint8_t Limit = 12;
struct Pair { uint8_t lead = 0, reserve = 1; };
struct Species {
    const char* name;
    Weather affinity;
    const char* trait; // <= 26 characters, shown during selection
};
struct Team {
    uint8_t id[2] = {};
    uint8_t hp[2] = {20, 20};
    uint8_t active = 0, charge = 0;
    bool guarded = false;
};
struct State {
    Team team[2];
    uint8_t turn = 1; // next input turn, 1-based
    Weather start = Weather::Sun;
    Result result = Result::Playing;
};
const Species& species(uint8_t id);
bool valid(Pair pair);
State startBattle(Pair host, Pair guest, Weather first);
Weather weather(const State& s);
bool legal(const State& s, uint8_t side, Action a);
uint8_t power(const State& s, uint8_t side, Action a); // raw outgoing damage before defense
bool resolve(State& s, Action host, Action guest); // apply once, false leaves s unchanged
uint32_t stateHash(const State& s); // canonical sync check
Action choose(const State& s, uint8_t side, Skill skill, uint32_t random);
}
