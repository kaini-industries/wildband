// Run the production game, framebuffer and wire protocol on two local boards.
// Only the hardware changes. The peers have separate inbound queues and clocks.
#include "game.h"
#include <cardgfx_hal.h>
#include <cstring>
#include <cstdlib>
#if defined(__EMSCRIPTEN__)
#include "online.h"
#include <emscripten.h>
#include "screen_text.h"
#include "story.h"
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
uint8_t snapshot[wb::SnapshotBytes];
#endif
}

#if defined(__EMSCRIPTEN__)
const char* wb::Game::browserTrailAction() const {
    const bool preview = page_ == Page::Challenge;
    if (match_.stage == circuit::Stages && (preview || (mode_ == Story && overlay_ == Overlay::Quit))) {
        static char warning[96];
        std::snprintf(warning,sizeof warning,"Win streak %d. Best %d. %s",trip_.streak,trip_.best,
                      preview ? "Leaving the battle ends your streak." : "Leaving ends your streak.");
        return warning;
    }
    if (page_==Page::Map) {
        const auto entry=screen::mapEntry(trip_,cursor_);
        return entry.action ? entry.action : "";
    }
    if (page_!=Page::World || approaching_) return "";
    const char* verb=worldAction();
    if (!verb) return "";
    const int trainer=world::trainer(trip_.x,trip_.y);
    const int box=world::cache(trip_.x,trip_.y);
    if (trainer<0 && box<0) return verb;
    static char action[48];
    if (trainer>=0) {
        Journey view=trip_;
        if (trainer!=story::LastTrainer || trip_.circuit!=circuit::Stages) view.circuit=trainer;
        std::snprintf(action,sizeof action,"%s %s",verb,circuit::next(view).name);
    } else std::snprintf(action,sizeof action,"%s %s",verb,story::boxes[box].name);
    return action;
}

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

// The numbered controls and the live selection share the same preview.
const char* wb::Game::browserPreview(int choice) const {
    if (covered() || animation_ || choice < 0 || choice >= Count) return "";
    static char preview[96];
    switch (page_) {
    case Page::Rival: return choice<3 ? screen::rivalTips[choice] : "";
    case Page::Starter: return screen::starterTraits[choice];
    case Page::Team: {
        const auto& partner=species(choice);
        const char* sky=screen::forecasts[int(partner.affinity)];
        if (pickingReserve_ && choice==ours_.lead) return sky;
        std::snprintf(preview,sizeof preview,"%s. %s.",sky,partner.trait);
        return preview;
    }
    case Page::Pack: {
        const char* sky=screen::forecasts[int(species(choice).affinity)];
        const int level=trip_.level[choice];
        if (!level) {
            std::snprintf(preview,sizeof preview,"%s. Look in %s.",sky,screen::habitat(choice));
            return preview;
        }
        const int goal=xpGoal(level);
        char progress[24]="Max level.";
        if (goal) std::snprintf(progress,sizeof progress,"XP %d of %d.",trip_.xp[choice],goal);
        std::snprintf(preview,sizeof preview,"Level %d%s. %d HP. %s. %s",
                      level,choice==trip_.lead ? ", lead" : "",maxHP(level),sky,progress);
        return preview;
    }
    case Page::Battle: {
        if (choice>=4 || !legal(state_,side_,Action(choice))) return "";
        const auto move=Action(choice);
        const auto& us=state_.team[side_];
        if (move==Action::Guard)
            return screen::guardCharges(us) ? "Blocks up to 6 damage. Adds 1 charge." : "Blocks up to 6 damage.";
        if (move==Action::Relay) {
            std::snprintf(preview,sizeof preview,"Switch to %s before hits.",species(us.id[1-us.active]).name);
            return preview;
        }
        const char* charge=move==Action::Burst ? "Uses 2 charges." :
                           us.charge==2 ? "Full charge. Burst ready." : "Adds 1 charge.";
        std::snprintf(preview,sizeof preview,"%d damage. %s",power(state_,side_,move),charge);
        return preview;
    }
    case Page::Wild: {
        if (choice>=4) return "";
        const auto move=WildMove(choice);
        const int hit=available(trip_,foe_,move) ? damage(trip_,foe_,move) : 0;
        preview[0]=0;
        if (hit) std::snprintf(preview,sizeof preview,"%d damage.",hit);
        if (choice==cursor_) {
            char line[48];
            const auto prompt=screen::wildPrompt(trip_,foe_,move,hit,line);
            if (std::strcmp(prompt.text,browserRestriction(choice))!=0) {
                const auto used=std::strlen(preview);
                std::snprintf(preview+used,sizeof preview-used,"%s%s",hit ? " " : "",prompt.text);
            }
        }
        return preview;
    }
    default: return "";
    }
}

// Keep the adventure's save state alongside the current screen and any
// short-lived trail notice. The title and confirmation prompts have their
// own actions. Unrelated CPU and link battles never save a journey.
const char* wb::Game::browserStatus() const {
    const char* page = browserPageStatus();
    if (page_ == Page::SaveWarning || (page_ < Page::World &&
        !(page_ == Page::Battle && mode_ == Story))) return page;
    const char* warning = trailSaveNotice();
    const char* notice = showingNotice() ? notice_ : nullptr;
    if (notice && warning && !std::strcmp(notice,warning)) notice = nullptr;
    if (!notice && !warning) return page;
    const char* advice = "";
    switch (write_) {
    case WriteSave::Saved:
        if (warning && dirty_) advice = " Changes pending.";
        break;
    case WriteSave::Partial:
        if (dirty_) warning = "One copy left. Changes pending. P to save.";
        break;
    case WriteSave::Conflict: advice = " Unsaved changes may be lost."; break;
    case WriteSave::Missing: case WriteSave::Damaged: case WriteSave::BackupOnly:
        advice = " Press P on the trail to restore. Export save before closing."; break;
    case WriteSave::Offline: case WriteSave::Newer:
        advice = " Export save before closing."; break;
    case WriteSave::ReadError: case WriteSave::WriteError: case WriteSave::Busy:
        warning = write_ == WriteSave::ReadError ? "Read failed. Save unverified." :
                  write_ == WriteSave::WriteError ? "Write failed." : "Save skipped.";
        advice = " Press P on the trail to retry. Export save before closing."; break;
    }
    static char status[768];
    const auto len = std::strlen(page);
    const char* separator = len && std::strchr(".?!",page[len-1]) ? " " : ". ";
    std::snprintf(status,sizeof status,"%s%s%s%s%s%s",page,separator,notice ? notice : "",
                  notice && warning ? " " : "",warning ? warning : "",advice);
    return status;
}

const char* wb::Game::browserPageStatus() const {
    static char line[512];
    if (overlay_ == Overlay::Flee) return "Flee this encounter?";
    if (overlay_ == Overlay::Quit) {
        if (mode_ == Online) return "Leave this battle? Enter closes the room for both players. K to stay.";
        const char* warning = browserTrailAction();
        if (!*warning) return "Leave this battle?";
        std::snprintf(line,sizeof line,"Leave this battle? %s Enter leaves. Press K to stay.",warning);
        return line;
    }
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
    case Page::Home:
        if (write_ == WriteSave::Partial) return "Title. One copy saved. Continue, then press P to repair";
        if (saveFailed()) return "Title. Unsaved game in memory. Export save before closing";
        if (saved_ == ReadSave::Recovered && !revision_.legacy)
            return "Title. One copy left. Continue, then press P to repair";
        return "Title";
    case Page::Rival: return "CPU difficulty";
    case Page::Team:
        if (pickingReserve_)
            std::snprintf(line,sizeof line,"Choose reserve. Lead %s",species(ours_.lead).name);
        else if (mode_ == Online)
            std::snprintf(line,sizeof line,"Choose lead. Online %s",side_ ? "guest" : "host");
        else
            std::snprintf(line,sizeof line,"Choose lead. %s",
                          mode_==Cpu ? screen::ranks[int(skill_)] : mode_==Host ? "Host" : "Join");
        return line;
    case Page::Guide: {
        const auto& g = screen::guide[guide_];
        std::snprintf(line,sizeof line,"Guide. %s. %s %s %s %s %s %s Enter %s. A previous. K back.",
                      g[0],g[1],g[2],g[3],g[4],g[5],g[6],guide_==4 ? "done" : "next");
        return line;
    }
    case Page::Lobby: {
        if (mode_ == Online) {
            std::snprintf(line,sizeof line,"Online %s. Team ready. Lead %s, reserve %s. "
                          "Waiting for your rival. K to leave the room.",
                          side_ ? "guest" : "host",species(ours_.lead).name,species(ours_.reserve).name);
            return line;
        }
        const auto phase = link_.phase();
        const bool confirm = phase == Phase::Confirm;
        if (!confirm && phase != Phase::Waiting && !link_.starting())
            return mode_ == Host ? "Host battle. On air. Friend picks Join battle. Back to cancel."
                                 : "Join battle. Listening. Friend picks Host battle. Back to cancel.";
        const char* prompt = confirm ? "Compare both screens. Press Enter only if the codes match." :
                             link_.interrupted() ? "You confirmed. Link interrupted." :
                             link_.preparing() || link_.starting() ? "Both confirmed. Syncing battle." :
                             "You confirmed. Waiting for confirmation from your rival.";
        const auto* code = link_.code();
        std::snprintf(line,sizeof line,"%s battle. Code %c %c %c %c %c %c. %s Back to cancel.",
                      mode_ == Host ? "Host" : "Join",code[0],code[1],code[2],code[3],code[4],code[5],prompt);
        return line;
    }
    case Page::Battle: {
        if (animation_) return "Resolving moves";
        if (radioUp_ && link_.interrupted()) return "Link interrupted";
        if (moveLocked()) return "Move locked. Waiting for rival";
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
    case Page::Prize: case Page::Result: {
        const auto hp = [](const Team& t){ return t.hp[0]+t.hp[1]; };
        const int scores[] = {hp(state_.team[0]),hp(state_.team[1])};
        const bool paired = mode_ == Host || mode_ == Join;
        const bool pending = resultPending();
        const char* outcome = pending ? "Checking result" : state_.result == Result::Draw ? "Draw" :
                              (state_.result == Result::HostWin) == (side_ == 0) ? "Victory" : "Defeat";
        if (paired)
            std::snprintf(line,sizeof line,"%s. Host %d HP%s. Guest %d HP%s.",outcome,
                          scores[0],side_ == 0 ? " (you)" : "",scores[1],side_ == 1 ? " (you)" : "");
        else
            std::snprintf(line,sizeof line,"%s. You %d HP. Rival %d HP.",outcome,scores[side_],scores[1-side_]);
        const auto used = std::strlen(line);
        if (pending)
            std::snprintf(line+used,sizeof line-used," %s. Back to leave without confirmation.",
                          link_.interrupted() ? "Link interrupted" : "Waiting for rival");
        else {
            const char* prompt = paired ? " Compare scores. Replay if scores differ or are missing." : "";
            if (mode_ == Online)
                prompt = onlineLocked_ ? " Waiting for a rematch. K to leave the room."
                                       : " Enter requests a rematch with the same teams. K to leave the room.";
            std::snprintf(line+used,sizeof line-used," Turn %d. %s.%s",state_.turn-1,
                          scores[0] && scores[1] ? "HP decision" : "Knockout",prompt);
        }
        return line;
    }
    case Page::Error: return problem_;
    case Page::Starter: return "Choose starter";
    case Page::World: {
        const int x=trip_.x, y=trip_.y, dest=destination();
        // Like world::guide, accept any grass patch for the first catch.
        const int step=dest==story::Grass && world::wild(x,y) ? -1 : world::nextStep(x,y,dest);
        constexpr const char* arrows[]={"Gold arrow down. ","Gold arrow left. ","Gold arrow right. ","Gold arrow up. "};
        const char* task=goal();
        const char* action=browserTrailAction();
        std::snprintf(line,sizeof line,"%s. Column %d, row %d. %s%s%s",
                      world::area(x,y),x+1,y+1,step<0 ? "" : arrows[step],task,std::strchr(task,'!') ? "" : ".");
        const auto used=std::strlen(line);
        if (approaching_) std::snprintf(line+used,sizeof line-used," Something stirs in the grass!");
        else if (*action && !std::strstr(task,"ENTER "))
            std::snprintf(line+used,sizeof line-used," Enter %s.",action);
        return line;
    }
    case Page::Pack:
        std::snprintf(line,sizeof line,"Team. %d of %d caught",caught(trip_),Count);
        return line;
    case Page::TrailMenu: return "Trail menu";
    case Page::Wild: {
        if (animation_) return "Resolving move";
        const int odds = chance(trip_,foe_);
        std::snprintf(line,sizeof line,"Wild %s, %d HP. You have %d HP, %d charge. Catch chance %d percent%s",
                      species(foe_.id).name,foe_.hp,foe_.playerHP,foe_.charge,odds,
                      odds==100 ? ". Sure catch!" : foe_.turn%3==0 ? ". Heavy hit!" : "");
        return line;
    }
    case Page::Reward: return foe_.log;
    case Page::SaveWarning: {
        const auto prompt = savePrompt();
        std::snprintf(line,sizeof line,"%s%s %s %s %s Enter %s. K %s.",
                      prompt.title, std::strchr(prompt.title,'?') ? "" : ".",
                      prompt.detail,prompt.reason,prompt.question,
                      prompt.enter,prompt.back ? prompt.back : prompt.enter);
        return line;
    }
    case Page::Map: {
        const auto entry=screen::mapEntry(trip_,cursor_);
        if (trip_.circuit==circuit::Stages) std::snprintf(line,sizeof line,"Map. On air");
        else std::snprintf(line,sizeof line,"Map. %d of 8 signals",trip_.circuit);
        // The controls already announce the reason a locked flag is unavailable.
        if (entry.action) {
            const auto used=std::strlen(line);
            std::snprintf(line+used,sizeof line-used,". %s%s%s Enter %s",
                          entry.detail,std::strchr(entry.detail,'.') ? "" : ".",
                          entry.tuned ? " Already tuned." : "",entry.action);
        }
        return line;
    }
    case Page::Challenge:
        std::snprintf(line,sizeof line,"%s. %s. Your team. %s and %s. Rival team. %s and %s. %s.",
                      match_.name, !canAssist() ? "Tower encore" :
                      assist_ ? "Assist on. Full charge, foes 14 HP" : "Assist off",
                      species(trip_.lead).name,species(reserve_).name,
                      species(match_.foe.lead).name,species(match_.foe.reserve).name,
                      screen::forecasts[int(match_.sky)]);
        if (!canAssist()) {
            const auto used = std::strlen(line);
            std::snprintf(line+used,sizeof line-used," %s Press K now to go back safely.",browserTrailAction());
        }
        return line;
    case Page::Tune: {
        const auto& box = story::boxes[box_];
        if (!lamps()) {
            std::snprintf(line,sizeof line,"Signal box tuned. %s. All %d lamps on. %s Upgrade active. Enter or K returns to the trail.",
                          box.name,box_+4,box.perk);
            return line;
        }
        std::snprintf(line,sizeof line,"Signal box. %s. Lamps",box.name);
        for (int n=0;n<lamps();++n) {
            const auto used = std::strlen(line);
            std::snprintf(line+used,sizeof line-used," %d %s%s",n+1,lights_&(1<<n) ? "on" : "off",
                          n+1==lamps() ? "." : ",");
        }
        const auto used = std::strlen(line);
        std::snprintf(line+used,sizeof line-used," Light every lamp. 1 to %d selects a switch. "
                      "Enter flips it and its neighbors. I selects a hint. K exits.",lamps());
        return line;
    }
    case Page::Journal: {
        const auto entry = screen::journalEntry(trip_,cursor_);
        const bool replay = cursor_==5 && entry.complete();
        std::snprintf(line,sizeof line,"Journal. Page %d of 6. %s. %d of %d.%s %s ",
                      cursor_+1,entry.title,std::min(entry.score,entry.goal),entry.goal,
                      entry.complete() ? " Complete." : "",entry.text);
        if (cursor_==2) {
            for (int n=0;n<Count;++n) if (trip_.level[n]) {
                const auto used = std::strlen(line);
                std::snprintf(line+used,sizeof line-used,"%s caught. ",species(n).name);
            }
        }
        const auto used = std::strlen(line);
        if (replay)
            std::snprintf(line+used,sizeof line-used,"Tower encore. Win streak %d. Best %d. "
                          "Enter replays the ending. 1 to 6 changes pages. K opens the map.",trip_.streak,trip_.best);
        else
            std::snprintf(line+used,sizeof line-used,"%s Enter returns to the trail. "
                          "1 to 6 changes pages. K opens the map.",entry.tip);
        return line;
    }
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
EMSCRIPTEN_KEEPALIVE const char* wb_trail_action(int i) { return games[i&1]->browserTrailAction(); }
EMSCRIPTEN_KEEPALIVE int wb_notice(int i) { return games[i&1]->showingNotice(); }
EMSCRIPTEN_KEEPALIVE int wb_can_continue(int i) { return wb::caught(games[i&1]->journey()) != 0; }
EMSCRIPTEN_KEEPALIVE const char* wb_save_action(int i,int confirm) {
    const auto prompt = games[i&1]->savePrompt();
    return confirm || !prompt.back ? prompt.enter : prompt.back;
}
EMSCRIPTEN_KEEPALIVE int wb_preparing(int i) { return games[i&1]->link().preparing(); }
EMSCRIPTEN_KEEPALIVE const char* wb_restriction(int i,int choice) { return games[i&1]->browserRestriction(choice); }
EMSCRIPTEN_KEEPALIVE const char* wb_preview(int i,int choice) { return games[i&1]->browserPreview(choice); }
EMSCRIPTEN_KEEPALIVE int wb_assisting(int i) { return games[i&1]->assisting(); }
EMSCRIPTEN_KEEPALIVE int wb_export(int i) { return int(games[i&1]->exportJourney(transfer)); }
EMSCRIPTEN_KEEPALIVE int wb_pending_save(int i) { return int(games[i&1]->pendingSave()); }
EMSCRIPTEN_KEEPALIVE int wb_reload_save(int i) { return games[i&1]->reloadJourney(); }
EMSCRIPTEN_KEEPALIVE int wb_import(int i, int mode) {
    return int(games[i&1]->importJourney(transfer, mode == 1 || mode == 2, mode == 2));
}
EMSCRIPTEN_KEEPALIVE int wb_online_begin(int side) { return games[0]->onlineBegin(side); }
EMSCRIPTEN_KEEPALIVE void wb_online_end() { games[0]->onlineEnd(); }
EMSCRIPTEN_KEEPALIVE int wb_online_event() { return int(games[0]->takeOnlineEvent()); }
EMSCRIPTEN_KEEPALIVE int wb_online_value() { return games[0]->onlineValue(); }
EMSCRIPTEN_KEEPALIVE int wb_online_ready(int lead, int reserve) {
    if (lead < 0 || lead >= wb::Count || reserve < 0 || reserve >= wb::Count) return false;
    return games[0]->onlineReady({uint8_t(lead), uint8_t(reserve)});
}
EMSCRIPTEN_KEEPALIVE uint8_t* wb_online_data() { return snapshot; }
EMSCRIPTEN_KEEPALIVE int wb_online_sync(int match, int hostMove, int guestMove, int locked) {
    wb::State s;
    return wb::readSnapshot(s, snapshot) &&
           games[0]->onlineSync(match, s, hostMove, guestMove, locked != 0);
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
#if defined(__EMSCRIPTEN__)
    if (game.onlineWaiting()) return 1;
#endif
    if (game.page() == wb::Page::Battle) {
        if (game.moveLocked()) return 2;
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
