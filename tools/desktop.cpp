// Run the production game, framebuffer and wire protocol on two local boards.
// Only the hardware changes. The peers have separate inbound queues and clocks.
#include "game.h"
#include <cardgfx_hal.h>
#include <cstring>
#include <cstdlib>
#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include "screen_text.h"
#include "world.h"
#include <cstdio>
#endif

namespace CardGFX::HAL {
void pushRegion(int16_t,int16_t,uint16_t,uint16_t,const uint16_t*) {}
}

namespace {
struct LocalBoard final : wb::Device {
    struct Packet { uint8_t len, bytes[64]; } inbox[4]{};
    int head=0, count=0;
    uint8_t mac[6]={2,0,0,0,0,0};
    LocalBoard* other=nullptr;
    bool openNow=false;
    bool open() override { head=count=0; openNow=true; return true; }
    void close() override { openNow=false; }
    bool addPeer(const uint8_t* peer) override { return std::memcmp(other->mac, peer, 6)==0; }
    bool broadcast(const uint8_t* data,uint8_t len) override { return send(data,len); }
    bool send(const uint8_t* data,uint8_t len) override {
        if (len>64 || !openNow) return false;
        if (!other->openNow || other->count==4) return true;
        Packet& p=other->inbox[(other->head+other->count++)%4];
        p.len=len;
        std::memcpy(p.bytes,data,len);
        return true;
    }
    uint8_t receive(uint8_t* data,uint8_t cap,uint8_t* sender) override {
        if (!count || !openNow) return 0;
        auto& p=inbox[head];
        head=(head+1)%4;
        --count;
        if (cap<p.len) return 0;
        std::memcpy(sender,other->mac,6);
        std::memcpy(data,p.bytes,p.len);
        return p.len;
    }
};
LocalBoard boards[2];
CardGFX::Canvas screens[2];
wb::Game* games[2]{};
#if defined(__EMSCRIPTEN__)
wb::SaveRevision transfer;
#endif
}

#if defined(__EMSCRIPTEN__)
const char* wb::Game::browserRestriction(int choice) const {
    if (overlay_ != Overlay::None || animation_ || choice < 0 || choice >= Count) return "";
    switch (page_) {
    case Page::Team: return pickingReserve_ && choice == ours_.lead ? screen::leading : "";
    case Page::Pack: return trip_.level[choice] ? "" : "Not caught";
    case Page::Map: return choice == 5 && !trip_.circuit ? screen::flagLocked : "";
    case Page::Battle:
        if (link_.starting()) return "Lock waits for rival";
        if (choice < 4 && !legal(state_,side_,Action(choice))) return screen::blockedMove(Action(choice));
        return "";
    case Page::Wild:
        if (choice >= 4 || available(trip_,foe_,WildMove(choice))) return "";
        if (WildMove(choice) == WildMove::Guard) return screen::guardRecover;
        if (WildMove(choice) == WildMove::Burst) return screen::burstCharge;
        return "Already caught";
    default: return "";
    }
}

// Read by the browser immediately after an input or screen change.
const char* wb::Game::browserStatus() const {
    static char line[512];
    if (overlay_ == Overlay::Flee) return "Flee this encounter?";
    if (overlay_ == Overlay::Quit) return "Leave this battle?";
    if (overlay_ == Overlay::Roster) {
        std::snprintf(line,sizeof line,"Team details. Current damage.");
        for (int col=0;col<2;++col) {
            const int side = side_^col;
            const auto& t = state_.team[side];
            for (int j=0;j<2;++j) {
                const int slot = t.active^j;
                const auto& sp = species(t.id[slot]);
                char moves[26];
                screen::rosterMoves(state_,side,slot,moves);
                const auto used = std::strlen(line);
                std::snprintf(line+used,sizeof line-used," %s %s, %d HP, %s. %s.",
                              j ? "Reserve" : col ? "Rival team. Active" : "Your team. Active",
                              sp.name,t.hp[slot],screen::forecasts[int(sp.affinity)],moves);
            }
        }
        return line;
    }
    switch (page_) {
    case Page::Home: return caught(trip_) ? "Continue" : "New story";
    case Page::Rival: return "CPU difficulty";
    case Page::Team: return pickingReserve_ ? "Choose reserve" : "Choose lead";
    case Page::Guide: {
        const auto& g = screen::guide[guide_];
        std::snprintf(line,sizeof line,"Guide. %s. %s %s %s %s %s %s Enter %s. A previous. K back.",
                      g[0],g[1],g[2],g[3],g[4],g[5],g[6],guide_==4 ? "done" : "next");
        return line;
    }
    case Page::Lobby: return "Battle lobby";
    case Page::Battle: {
        if (animation_) return "Resolving moves";
        if (radioUp_ && link_.interrupted()) return "Link interrupted";
        if (radioUp_ && link_.locked()) return "Move locked. Waiting for rival";
        const auto& us = state_.team[side_];
        const auto& foe = state_.team[1-side_];
        const int sky = int(weather(state_));
        std::snprintf(line,sizeof line,"Turn %d. %s, %d HP, %d charge. Opponent %s, %d HP, %d charge. "
                      "%s for %d turn%s, then %s%s%s",
                      state_.turn,species(us.id[us.active]).name,us.hp[us.active],us.charge,
                      species(foe.id[foe.active]).name,foe.hp[foe.active],foe.charge,
                      screen::forecasts[sky],state_.turn%2+1,state_.turn%2 ? "s" : "",screen::forecasts[(sky+1)%3],
                      showForecast() ? ". Foe: " : "",showForecast() ? screen::actions[int(bot_)] : "");
        return line;
    }
    case Page::Prize: case Page::Result:
        if (resultPending()) return "Checking result";
        if (state_.result == Result::Draw) return "Draw";
        return (state_.result == Result::HostWin) == (side_ == 0) ? "Victory" : "Defeat";
    case Page::Error: return problem_;
    case Page::Starter: return "Choose starter";
    case Page::World:
        std::snprintf(line,sizeof line,"%s. Column %d, row %d. %s. %s",
                      world::area(trip_.x,trip_.y),trip_.x+1,trip_.y+1,goal(),notice_ ? notice_ : "");
        return line;
    case Page::Pack:
        if (!trip_.level[cursor_]) return "Team";
        std::snprintf(line,sizeof line,"Team. Level %d%s",trip_.level[cursor_],cursor_==trip_.lead ? ", lead" : "");
        return line;
    case Page::TrailMenu: return "Trail menu";
    case Page::Wild: {
        if (animation_) return "Resolving move";
        const int odds = chance(trip_,foe_);
        std::snprintf(line,sizeof line,"Wild %s, %d HP. You have %d HP, %d charge. Catch chance %d percent%s",
                      species(foe_.id).name,foe_.hp,foe_.playerHP,foe_.charge,odds,
                      odds!=100 && foe_.turn%3==0 ? ". Heavy hit!" : "");
        return line;
    }
    case Page::Reward: return foe_.log;
    case Page::SaveWarning: return saveMessage();
    case Page::Map: return "Map";
    case Page::Challenge:
        std::snprintf(line,sizeof line,"%s. %s. Your team. %s and %s. Rival team. %s and %s. %s.",
                      match_.name, !canAssist() ? "Tower encore" :
                      assist_ ? "Assist on. Full charge, foes 14 HP" : "Assist off",
                      species(trip_.lead).name,species(reserve_).name,
                      species(match_.foe.lead).name,species(match_.foe.reserve).name,
                      screen::forecasts[int(match_.sky)]);
        return line;
    case Page::Tune: return lamps() ? "Signal box" : "Signal box tuned";
    case Page::Journal: return "Journal";
    case Page::Chorus: return "The tower is back on air";
    }
    return "";
}
#endif

extern "C" {
void wb_init(uint32_t seed) {
    for (int i=0;i<2;++i) {
        if (games[i]) continue;
        boards[i].mac[5]=i+1;
        boards[i].other=&boards[1-i];
        if (!screens[i].create(240,135)) std::abort();
        games[i]=new wb::Game(boards[i],seed+i, i);
    }
}
int wb_save(int i) { return games[i&1]->checkpoint(); }
int wb_dirty(int i) { return games[i&1]->dirty(); }
#if defined(__EMSCRIPTEN__)
EMSCRIPTEN_KEEPALIVE uint8_t* wb_transfer() { return transfer.bytes; }
EMSCRIPTEN_KEEPALIVE const char* wb_status(int i) { return games[i&1]->browserStatus(); }
EMSCRIPTEN_KEEPALIVE const char* wb_restriction(int i,int choice) { return games[i&1]->browserRestriction(choice); }
EMSCRIPTEN_KEEPALIVE int wb_assisting(int i) { return games[i&1]->assisting(); }
EMSCRIPTEN_KEEPALIVE int wb_export(int i) { return int(games[i&1]->exportJourney(transfer)); }
EMSCRIPTEN_KEEPALIVE int wb_pending_save(int i) { return int(games[i&1]->pendingSave()); }
EMSCRIPTEN_KEEPALIVE int wb_reload_save(int i) { return games[i&1]->reloadJourney(); }
EMSCRIPTEN_KEEPALIVE int wb_import(int i, int mode) {
    return int(games[i&1]->importJourney(transfer, mode == 1 || mode == 2, mode == 2));
}
#endif
void wb_skipped(int i) { games[i&1]->saveSkipped(); }
int wb_gated(int i) { return games[i&1]->inputGated(); }
int wb_page(int i) { return int(games[i&1]->page()); }
int wb_overlay(int i) { return int(games[i&1]->overlay()); }
int wb_selected(int i) { return games[i&1]->selected(); }
// Control availability for the currently displayed frame (see play.html).
int wb_waiting(int i) {
    const auto& game = *games[i&1];
    if (game.animating()) return 3;
    if (game.page() == wb::Page::Battle) {
        if (game.link().locked() || game.link().interrupted()) return 2;
        if (game.link().starting()) return 1;
    }
    return game.resultPending() ? 1 : 0;
}
int wb_lamps(int i) { return games[i&1]->lamps(); }
int wb_assist(int i) { return games[i&1]->canAssist(); }
int wb_swap(int i) { return games[i&1]->canSwap(); }
uint16_t* wb_frame(int i,uint32_t now,int key) {
    i&=1;
    auto& game=*games[i];
    game.tick(now);
    if (key) game.key(key);
    game.draw(screens[i]);
    return screens[i].buffer();
}
}
