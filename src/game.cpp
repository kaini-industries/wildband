#include "game.h"
#include <cardgfx_input.h>

namespace wb {
namespace K = CardGFX::Key;
Game::Game(Device& d, uint32_t seed, uint8_t saveSlot)
    : device_(d), link_(d), rng_(seed ? seed : 1), slot_(saveSlot) {
    saved_ = readSave(slot_, trip_, &revision_);
}

uint32_t Game::random() {
    // Only for solo play. Link uses independent radio entropy.
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return rng_;
}

void Game::go(Page page, uint8_t focus) {
    page_ = page;
    cursor_ = focus;
    overlay_ = Overlay::None;
    animation_ = false;
    gated_ = true; // the rest of this poll's keys belong to the old screen
}

void Game::stop() {
    if (!radioUp_) return;
    link_.leave();
    device_.close();
    radioUp_ = false;
}

void Game::home() {
#if defined(__EMSCRIPTEN__)
    if (mode_ == Online) {
        onlineEnd();
        onlineEvent_ = OnlineEvent::Leave;
        return;
    }
#endif
    stop();
    go(Page::Home, 1+uint8_t(mode_));
}

#if defined(__EMSCRIPTEN__)
bool Game::onlineBegin(int side) {
    if (page_ != Page::Home || side < 0 || side > 1) return false;
    mode_ = Online;
    side_ = uint8_t(side);
    pickingReserve_ = onlineLocked_ = false;
    onlineMatch_ = 0;
    onlineEvent_ = OnlineEvent::None;
    onlineTransition_ = true;
    go(Page::Team, ours_.lead);
    return true;
}

void Game::onlineEnd() {
    if (mode_ != Online) return;
    mode_ = Cpu;
    onlineEvent_ = OnlineEvent::None;
    onlineTransition_ = true;
    go(Page::Home);
}

Game::OnlineEvent Game::takeOnlineEvent() {
    const auto command = onlineEvent_;
    onlineEvent_ = OnlineEvent::None;
    return command;
}

bool Game::onlineReady(Pair team) {
    if (mode_ != Online || onlineMatch_ || !valid(team)) return false;
    if (page_ != Page::Lobby) {
        onlineTransition_ = true;
        go(Page::Lobby);
    }
    ours_ = team;
    return true;
}

bool Game::onlineSync(int match, const State& next, int hostMove, int guestMove, bool locked) {
    if (mode_ != Online || match < 1 || match < onlineMatch_) return false;
    if (match != onlineMatch_ || next.turn > state_.turn + 1) {
        // Initial join, both accepted a rematch, or resuming after missed
        // turns. A snapshot doesn't require replaying past animations.
        onlineMatch_ = match;
        ours_ = {next.team[side_].id[0], next.team[side_].id[1]};
        before_ = state_ = next;
        if (before_.turn > 1) --before_.turn; // result screen weather
        go(next.result == Result::Playing ? Page::Battle : Page::Result);
        onlineTransition_ = true;
    } else if (next.turn == state_.turn + 1) {
        if (hostMove < 0 || hostMove > int(Action::Relay) ||
            guestMove < 0 || guestMove > int(Action::Relay)) return false;
        // Only animate a matching transition. Both clients use the same
        // resolver as the referee, regardless of which team is on the left.
        State expected = state_;
        if (!resolve(expected, Action(hostMove), Action(guestMove)) ||
            stateHash(expected) != stateHash(next)) return false;
        showTurn(next, Action(hostMove), Action(guestMove));
    } else if (next.turn != state_.turn || stateHash(next) != stateHash(state_)) {
        return false;
    }
    // Presence updates and duplicate snapshots must not restart animations
    // or steal input. Only the local lock affects which controls are enabled.
    if (onlineLocked_ != locked) onlineTransition_ = true;
    onlineLocked_ = locked;
    return true;
}
#endif

void Game::start(bool rematch) {
    stop();
#if defined(__EMSCRIPTEN__)
    if (mode_ == Online) {
        onlineValue_ = ours_.lead + 8 * ours_.reserve;
        onlineEvent_ = OnlineEvent::Team;
        go(Page::Lobby);
        return;
    }
#endif
    if (mode_ == Cpu) {
        if (!rematch) {
            opponent_.lead = random() % Count;
            opponent_.reserve = (opponent_.lead + 1 + random() % (Count - 1)) % Count;
        }
        side_ = 0;
        state_ = startBattle(ours_, opponent_, Weather(random() % 3));
        bot_ = choose(state_, 1, skill_, random());
        go(Page::Battle);
    } else {
        missingScore_ = false;
        if (!device_.open()) {
            problem_ = "Radio unavailable";
            go(Page::Error);
            return;
        }
        radioUp_ = true;
        link_.begin(mode_ == Host, ours_, now_);
        go(Page::Lobby);
    }
}

void Game::showTurn(const State& next, Action a, Action b) {
    before_ = state_;
    state_ = next;
    moves_[0] = a;
    moves_[1] = b;
    animatedAt_ = now_;
    animation_ = gated_ = true;
    overlay_ = Overlay::None;
    cursor_ = 0;
}

void Game::commit() {
    auto action = Action(cursor_);
    if (!legal(state_, side_, action)) return;
#if defined(__EMSCRIPTEN__)
    if (mode_ == Online) {
        onlineValue_ = cursor_;
        onlineEvent_ = OnlineEvent::Move;
        onlineLocked_ = gated_ = true;
        return;
    }
#endif
    if (mode_ == Cpu || mode_ == Story) {
        State next = state_;
        if (resolve(next, action, bot_)) {
            showTurn(next, action, bot_);
            if (mode_ == Story && next.result != Result::Playing) settleStory();
        }
    } else if (link_.pick(action)) gated_ = true;
}

void Game::tick(uint32_t now) {
    now_ = now;
    gated_ = false;
#if defined(__EMSCRIPTEN__)
    // A WebSocket callback may have changed controls since the last draw.
    gated_ = onlineTransition_;
    onlineTransition_ = false;
#endif
    if (page_ == Page::World && approaching_ && now_ - moved_ >= 210) beginWild();
    if (notice_ && now_ - noticeAt_ >= 2700) notice_ = nullptr;
    if (page_ == Page::Wild && animation_) {
        if (now_ - animatedAt_ >= 1040) {
            animation_ = false;
            gated_ = true;
            if (foe_.result != WildResult::Playing) go(Page::Reward);
            else cursor_ = chance(trip_,foe_) == 100 ? 3 : 0;
        }
        return;
    }
    if (radioUp_) {
        const auto old = link_.phase();
        const bool wasInterrupted = link_.interrupted();
        const bool wasStarting = link_.starting(), wasPending = resultPending();
        link_.tick(now);
        const auto phase = link_.phase();
        // A recovery can restore the move grid without a phase change. Keys
        // polled while the reconnect screen was visible cannot pick a move.
        if (old != phase || wasInterrupted != link_.interrupted() ||
            wasStarting != link_.starting() || wasPending != resultPending()) gated_ = true;
        if (phase == Phase::Failed) {
            problem_ = link_.error();
            missingScore_ = page_ == Page::Battle && old != Phase::Finished;
            stop();
            // Keep a locally completed score available for comparison
            // even if we never received the rival's final confirmation.
            go(old == Phase::Finished ? Page::Result : Page::Error);
        } else if (link_.choosing() || phase == Phase::Finished) {
            if (page_ == Page::Lobby) {
                state_ = link_.state();
                side_ = link_.side();
                go(Page::Battle);
            } else if (page_ == Page::Battle && state_.turn != link_.state().turn) {
                showTurn(link_.state(), link_.last(0), link_.last(1));
            }
        }
    }
    if (animation_ && now_ - animatedAt_ >= 1650) {
        animation_ = false;
        gated_ = true;
        if (state_.result != Result::Playing) go(mode_ == Story ? Page::Prize : Page::Result);
        else if (mode_ == Story) bot_ = circuit::think(match_, state_, random());
        else if (mode_ == Cpu) bot_ = choose(state_, 1, skill_, random());
    }
}

void Game::handleKey(uint8_t k, bool held) {
    if (gated_ || approaching_) return;
    if (k >= 'A' && k <= 'Z') k += 'a' - 'A';
    const bool ok = k == K::ENTER || k == 'l' || k == ' ';
    const bool back = k == K::ESCAPE || k == K::BACKSPACE || k == 'k' || k == 96;
    const bool up = k == K::UP || k == ';' || k == 'w' || k == 'e';
    const bool down = k == K::DOWN || k == '.' || k == 's';
    const bool left = k == K::LEFT || k == ',' || k == 'a';
    const bool right = k == K::RIGHT || k == '/' || k == 'd';
    if (held && (page_ != Page::World || now_ - moved_ < 105 || !(up || down || left || right))) return;
    const bool info = k == 'i' || k == 'h';
    if (overlay_ != Overlay::None) {
        if (overlay_ == Overlay::Quit && (ok || k == 'y')) {
            if (mode_ == Story) leaveStory();
            else home();
            return;
        }
        if (overlay_ == Overlay::Flee && (ok || k == 'y')) {
            trip_.safeSteps = 3;
            dirty_ = true;
            checkpoint();
            toWorld("Escaped. Your team recovered.");
            return;
        }
        if (back || info || ok || k == 'n') {
            gated_ = true;
            overlay_ = Overlay::None;
        }
        return;
    }
    if (animation_) return;
    const auto grid = [&](int cols, int rows) {
        const int count = cols * rows;
        if (k >= '1' && k < '1' + count) cursor_ = k - '1';
        else if (left || right) cursor_ = (cursor_ + (left ? count - 1 : 1)) % count;
        else if (up || down) {
            const int step = rows == 1 ? 1 : cols;
            cursor_ = (cursor_ + (up ? count - step : step)) % count;
        }
    };
    switch (page_) {
    case Page::Home:
        grid(2,2);
        if (info) {
            guide_ = 0;
            guideReturn_ = cursor_;
            go(Page::Guide);
        } else if (ok && !cursor_) {
            enterTrail();
        } else if (ok) {
            mode_ = Mode(cursor_-1);
            pickingReserve_ = false;
            if (mode_ == Cpu) go(Page::Rival, uint8_t(skill_));
            else go(Page::Team, ours_.lead);
        }
        break;
    case Page::Guide:
        if (ok || right || down || left || up) gated_ = true;
        if (back || (ok && guide_ == 4)) go(Page::Home, guideReturn_);
        else if (ok || right || down) guide_ = (guide_ + 1) % 5;
        else if (left || up) guide_ = (guide_ + 4) % 5;
        break;
    case Page::SaveWarning:
        if (back || ok) saveWarning(ok);
        break;
    case Page::Starter:
        grid(3,2);
        if (back) go(Page::Home);
        else if (ok) newTrip();
        break;
    case Page::World:
        if (back) go(Page::TrailMenu);
        else if (k == 'm') go(Page::Map,tracking_);
        else if (k == 'j') go(Page::Journal);
        else if (info || k == 't') go(Page::Pack,trip_.lead);
        else if (k=='p') manualSave(false);
        else if (ok) look();
        else if (up || down || left || right) walk(up?3:down?0:left?1:2);
        break;
    case Page::Pack:
        grid(3,2);
        if (back || info || k == 't') toWorld();
        else if (ok && trip_.level[cursor_]) {
            dirty_ |= trip_.lead != cursor_;
            trip_.lead = cursor_;
            checkpoint();
            toWorld("Lead ready for the trail.");
        }
        break;
    case Page::TrailMenu:
        grid(2,2);
        if (k == 'm') go(Page::Map,tracking_);
        else if (back || (ok && !cursor_)) toWorld();
        else if (info || k == 't' || (ok && cursor_ == 1)) go(Page::Pack,trip_.lead);
        else if (ok && cursor_ == 2) manualSave(false);
        else if (ok && cursor_ == 3) manualSave(true);
        break;
    case Page::Wild:
        grid(2,2);
        if (back) {
            gated_ = true;
            overlay_ = Overlay::Flee;
        } else if (ok) wildTurn();
        break;
    case Page::Reward:
        if (info || k == 't') go(Page::Pack,trip_.lead);
        else if (back || ok) toWorld(foe_.result==WildResult::Lost?
                "Rested at camp. Team healed.":nullptr);
        break;
    case Page::Map: case Page::Challenge: case Page::Prize:
    case Page::Tune: case Page::Journal: case Page::Chorus:
        storyKey(k, ok, back, info, (left || up) ? -1 : (right || down) ? 1 : 0);
        break;
    case Page::Rival:
        grid(3,1);
        if (back) home();
        if (ok) {
            skill_ = Skill(cursor_);
            go(Page::Team, ours_.lead);
        }
        break;
    case Page::Team:
        grid(3,2);
        if (back) {
            if (pickingReserve_) {
                pickingReserve_ = false;
                go(Page::Team, ours_.lead);
            } else if (mode_ == Cpu) go(Page::Rival, uint8_t(skill_));
            else home();
        } else if (ok && !pickingReserve_) {
            ours_.lead = cursor_;
            pickingReserve_ = true;
            go(Page::Team, (cursor_ + 1) % Count);
        } else if (ok && cursor_ != ours_.lead) {
            ours_.reserve = cursor_;
            start(false);
        }
        break;
    case Page::Lobby:
        if (back) home();
        else if (ok && link_.phase() == Phase::Confirm) {
            link_.confirm();
            gated_ = true;
        }
        break;
    case Page::Battle:
        if (back || info) {
            overlay_ = back ? Overlay::Quit : Overlay::Roster;
            gated_ = true;
        } else if (!moveLocked()) {
            grid(2,2);
            if (ok) commit();
        }
        break;
    case Page::Result:
        if (back) home();
#if defined(__EMSCRIPTEN__)
        else if (mode_ == Online) {
            if (ok && !onlineLocked_) {
                onlineEvent_ = OnlineEvent::Rematch;
                onlineLocked_ = gated_ = true;
            }
        }
#endif
        else if (resultPending()) break;
        else if (ok) start(true);
        else if (k == 't') {
            stop();
            pickingReserve_ = false;
            go(Page::Team, ours_.lead);
        }
        break;
    case Page::Error:
        if (back) home();
        else if (ok) start(true);
        break;
    }
}
} // namespace wb
