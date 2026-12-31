#include "save.h"
#include "world.h"
#include <cardgfx_hal.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace CardGFX::HAL {
void pushRegion(int16_t, int16_t, uint16_t, uint16_t, const uint16_t*) {}
}
using namespace wb;

// Cross all legal XP offsets with habitats, starter, level, encounter roll
// and ownership. Check expected rewards independently of the shipped formula.
int main() {
    SaveRevision revision;
    unsigned captures = 0, wins = 0;
    for (uint8_t id = 0; id < Count; ++id)
    for (uint8_t lv = 1; lv <= 10; ++lv)
    for (int xp = 0; xp < (lv == 10 ? 1 : 5 + 3 * lv); ++xp)
    for (uint8_t sky = 0; sky < 3; ++sky)
    for (bool capture : {false, true})
    for (uint8_t roll = 0; roll < 32; ++roll) {
        Journey j;
        j.lead = id;
        j.level[id] = lv;
        j.xp[id] = xp;
        if (!capture) for (auto& n : j.level) if (!n) n = 1;
        j.x = world::SpawnX;
        j.y = world::SpawnY;
        Encounter e = encounter(j, Weather(sky), roll);
        assert(e.level == lv || e.level == lv - 1);
        assert(e.hp == 18 + 2 * e.level && e.playerHP == 18 + 2 * lv);
        assert(species(e.id).affinity == Weather(sky));
        const int initial = e.hp;
        while (e.result == WildResult::Playing) {
            assert(e.turn < 30);
            int percent = chance(j, e);
            int expected = 3 * e.hp <= initial ? 100 : 15 + 120 * (initial - e.hp) / initial;
            assert(percent == (capture ? expected : 0));
            WildMove move = percent == 100 ? WildMove::Catch
                            : e.turn % 3 == 0 ? WildMove::Guard : WildMove::Strike;
            assert(playWild(j, e, move, 99));
        }
        assert(e.result == (capture ? WildResult::Caught : WildResult::Won));
        if (capture) {
            ++captures;
            assert(j.level[e.id] == e.level && !j.xp[e.id]);
        } else ++wins;
        int earned = capture ? 6 + 2 * e.level : 4 + e.level;
        int next = lv, left = xp + earned;
        if (next < 10 && left >= 5 + next * 3) {
            left -= 5 + next * 3;
            ++next;
        }
        if (next == 10) {
            earned -= left;
            left = 0;
        }
        assert(j.level[id] == next && j.xp[id] == left);
        assert(e.earned == earned && e.leveled == (next != lv));
        j.firstGrass = false;
        j.safeSteps = roll % 4;
        j.grassSteps = j.safeSteps ? 0 : roll % 6;
        assert(writeSave(0, j, revision) == WriteSave::Saved);
        Journey saved;
        SaveRevision check;
        assert(readSave(0, saved, &check) == ReadSave::Loaded);
        assert(!std::memcmp(check.bytes, revision.bytes, sizeof(check.bytes)));
        assert(saved.x == j.x && saved.y == j.y && saved.lead == id);
        assert(!saved.firstGrass && saved.safeSteps == j.safeSteps && saved.grassSteps == j.grassSteps);
        assert(!std::memcmp(saved.level, j.level, Count) && !std::memcmp(saved.xp, j.xp, Count));
    }
    std::printf("Progression and save round trips passed, %u combinations (%u catches, %u victories)\n",
                captures + wins, captures, wins);
}

