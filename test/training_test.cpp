#include "training.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <queue>
#include <set>
#include <tuple>

namespace {
using namespace wb;
using M = WildMove;
using R = WildResult;

Journey starter(uint8_t id, uint8_t level = 1) {
    Journey j;
    j.lead = id;
    j.level[id] = level;
    return j;
}

void step(Journey& j, Encounter& e, M move, uint32_t roll = 99) {
    const int turn = e.turn;
    assert(available(j, e, move));
    assert(playWild(j, e, move, roll));
    assert(e.turn == turn + (e.result == R::Playing));
    assert(e.log[0] && std::strlen(e.log) <= 36);
    assert(e.charge <= 2);
    for (const char* ch = e.log; *ch; ++ch) assert(*ch >= 32 && *ch < 127);
}

void discovery() {
    assert(!maxHP(0) && maxHP(1) == 20 && maxHP(10) == 38 && !maxHP(11));
    assert(!xpGoal(0) && xpGoal(1) == 8 && !xpGoal(10) && !xpGoal(255));
    Journey j = starter(0);
    for (int roll = 0; roll < 32; ++roll)
        assert(encounter(j, Weather::Rain, roll).id == 4);
    j.level[1] = 1;
    int seen[Count] = {};
    for (int w = 0; w < 3; ++w)
        for (int roll = 0; roll < 32; ++roll)
            ++seen[encounter(j, Weather(w), roll).id];
    assert(seen[0] == 8 && seen[1] == 8 && seen[2] == 16);
    assert(seen[3] == 24 && seen[4] == 24 && seen[5] == 16);

    Encounter e = encounter(j, Weather::Gale, 0);
    assert(chance(j, e) == 15);
    const int full = e.hp;
    for (int hp = full; hp > 1; --hp) {
        const int before = chance(j, e);
        assert((before == 100) == (3 * hp <= full));
        --e.hp;
        assert(before == 100 || chance(j, e) > before);
    }
    e.hp = full;
    step(j, e, M::Catch, 15);
    assert(e.result == R::Playing && e.hp == full && e.playerHP < 20 && caught(j) == 2);
    step(j, e, M::Catch, 14);
    assert(e.result == R::Caught && e.earned == 8 && e.leveled && caught(j) == 3);
    assert(j.level[e.id] == 1 && j.xp[e.id] == 0 && j.level[j.lead] == 2);
    assert(!playWild(j, e, M::Catch, 0) && !playWild(j, e, M::Strike, 0));
    assert(caught(j) == 3 && j.xp[j.lead] == 0);
}

void turns() {
    Journey j = starter(4);
    auto e = encounter(j, Weather::Rain, 0);
    assert(e.id == 0 && e.turn == 1 && !playWild(j, e, M::Burst, 0));
    assert(damage(j, e, M::Strike) == 3 && damage(j, e, M::Burst) == 12);
    step(j, e, M::Guard);
    assert(e.guarded && e.charge == 1 && e.playerHP == 20);
    assert(!playWild(j, e, M::Guard, 0) && e.turn == 2);
    step(j, e, M::Strike);
    assert(!e.guarded && e.hp == 17 && e.charge == 2 && e.turn == 3);
    const int normal = 20 - e.playerHP;
    step(j, e, M::Burst);
    assert(20 - normal - e.playerHP > normal && e.charge == 0 && e.hp == 5);
    assert(chance(j, e) == 100);
    step(j, e, M::Catch);
    assert(e.result == R::Caught && j.level[0] == 1);

    j = starter(2, 3);
    e = encounter(j, Weather::Sun, 0);
    assert(e.level == 2 && damage(j, e, M::Burst) == 10);
    step(j, e, M::Guard);
    assert(!e.charge);
    while (e.result == R::Playing) step(j, e, M::Catch);
    assert(e.result == R::Lost && !e.playerHP && !e.earned && !e.leveled);
    assert(caught(j) == 1 && j.level[2] == 3 && !j.xp[2]);
    assert(encounter(j, Weather::Sun, 0).playerHP == maxHP(3));
}

void experience() {
    Journey j = starter(3);
    j.xp[3] = 6;
    auto e = encounter(j, Weather::Sun, 0);
    e.hp = 1;
    step(j, e, M::Strike);
    assert(e.result == R::Won && e.earned == 5 && e.leveled);
    assert(j.level[3] == 2 && j.xp[3] == 3 && caught(j) == 1);
    assert(!playWild(j, e, M::Strike, 0) && j.xp[3] == 3);
    j.level[3] = 9;
    j.xp[3] = xpGoal(9) - 1;
    e = encounter(j, Weather::Sun, 8);
    step(j, e, M::Catch, 0);
    assert(j.level[1] == 9 && j.level[3] == 10 && !j.xp[3]);
    assert(e.leveled && e.earned == 1);
    e = encounter(j, Weather::Sun, 8);
    assert(!available(j, e, M::Catch) && !chance(j, e));
    e.hp = 1;
    step(j, e, M::Strike);
    assert(e.result == R::Won && !e.leveled && !e.earned && !j.xp[3]);
    assert(j.level[3] == 10 && j.level[1] == 9);
}

// A disabled Burst must never be offered as a way out. Even Puddle needs
// another charge after blocking from zero, and Guard then needs to recover.
void lowCharge() {
    Journey j = starter(4);
    j.level[5] = 1;
    auto e = encounter(j, Weather::Gale, 3);
    e.playerHP = 1;
    e.hp = 5;
    assert(e.id == 5 && damage(j,e,M::Burst) >= e.hp);
    for (auto move : {M::Strike,M::Guard,M::Burst,M::Catch})
        assert(catchHint(j,e,move) == CatchHint::Guard);
    step(j,e,M::Guard);
    assert(e.charge == 1 && !available(j,e,M::Burst));
    for (auto move : {M::Strike,M::Guard,M::Burst,M::Catch})
        assert(catchHint(j,e,move) == CatchHint::Run);
    e.hp = damage(j,e,M::Strike);
    assert(catchHint(j,e,M::Burst) == CatchHint::FinishStrike);
    step(j,e,M::Strike);
    assert(e.result == R::Won && catchHint(j,e,M::Catch) == CatchHint::None);
}

// Follow every legal move, including failed catches. The counter repeats
// every three turns. Once at 100%, further damage cannot lower the odds.
void catchHints(bool owned) {
    int states = 0, promises = 0, lethal = 0, bursts = 0;
    for (int lead = 0; lead < Count; ++lead)
    for (int wild = 0; wild < Count; ++wild) {
        if (!owned && lead == wild) continue;
        for (int level = 1; level <= 10; ++level)
        for (int foe = level - (level > 1); foe <= level; ++foe) {
            Journey j = starter(lead,level);
            if (owned && lead != wild) j.level[wild] = 1;
            Encounter first;
            first.id = wild;
            first.sky = species(wild).affinity;
            first.level = foe;
            first.hp = maxHP(foe);
            first.playerHP = maxHP(level);
            std::queue<Encounter> pending;
            pending.push(first);
            first.charge = 1; // Sun coil
            pending.push(first);
            std::set<std::tuple<int,int,int,int,bool>> seen;
            while (!pending.empty()) {
                const Encounter e = pending.front();
                pending.pop();
                if (!seen.emplace(e.turn%3,e.hp,e.playerHP,e.charge,e.guarded).second) continue;
                if (chance(j,e) == 100) {
                    assert(catchHint(j,e,M::Strike) == CatchHint::None);
                    continue;
                }
                ++states;
                for (auto move : {M::Strike,M::Guard,M::Burst,M::Catch}) {
                    const CatchHint hint = catchHint(j,e,move);
                    if (hint == CatchHint::Guard) assert(available(j,e,M::Guard));
                    if (!available(j,e,move)) {
                        assert(hint != CatchHint::SureNext);
                        continue;
                    }
                    Journey after = j;
                    Encounter next = e;
                    assert(playWild(after,next,move,99));
                    if (owned && move == M::Strike && next.result == R::Lost) {
                        ++lethal;
                        // Replay the alternative, then check every cursor, including disabled moves.
                        Journey alt = j;
                        Encounter burst = e;
                        const bool win = playWild(alt,burst,M::Burst,99) && burst.result == R::Won;
                        if (win) ++bursts;
                        const auto expected = win ? CatchHint::FinishBurst :
                            available(j,e,M::Guard) ? CatchHint::Guard : CatchHint::Run;
                        for (auto selected : {M::Strike,M::Guard,M::Burst,M::Catch})
                            assert(catchHint(j,e,selected) == expected);
                        continue;
                    }
                    if (hint == CatchHint::FinishStrike && move == M::Strike) assert(next.result == R::Won);
                    if (hint == CatchHint::FinishBurst && move == M::Burst) assert(next.result == R::Won);
                    if (!owned && next.result == R::Lost) {
                        const bool guard = move != M::Catch && available(j,e,M::Guard);
                        assert(hint == (guard ? CatchHint::Guard : CatchHint::Risk));
                    }
                    const bool sure = available(after,next,M::Catch) && chance(after,next) == 100;
                    assert((hint == CatchHint::SureNext) == sure);
                    if (sure) ++promises;
                    if (next.result == R::Playing) pending.push(next);
                }
            }
        }
    }
    if (owned) {
        assert(lethal > bursts && bursts > 0);
        std::printf("Checked %d owned turns, %d lethal Strikes and %d winning Bursts.\n",states,lethal,bursts);
        return;
    }
    assert(promises > 0);
    std::printf("Checked %d reachable wild turns and %d guaranteed catch prompts.\n",states,promises);
}

void invalid() {
    Journey j;
    assert(!caught(j));
    assert(encounter(j, Weather::Sun, 0).result == R::Lost);
    j = starter(0);
    auto e = encounter(j, Weather::Sun, 0);
    assert(!playWild(j, e, M(255), 0));
    e.id = Count;
    assert(!playWild(j, e, M::Strike, 0) && !chance(j, e));
    e = encounter(j, Weather::Gale, 0);
    j.lead = 255;
    assert(!available(j, e, M::Strike) && !damage(j, e, M::Strike));
    assert(encounter(j, Weather::Rain, 0).result == R::Lost);
    assert(encounter(starter(0), Weather(255), 0).result == R::Lost);
}

// Every attainable pairing can be caught without a lucky roll. Even Puddle's
// light hits suffice when the player anticipates each telegraphed heavy attack.
void matchups() {
    int captures = 0, fights = 0;
    for (int id = 0; id < Count; ++id)
    for (int level = 1; level <= 10; ++level)
    for (int w = 0; w < 3; ++w)
    for (int roll = 0; roll < 32; ++roll) {
        Journey j = starter(id, level);
        auto e = encounter(j, Weather(w), roll);
        assert(e.sky == Weather(w) && species(e.id).affinity == e.sky);
        assert(e.level <= level && e.level >= level - 1 && e.level);
        assert(e.id != id && e.hp == maxHP(e.level) && e.playerHP == maxHP(level));
        while (e.result == R::Playing && e.turn <= 24) {
            if (chance(j, e) == 100) step(j, e, M::Catch);
            else step(j, e, e.turn % 3 == 0 ? M::Guard : M::Strike);
        }
        assert(e.result == R::Caught && caught(j) == 2 && j.level[e.id] == e.level);
        assert(j.level[id] == level + e.leveled && (level == 10 || e.earned));
        ++captures;

        j = starter(id, level);
        for (auto& lv : j.level) if (!lv) lv = 1;
        e = encounter(j, Weather(w), roll);
        assert(!available(j, e, M::Catch));
        while (e.result == R::Playing && e.turn <= 24) {
            const M attack = available(j, e, M::Burst) ? M::Burst : M::Strike;
            step(j, e, e.turn % 3 == 0 && damage(j, e, attack) < e.hp ? M::Guard : attack);
        }
        assert(e.result == R::Won && !e.hp && caught(j) == Count);
        ++fights;
    }
    std::printf("Training passed: %d guaranteed captures and %d wins across levels 1-10.\n",
                captures, fights);
}
} // namespace

int main() {
    discovery();
    turns();
    experience();
    lowCharge();
    catchHints(false);
    catchHints(true);
    invalid();
    matchups();
}
