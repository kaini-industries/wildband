#include "circuit.h"
#include "world.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace CardGFX::HAL {
void pushRegion(int16_t, int16_t, uint16_t, uint16_t, const uint16_t*) {}
}

namespace {
using namespace wb;
using namespace wb::circuit;

Journey starter(uint8_t id) {
    Journey j;
    j.x = world::SpawnX;
    j.y = world::SpawnY;
    j.lead = id;
    j.level[id] = 1;
    return j;
}

void checkMatch(const Match& m) {
    assert(valid(m.foe) && m.sky <= Weather::Gale);
    assert(std::strlen(m.name) <= 10 && std::strlen(m.place) <= 14);
    for (const char* line : {m.name, m.place, m.intro, m.tip, m.victory}) {
        assert(*line && std::strlen(line) <= 35);
        for (const char* c = line; *c; ++c) assert(*c >= 32 && *c <= 126);
    }
}

void followRoute() {
    Journey j = starter(2);
    constexpr int dx[] = {0,-1,1,0}, dy[] = {1,0,0,-1};
    bool seen[Count] = {};
    for (int i = 0; i <= Stages; ++i) {
        const Match m = next(j);
        checkMatch(m);
        assert(m.stage == i);
        const int target = i == Stages ? Stages-1 : i;
        assert(m.x == world::siteX(target) && m.y == world::siteY(target));
        if (i < Stages) {
            assert(!nearby(j, m));
            seen[m.foe.lead] = seen[m.foe.reserve] = true;
        } else {
            assert(nearby(j, m)); // Encores start at the final trainer.
        }
        int walked = 0;
        while (!nearby(j, m)) {
            int d = world::nextStep(j.x, j.y, target);
            assert(d >= 0 && d < 4 && ++walked < world::Width * world::Height);
            j.x += dx[d];
            j.y += dy[d];
            assert(world::walkable(j.x, j.y) && !world::wild(j.x, j.y));
        }
        assert(world::trainer(j.x, j.y) == target && !world::hint(j.x, j.y));
        ++j.circuit;
        assert(!nearby(j, m));
    }
    for (bool used : seen) assert(used);
}

void pairs() {
    Journey empty;
    assert(!valid(team(empty)));
    empty.lead = 255;
    assert(start(empty, next(empty)).result == Result::Draw);
    for (int id = 0; id < Count; ++id) {
        Journey j = starter(id);
        const Match m = next(j);
        Pair pair = team(j);
        assert(valid(pair) && pair.lead == id && !j.level[pair.reserve]);
        const int a = (id+1)%Count, b = (id+2)%Count;
        j.level[a] = 6;
        j.level[b] = 7;
        assert(team(j).reserve == b);
        assert(start(j,m,a).team[0].id[1] == a);
        assert(start(j,m,id).team[0].id[1] == b);
        assert(start(j,m,(id+3)%Count).team[0].id[1] == b);
        assert(start(j,m,255).team[0].id[1] == b);
        j.level[id] = 3;
        assert(start(j,m).team[0].charge == 0);
        j.level[id] = 4;
        assert(start(j,m).team[0].charge == 1);
        j.circuit = Stages;
        assert(start(j,next(j)).team[0].charge == 0);
    }
}

// Check Aero's tell on every turn we visit. A player who avoids spending
// a Burst on Aero's Guard must still have a winning line.
bool beatAero(const Match& m, const State& s) {
    if (s.result != Result::Playing) return s.result == Result::HostWin;
    const Action reply = think(m,s,0);
    const bool sunBurst = weather(s) == Weather::Sun && legal(s,1,Action::Burst);
    const bool guard = !sunBurst && s.team[0].charge == 2 && legal(s,1,Action::Guard);
    assert(reply == (sunBurst ? Action::Burst : guard ? Action::Guard : Action::Strike));
    for (int i = 0; i < 4; ++i) {
        const Action move = Action(i);
        if (!legal(s,0,move) || (guard && move == Action::Burst)) continue;
        State next = s;
        assert(resolve(next,move,reply));
        if (beatAero(m,next)) return true;
    }
    return false;
}

// Normal duels can start fully charged too. Follow every legal opening to
// confirm the 20 HP lead survives long enough for the advertised attack.
void scriptedBurst(const Match& m, const State& s, int turn, int hit) {
    assert(s.result == Result::Playing);
    const auto reply = think(m,s,0);
    if (s.turn == turn) {
        assert(reply == Action::Burst && power(s,1,reply) == hit);
        return;
    }
    if (s.turn == 3) assert(reply == Action::Relay); // June
    for (int i=0; i<4; ++i) {
        if (!legal(s,0,Action(i))) continue;
        State next = s;
        assert(resolve(next,Action(i),reply));
        scriptedBurst(m,next,turn,hit);
    }
}

void trainerTips() {
    struct Script { int stage, turn, hit; const char* tip; };
    constexpr Script scripts[] = {
        {1,3,12,"Guard on turn 3"}, {3,4,12,"Guard on 4"},
        {6,3,14,"Gale Burst hits 14"}, {8,3,12,"block Sun Burst"}
    };
    for (int lead = 0; lead < Count; ++lead)
    for (int reserve = 0; reserve < Count; ++reserve) {
        if (lead == reserve) continue;
        Journey j = starter(lead);
        j.level[reserve] = 1;
        j.circuit = 4;
        const auto m = next(j);
        assert(!std::strcmp(m.name, "Aero"));
        assert(std::strstr(m.intro, "Burst for Sun") && std::strstr(m.tip, "charge is full"));
        assert(std::strstr(m.tip, "may Guard"));
        for (int charge = 0; charge <= 2; ++charge) {
            State s = start(j,m);
            s.team[0].charge = charge;
            assert(beatAero(m,s));
        }
        for (const auto& script : scripts) {
            j.circuit = script.stage;
            const auto rival = next(j);
            assert(std::strstr(rival.tip,script.tip));
            for (int charge=0; charge<=2; ++charge) {
                State s = start(j,rival);
                s.team[0].charge = charge;
                scriptedBurst(rival,s,script.turn,script.hit);
            }
        }
    }
}

void otisTip() {
    Journey j = starter(3); // Bramble with a borrowed Mistfin
    j.circuit = 7;
    const auto m = next(j);
    assert(!std::strcmp(m.name,"Otis") && !std::strcmp(m.tip,"I always Strike on turn 3."));
    State s = start(j,m);
    assert(resolve(s,Action::Strike,think(m,s,0)));
    assert(resolve(s,Action::Guard,think(m,s,0)));
    // Turn 3 overrides Otis's usual Burst after a Guard, even at full charge.
    assert(s.turn == 3 && s.team[0].guarded && legal(s,1,Action::Burst));
    for (int roll=0; roll<32; ++roll) assert(think(m,s,roll) == Action::Strike);
    assert(resolve(s,Action::Strike,think(m,s,0)));
    assert(s.team[0].hp[0] == 10 && think(m,s,0) == Action::Burst);
}

enum class Plan { StrikeOnly, Basic, GuardBursts, Assisted, Explore };
uint32_t rng = 894261;
uint32_t randomRoll() {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

State play(const Journey& j, const Match& m, Plan plan) {
    State s = start(j,m);
    if (plan == Plan::Assisted) {
        s.team[0].charge = 2;
        s.team[1].hp[0] = s.team[1].hp[1] = 14;
    }
    assert(s.result == Result::Playing);
    while (s.result == Result::Playing) {
        const auto roll = randomRoll();
        const Action bot = think(m,s,roll);
        assert(legal(s,1,bot) && think(m,s,roll) == bot);
        Action a = Action::Strike;
        if (plan == Plan::Explore) {
            do a = Action(randomRoll() % 4); while (!legal(s,0,a));
        } else if (plan != Plan::StrikeOnly) {
            if (legal(s,0,Action::Burst)) a = Action::Burst;
            if ((plan == Plan::GuardBursts || plan == Plan::Assisted) &&
                bot == Action::Burst && legal(s,0,Action::Guard)) a = Action::Guard;
        }
        assert(resolve(s,a,bot) && s.turn <= Limit+1);
    }
    return s;
}

int total(const Journey& j, int id) {
    const int lv = j.level[id];
    return lv ? j.xp[id] + 5*(lv-1) + 3*(lv-1)*lv/2 : 0;
}

int campaigns() {
    int runs = 0;
    for (int lead = 0; lead < Count; ++lead)
    for (int mate = 0; mate < Count; ++mate) {
        Journey j = starter(lead);
        if (mate != lead) j.level[mate] = 1;
        // Try even the simplest strategy before any level or cache perks.
        assert(play(j,next(j),Plan::StrikeOnly).result == Result::HostWin);
        for (int i = 0; i < 3; ++i) {
            j.circuit = i;
            assert(play(j,next(j),Plan::Basic).result == Result::HostWin);
            assert(play(j,next(j),Plan::GuardBursts).result == Result::HostWin);
        }
        j.circuit = 0;
        const Journey fresh = j;
        for (int attempt = 0; attempt < 16; ++attempt) {
            j = fresh;
            for (int i = 0; i < Stages; ++i) {
                const auto m = next(j);
                play(j,m,Plan::Explore);
                State s = play(j,m,Plan::Assisted);
                assert(s.result == Result::HostWin);
                const Journey before = j;
                const Reward earned = finish(j,m,s);
                assert(j.circuit == i+1 && !j.streak && !j.best);
                assert(caught(j) == caught(fresh) && j.lead == lead);
                for (int k = 0; k < 2; ++k) {
                    int id = s.team[0].id[k];
                    assert(earned.xp[k] == (before.level[id] ? 8+i : 0));
                    assert(total(j,id) - total(before,id) == earned.xp[k]);
                    assert(earned.leveled[k] == (j.level[id] > before.level[id]));
                }
                const Reward repeat = finish(j,m,s);
                assert(!repeat.xp[0] && !repeat.xp[1] && j.circuit == i+1);
            }
            assert(total(j,lead) == 108 && total(j,mate) == 108);
            ++runs;
        }
    }
    return runs;
}

void encores() {
    Journey j = starter(0);
    j.circuit = Stages;
    j.level[1] = 10;
    j.level[0] = 9;
    j.xp[0] = xpGoal(9)-1;
    for (int record=0; record<=MaxStreak; ++record) {
        Journey replay = j;
        replay.best = record;
        bool faced[Count][Count] = {};
        for (int n=0; n<Count*(Count-1); ++n) {
            const auto m = next(replay);
            assert(!faced[m.foe.lead][m.foe.reserve]);
            faced[m.foe.lead][m.foe.reserve] = true;
            State s = start(replay,m);
            s.result = Result::HostWin;
            finish(replay,m,s);
        }
    }
    bool seen[Count][Count] = {};
    for (int n = 0; n <= MaxStreak; ++n) {
        const auto m = next(j);
        checkMatch(m);
        if (n < Count*(Count-1)) {
            assert(!seen[m.foe.lead][m.foe.reserve]);
            seen[m.foe.lead][m.foe.reserve] = true;
        }
        play(j,m,Plan::Explore);
        // Drive the counter boundaries independently of the CPU's strength.
        State s = start(j,m);
        finish(j,m,s);
        assert(j.streak == n);
        s.result = Result::Draw;
        finish(j,m,s);
        assert(j.streak == n && j.best == n);
        s.result = Result::HostWin;
        const auto earned = finish(j,m,s);
        assert(earned.xp[0] == (n == 0) && earned.leveled[0] == (n == 0));
        assert(!earned.xp[1] && !earned.leveled[1]);
        assert(j.streak == (n == MaxStreak ? n : n+1));
        assert(j.best == j.streak && j.circuit == Stages);
    }
    // A full new cycle after win 100. Neither a draw nor settling the same
    // win twice may advance it, even though the displayed streak is frozen.
    bool capped[Count][Count] = {};
    for (int n = 100; n < 130; ++n) {
        const auto m = next(j);
        assert(j.rotation == n % 30 && j.streak == MaxStreak && j.best == MaxStreak);
        assert(!capped[m.foe.lead][m.foe.reserve]);
        capped[m.foe.lead][m.foe.reserve] = true;
        auto s = start(j,m);
        s.result = Result::Draw;
        finish(j,m,s);
        assert(j.rotation == m.rotation);
        s.result = Result::HostWin;
        finish(j,m,s);
        finish(j,m,s);
        assert(j.rotation == (n+1) % 30);
        assert(next(j).sky != m.sky && next(j).name != m.name);
    }
    auto m = next(j);
    State s = start(j,m);
    s.result = Result::GuestWin;
    finish(j,m,s);
    assert(!j.streak && !j.rotation && j.best == MaxStreak && j.circuit == Stages);
    s.result = Result::HostWin;
    finish(j,m,s);
    assert(!j.streak); // stale match
    m = next(j);
    s = start(j,m);
    s.result = Result::HostWin;
    finish(j,m,s);
    assert(j.streak == 1 && j.best == MaxStreak);
}
} // namespace

int main() {
    followRoute();
    pairs();
    trainerTips();
    otisTip();
    encores();
    std::printf("Circuit passed, %d assisted campaigns, all starter pairs and tower records.\n", campaigns());
}
