#include "game.h"
#include "story.h"
#include "world.h"
#include <cstdio>
#include <algorithm>

namespace wb::story {
int target(const Journey& j, int tracking) {
    if (tracking >= 1 && tracking <= 3) return FirstBox + tracking - 1;
    if (!j.circuit && caught(j) == 1) return Grass;
    return std::min<int>(j.circuit, LastTrainer);
}

uint8_t flip(int box, int index) {
    const unsigned bit = 1u << index;
    return (bit | (bit << 1) | (bit >> 1)) & full(box);
}
static uint8_t apply(int box, uint8_t lamps, int presses) {
    for (int i=0; i<box+4; ++i)
        if (presses & (1 << i)) lamps ^= flip(box,i);
    return lamps;
}
uint8_t startPuzzle(int box) {
    return apply(box, full(box), boxes[box].switches);
}
int hint(int box, uint8_t lamps) {
    // At most 63 subsets. Pressing any key twice cancels out.
    int best = 0, fewest = box+5;
    for (int mask=1; mask<=full(box); ++mask) {
        if (apply(box, lamps, mask) != full(box)) continue;
        int flips = 0;
        for (int bits=mask; bits; bits>>=1) flips += bits & 1;
        if (flips < fewest) {
            best = mask;
            fewest = flips;
        }
    }
    for (int i=0; i<box+4; ++i) if (best & (1 << i)) return i;
    return 0;
}
} // namespace wb::story

namespace wb {
int Game::destination() const { return story::target(trip_, tracking_); }

const char* Game::goal() const {
    const int dest = destination();
    if (dest == story::Grass) {
        if (world::wild(trip_.x, trip_.y)) return "ENTER Search for a teammate";
        if (trip_.firstGrass && trip_.y == world::SpawnY) {
            if (trip_.x == world::SpawnX) return "Press D twice to reach tall grass";
            if (trip_.x == world::SpawnX+1) return "Press D again to find a creature!";
        }
        return "Find grass and catch a teammate";
    }
    if (dest >= story::FirstBox) {
        std::snprintf(mission_, sizeof mission_, "Find the %s", story::boxes[dest-story::FirstBox].name);
    } else if (trip_.circuit == circuit::Stages) {
        return "Tower encore: build a win streak";
    } else {
        const auto next = circuit::next(trip_);
        if (world::trainer(trip_.x,trip_.y) == dest) {
            std::snprintf(mission_, sizeof mission_, "%d/9  ENTER Duel %s", dest+1, next.name);
        } else if (dest == 0 && trip_.y == world::SpawnY &&
                   trip_.x >= world::SpawnX && trip_.x <= world::SpawnX+2) {
            static constexpr const char* directions[] = {"Press S to meet Pico", "Press A then S to meet Pico",
                                                         "Press A twice then S to meet Pico"};
            return directions[trip_.x-world::SpawnX];
        } else {
            std::snprintf(mission_, sizeof mission_, "%d/9  Find %s at %s", dest+1, next.name, next.place);
        }
    }
    return mission_;
}

const char* Game::interact() const {
    int id = world::trainer(trip_.x,trip_.y);
    if (id >= 0) {
        if (id == story::LastTrainer && trip_.circuit == circuit::Stages) return "Encore";
        if (id < trip_.circuit) return "Practice";
        return id == trip_.circuit ? "Duel" : "Talk";
    }
    int box = world::cache(trip_.x,trip_.y);
    if (box >= 0) return (trip_.caches & (1 << box)) ? "Inspect" : "Tune";
    return nullptr;
}

bool Game::visit() {
    const int id = world::trainer(trip_.x,trip_.y);
    if (id >= 0) {
        if (id > trip_.circuit) {
            if (!trip_.circuit) {
                // Story navigation prioritizes the first catch, but Pico
                // also accepts a challenge from a lone starter.
                toast("Pico is one step south of camp.");
                return true;
            }
            std::snprintf(trainerHint_, sizeof trainerHint_, "Beat %s first. M then 1 Story",
                          circuit::next(trip_).name);
            toast(trainerHint_);
            return true;
        }
        practice_ = id < trip_.circuit &&
                    !(id == story::LastTrainer && trip_.circuit == circuit::Stages);
        Journey view = trip_;
        if (practice_) view.circuit = id;
        match_ = circuit::next(view);
        reserve_ = circuit::team(trip_).reserve;
        assist_ = false;
        go(Page::Challenge);
        return true;
    }
    const int box = world::cache(trip_.x,trip_.y);
    if (box < 0) return false;
    box_ = box;
    lights_ = (trip_.caches & (1 << box)) ? story::full(box) : story::startPuzzle(box);
    go(Page::Tune);
    return true;
}

void Game::challenge() {
    mode_ = Story;
    side_ = 0;
    state_ = circuit::start(trip_, match_, reserve_);
    if ((trip_.caches & 4) && state_.team[0].charge < 2) ++state_.team[0].charge;
    if (assist_) {
        state_.team[0].charge = 2;
        for (auto& hp : state_.team[1].hp) hp = 14;
    }
    bot_ = circuit::think(match_, state_, random());
    go(Page::Battle);
}

void Game::settleStory() {
    prize_ = {};
    if (practice_) return;
    prize_ = circuit::finish(trip_,match_,state_);
    dirty_ = true;
    checkpoint();
}

void Game::leaveStory() {
    if (page_ == Page::Battle && !practice_ && match_.stage == circuit::Stages && trip_.streak) {
        trip_.streak = trip_.rotation = 0;
        dirty_ = true;
        checkpoint();
    }
    mode_ = Cpu;
    toWorld(saveFailed() ? saveMessage() : nullptr);
}

void Game::storyKey(uint8_t k, bool ok, bool back, bool info, int dir) {
    const auto select = [&](int count) {
        if (dir) cursor_ = (cursor_ + count + dir) % count;
        if (k >= '1' && k < '1' + count) cursor_ = k - '1';
    };
    switch (page_) {
    case Page::Map:
        if (back || k == 'm') { toWorld(); break; }
        if (info || k == 'j') { go(Page::Journal); break; }
        select(6);
        if (!ok) break;
        if (cursor_ < 4) {
            const bool tuned = cursor_ && (trip_.caches & (1 << (cursor_-1)));
            tracking_ = tuned ? 0 : cursor_;
            toWorld();
        } else {
            int x = world::SpawnX, y = world::SpawnY;
            if (cursor_ == 5) {
                if (!trip_.circuit) break;
                // Land on a safe interaction tile by a beaten trainer.
                const int id = trip_.circuit-1;
                constexpr int dx[]={0,-1,1,0}, dy[]={1,0,0,-1};
                for(int n=0;n<world::Width*world::Height;++n) {
                    const int step=world::nextStep(x,y,id);
                    if (step<0) break;
                    x+=dx[step];
                    y+=dy[step];
                }
                if (world::trainer(x,y)!=id) break;
            }
            trip_.x = x; trip_.y = y; trip_.facing = 0;
            dirty_ = true;
            checkpoint();
            toWorld(saveFailed() ? saveMessage() : nullptr);
        }
        break;
    case Page::Journal:
        if (back || info || k == 'm') go(Page::Map,tracking_);
        else {
            select(6);
            if (ok && cursor_ == 5 && trip_.circuit == circuit::Stages) go(Page::Chorus);
            else if (ok) toWorld();
        }
        break;
    case Page::Challenge:
        if (back) { leaveStory(); break; }
        if (info && canAssist()) assist_ = !assist_;
        if ((dir || k == 't') && canSwap()) {
            for (int n=0; n<Count; ++n) {
                reserve_ = (reserve_ + Count + (dir < 0 ? -1 : 1)) % Count;
                if (trip_.level[reserve_] && reserve_ != trip_.lead) break;
            }
        }
        if (ok) challenge();
        break;
    case Page::Prize:
        if (back) leaveStory();
        else if (ok) {
            if (!practice_ && match_.stage == story::LastTrainer && state_.result == Result::HostWin)
                go(Page::Chorus);
            else if (state_.result == Result::HostWin) leaveStory();
            else {
                if (match_.stage == circuit::Stages) match_ = circuit::next(trip_);
                go(Page::Challenge);
            }
        }
        break;
    case Page::Chorus:
        if (ok || back) leaveStory();
        break;
    case Page::Tune:
        if (back) { toWorld(); break; }
        if (lights_ == story::full(box_)) {
            if (ok) toWorld(saveFailed() ? saveMessage() : nullptr);
            break;
        }
        select(4+box_);
        if (info) {
            cursor_ = story::hint(box_, lights_);
            gated_ = true;
        } else if (ok) {
            lights_ ^= story::flip(box_, cursor_);
            gated_ = true;
            if (lights_ == story::full(box_)) {
                trip_.caches |= 1 << box_;
                if (tracking_ == box_ + 1) tracking_ = 0;
                dirty_ = true;
                checkpoint();
            }
        }
        break;
    default: break;
    }
}
} // namespace wb
