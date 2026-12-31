// Run the production game, framebuffer and wire protocol on two local boards.
// Only the hardware changes. The peers have separate inbound queues and clocks.
#include "game.h"
#include <cardgfx_hal.h>
#include <cstring>
#include <cstdlib>
#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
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
// Read by the browser immediately after an input or screen change.
const char* wb::Game::browserStatus() const {
    static char line[224];
    if (overlay_ == Overlay::Flee) return "Flee this encounter?";
    if (overlay_ == Overlay::Quit) return "Leave this battle?";
    if (overlay_ == Overlay::Roster) return "Team details";
    switch (page_) {
    case Page::Home: return caught(trip_) ? "Continue" : "New story";
    case Page::Rival: return "CPU difficulty";
    case Page::Team: return pickingReserve_ ? "Choose reserve" : "Choose lead";
    case Page::Guide: return "Guide";
    case Page::Lobby: return "Battle lobby";
    case Page::Battle: {
        const auto& us = state_.team[side_];
        const auto& foe = state_.team[1-side_];
        std::snprintf(line,sizeof line,"Turn %d. %s, %d HP, %d charge. Opponent %s, %d HP.",
                      state_.turn,species(us.id[us.active]).name,us.hp[us.active],us.charge,
                      species(foe.id[foe.active]).name,foe.hp[foe.active]);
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
        if (!trip_.level[cursor_]) return "Team. Not caught";
        std::snprintf(line,sizeof line,"Team. Level %d%s",trip_.level[cursor_],cursor_==trip_.lead ? ", lead" : "");
        return line;
    case Page::TrailMenu: return "Trail menu";
    case Page::Wild:
        std::snprintf(line,sizeof line,"Wild %s, %d HP. You have %d HP. Catch chance %d percent.",
                      species(foe_.id).name,foe_.hp,foe_.playerHP,chance(trip_,foe_));
        return line;
    case Page::Reward: return foe_.log;
    case Page::SaveWarning: return saveMessage();
    case Page::Map: return "Map";
    case Page::Challenge: return match_.name;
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
