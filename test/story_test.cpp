// A full trip through the controller using public inputs and a cold restart.
// No encounters, rewards or map positions are injected into the save.
#include "game.h"
#include "story.h"
#include "world.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <queue>

namespace CardGFX::HAL {
void pushRegion(int16_t, int16_t, uint16_t, uint16_t, const uint16_t*) {}
}

namespace {
using namespace wb;
using save_test::storage;

struct Offline : Device {
    bool open() override { assert(false); return false; }
    void close() override { assert(false); }
    bool addPeer(const uint8_t*) override { return false; }
    bool broadcast(const uint8_t*, uint8_t) override { return false; }
    bool send(const uint8_t*, uint8_t) override { return false; }
    uint8_t receive(uint8_t*, uint8_t, uint8_t*) override { return 0; }
};

void same(const Journey& a, const Journey& b) {
    assert(a.x == b.x && a.y == b.y && a.facing == b.facing && a.steps == b.steps);
    assert(a.circuit == b.circuit && a.streak == b.streak && a.best == b.best);
    assert(a.rotation == b.rotation);
    assert(a.caches == b.caches && a.lead == b.lead);
    assert(!std::memcmp(a.level,b.level,Count) && !std::memcmp(a.xp,b.xp,Count));
    assert(a.firstGrass == b.firstGrass && a.safeSteps == b.safeSteps && a.grassSteps == b.grassSteps);
}

struct Trip {
    Offline device;
    Game g{device, 3367};
    const Journey& j = g.journey();
    uint32_t now = UINT32_MAX-500;
    void wait(uint32_t ms) { now += ms; g.tick(now); }
    void press(char c) { wait(35); g.key(c); }
    void keys(const char* s) { while (*s) press(*s++); }
    void page(Page p) const { assert(g.page() == p); }
    void move(char key) {
        const bool wild = g.page() == Page::Wild;
        if (!wild) page(Page::Battle);
        press(key);
        press('\n');
        assert(g.animating());
        wait(wild ? 1100 : 1700);
    }
    // Compare the entire label area, including any stray text after the prompt.
    void checkText(int y, const char* text, int x=-1, int end=240) const {
        CardGFX::Canvas actual, expected;
        assert(actual.create(240,135) && expected.create(240,8));
        g.draw(actual);
        expected.fill(0);
        const int start = x < 0 ? 120-expected.textWidth(text)/2 : x;
        assert(start > 0 && start+expected.textWidth(text) <= end);
        expected.drawText(start,0,text,1);
        const auto background = actual.getPixel(start-1,y);
        for (int row=0; row<8; ++row) for (int col=x<0?0:x; col<end; ++col)
            assert((actual.getPixel(col,y+row)!=background) == bool(expected.getPixel(col,row)));
    }
    void checkShortcut(const char* key, const char* label) const {
        const int width = CardGFX::Canvas().textWidth(key);
        checkText(125,key,7,7+width);
        checkText(125,label,14+width);
    }
    void shot(const char* name, Page expected) const {
        page(expected);
        CardGFX::Canvas canvas;
        assert(canvas.create(240,135));
        g.draw(canvas);
        auto file = std::fopen(name,"wb");
        assert(file && std::fwrite(canvas.buffer(),sizeof(uint16_t),240*135,file)==240*135);
        std::fclose(file);
    }
    void saved() const {
        Journey disk;
        assert(!g.dirty() && readSave(0,disk) == ReadSave::Loaded);
        same(disk,j);
    }
    void walk(int goal) {
        page(Page::World);
        for (int step=0; step<world::Width*world::Height; ++step) {
            const int d = world::nextStep(j.x,j.y,goal);
            if (d < 0) break;
            const auto before = j.steps;
            press("sadw"[d]);
            wait(250);
            page(Page::World);
            assert(j.steps == before+1 && !world::wild(j.x,j.y));
        }
        if (goal < story::FirstBox) assert(world::trainer(j.x,j.y) == goal);
        else assert(world::cache(j.x,j.y) == goal-story::FirstBox);
    }
    void capture() {
        page(Page::Wild);
        const int id = g.wild().id;
        assert(!j.level[id]);
        for (int n=0; n<24 && g.page()==Page::Wild; ++n) {
            if (chance(j,g.wild()) == 100) assert(g.selected() == 3);
            else press(g.wild().turn % 3 == 0 ? '2' : '1');
            press('\n');
            assert(g.animating());
            wait(1100);
        }
        page(Page::Reward);
        assert(g.wild().result == WildResult::Caught && j.level[id]);
        saved();
        press('\n');
    }
    void tune(int box) {
        press('m');
        page(Page::Map);
        press('2'+box);
        keys("\nm");
        assert(g.selected() == box+1 && story::target(j,g.selected()) == story::FirstBox+box);
        press('k');
        walk(story::FirstBox+box);
        press('\n');
        page(Page::Tune);
        assert(g.lamps() == box + 4);
        if (box == 0) shot("tune",Page::Tune);
        const int before = j.caches;
        keys("\nk"); // leave an unfinished puzzle and try again
        page(Page::World);
        assert(j.caches == before);
        press('\n');
        for (int i=0; i<box+4 && j.caches==before; ++i) {
            press('i');
            assert(g.selected() < box+4);
            press('\n');
            g.key('\n'); // no second press in the same frame
            page(Page::Tune);
        }
        assert(j.caches == (before | (1<<box)));
        assert(g.lamps() == 0);
        if (box == 2) shot("tuned",Page::Tune);
        saved();
        const auto writes = storage.writes;
        keys("\n\n");
        page(Page::Tune);
        assert(g.lamps() == 0);
        keys("\nm");
        page(Page::Map);
        assert(!g.selected() && storage.writes == writes);
        press('2'+box);
        keys("\nm");  // a completed upgrade returns to the story
        assert(!g.selected() && storage.writes == writes);
        press('k');
    }
    Result duel(bool lose = false) {
        page(Page::Battle);
        for (int turn=1; turn<=Limit && g.page()==Page::Battle; ++turn) {
            const State& s = g.state();
            assert(s.turn == turn && !g.animating());
            Action a = Action::Strike;
            if (lose) {
                if (legal(s,0,Action::Relay)) a = Action::Relay;
                else if (legal(s,0,Action::Guard)) a = Action::Guard;
            } else {
                a = choose(s,0,Skill::Ace,turn*13);
            }
            press('1'+int(a));
            press('\n');
            assert(g.animating());
            press('k');
            assert(!g.covered());
            wait(1700);
            g.key('\n');
            assert(!g.animating());
        }
        page(Page::Prize);
        return g.state().result;
    }
};

void puzzles() {
    // Work backwards from all lights on. Each edge costs exactly one flip.
    for (int box=0; box<3; ++box) {
        std::array<int,64> distance;
        distance.fill(-1);
        std::queue<int> pending;
        distance[story::full(box)] = 0;
        pending.push(story::full(box));
        while (!pending.empty()) {
            const int lamps = pending.front();
            pending.pop();
            for (int i=0; i<4+box; ++i) {
                const int next = lamps ^ story::flip(box,i);
                if (distance[next] >= 0) continue;
                distance[next] = distance[lamps]+1;
                pending.push(next);
            }
        }
        assert(distance[story::startPuzzle(box)] > 0);
        for (int lamps=0; lamps<=story::full(box); ++lamps) {
            if (distance[lamps]<=0) continue;
            const int i = story::hint(box,lamps);
            assert(i>=0 && i<box+4);
            assert(distance[lamps ^ story::flip(box,i)] == distance[lamps]-1);
        }
    }
}

void tracking() {
    storage = {};
    Trip t;
    t.keys("\n\n");
    const auto checkMap = [&](int target) {
        t.press('m');
        t.page(Page::Map);
        assert(t.g.selected()==target);
        t.press('k');
    };
    for (int stage=0; stage<circuit::Stages; ++stage) {
        // Every locked trainer names the next rival regardless of the marker.
        char line[40];
        std::snprintf(line,sizeof line,"Beat %s first. M then 1 Story",circuit::next(t.j).name);
        for (int rival=stage+1; rival<circuit::Stages; ++rival) {
            t.walk(rival);
            for (int target=0; target<=3; ++target) {
                t.press('m');
                t.press('1'+target);
                t.keys("\n\n");
                t.page(Page::World);
                t.checkText(125,stage ? line : "Pico is one step south of camp.");
                checkMap(target);
            }
        }
        t.keys("m2\n"); // Track the Sun coil through a loss, wins and practice.
        t.walk(stage);
        if (!stage) {
            t.keys("\n\n");
            assert(t.duel(true)==Result::GuestWin);
            t.press('k');
            checkMap(1);
        }
        t.press('\n');
        t.checkText(89,circuit::next(t.j).tip);
        t.press('i');
        t.checkText(89,"Check 'Foe' before each move.");
        t.press('\n');
        assert(t.duel()==Result::HostWin && t.j.circuit==stage+1);
        t.press('k');
        checkMap(1);
        if (!stage) {
            t.keys("\ni\n");
            assert(t.duel()==Result::HostWin && t.j.circuit==1);
            t.press('k');
            checkMap(1);
        }
    }
    // Take Sunchime to the encore in place of the loaner.
    t.keys("m5\ndd");
    t.wait(250);
    t.capture();
    t.keys("m6\n");
    checkMap(1);
    for (int attempt=0; attempt<10 && !t.j.streak; ++attempt) {
        t.keys("\n\n");
        t.duel();
        t.press('k');
        checkMap(1);
    }
    assert(t.j.streak==1 && t.j.rotation==1);
    t.walk(story::FirstBox+1);
    t.keys("\n2\n3\ni");
    assert(t.g.selected()==4); // Lake lens now needs only switch 5.
    t.keys("\n\n");
    assert(t.j.caches==2);
    checkMap(1);
    t.walk(story::FirstBox);
    t.keys("\ni\ni\n\n");
    assert(t.j.caches==3);
    checkMap(0);
}

void ownedFoe() {
    storage = {};
    Trip t;
    t.keys("\n\n");
    for (int x=world::SpawnX; x>4; --x) t.press('a');
    t.press('w');
    t.wait(250);
    assert(t.g.wild().id == 4);
    t.capture();
    t.keys("t5\nm5\ndd");
    t.wait(250);
    if (t.g.page() == Page::World) t.press('\n');
    for (int i=0; i<10 && t.g.wild().id!=3; ++i) t.keys("k\n\n");
    assert(t.j.lead == 4 && t.g.wild().id == 3 && t.j.level[3]);
    for (int i=0; i<5; ++i) t.move('1');
    const auto& e = t.g.wild();
    assert(e.turn == 6 && e.playerHP == 2 && e.hp == 5);
    assert(!available(t.j,e,WildMove::Catch));
    t.press('4');
    t.checkShortcut("3","Burst wins this turn!");
    t.press('1');
    t.checkShortcut("3","Burst wins this turn!");
    t.press('3');
    t.checkShortcut("ENTER","Burst wins this turn!");
    t.move('3');
    t.page(Page::Reward);
    assert(e.result == WildResult::Won && e.earned == 5);
}

void burstCost() {
    storage = {};
    Trip t;
    t.keys("\n4\ndd");
    t.wait(250);
    t.move('2');
    for (int i=0; i<3; ++i) t.move('4');
    const auto& e = t.g.wild();
    assert(e.id == 1 && e.hp == 20 && e.playerHP == 9 && !e.charge);
    t.press('3');
    t.checkText(125,"Burst needs 2 charges. Strike adds 1.");
    t.move('1');
    // A second Strike here would lose. The warning takes priority over cost.
    t.press('3');
    t.checkShortcut("2","Guard blocks a lethal hit.");
    t.move('2');
    assert(e.charge == 1);
    t.press('3');
    t.checkText(125,"Burst needs 2 charges. Strike adds 1.");
    t.move('1');
    t.move('1');
    assert(chance(t.j,e) == 100);
    t.move('4');
    assert(e.result == WildResult::Caught && e.earned == 8);
}

void guardCharge() {
    for (bool story : {false,true}) {
        storage = {};
        Trip t;
        if (story) {
            t.keys("\n5\n");
            t.walk(0);
            t.keys("\ni\n"); // Assist starts Puddle at full charge against Pico.
        } else {
            t.keys("2\n\n5\n1\n");
            t.move('1');
            t.press('2');
            t.checkText(125,"Block 6, +1",4,110);
            t.move('1');
        }
        const auto& us = t.g.state().team[0];
        assert(us.id[us.active] == 4 && us.charge == 2);
        t.press('2');
        t.checkText(125,"Block 6",4,110);
        t.move('2');
        assert(us.charge == 2);
        t.press('2');
        t.checkText(125,"Guard on cooldown",4,110);
    }
}

void assistForecast() {
    // An early knockout changes June's timing and Rue's and Dawn's Burst power.
    for (int stage : {3,6,8}) {
        storage = {};
        Trip t;
        t.press('\n');
        t.press(stage == 3 ? '2' : stage == 6 ? '1' : '6');
        t.press('\n');
        for (int i=0; i<stage; ++i) {
            t.walk(i);
            t.keys("\ni\n");
            assert(t.duel() == Result::HostWin);
            t.press('\n');
        }
        t.walk(stage);
        t.keys("\ni\n");
        if (stage == 3) {
            assert(t.duel(true) == Result::GuestWin);
            t.checkText(40,"Check 'Foe' before each move.");
            t.checkText(107,"Try Guard when you see Foe: Burst.");
            t.press('\n');
            t.checkText(89,"Check 'Foe' before each move.");
            t.press('i');
            t.checkText(89,circuit::next(t.j).tip);
            t.keys("i\n");
        }
        t.move('3');
        t.move('1');
        const auto& s = t.g.state();
        assert(s.turn == 3 && s.team[1].active == 1);
        const char* label = "Foe: Burst  ENTER";
        t.checkText(125,label,236-CardGFX::Canvas().textWidth(label));
        const int hit = power(s,1,Action::Burst);
        assert(hit == (stage == 8 ? 6 : 12));
        const auto before = s.team[0].hp[0];
        t.move('1');
        assert(s.team[0].hp[0] == before-hit);
    }
}

void solo() {
    storage = {};
    Trip t;
    t.keys("\n1\n");
    t.walk(0);
    t.keys("\ntd\n"); // requesting a different reserve cannot remove the loan
    assert(t.g.state().team[0].id[1] == circuit::team(t.j).reserve);
    t.press('3');
    t.checkText(125,"Need 2 charges",4,110);
    assert(t.duel() == Result::HostWin);
    assert(t.j.circuit == 1 && caught(t.j) == 1 && t.j.level[0] == 2);
    t.saved();
}

void prepare(Trip& t) {
    t.press('\n');
    t.page(Page::Starter);
    assert(t.g.selected() == 3);
    t.keys("\nkm6\n"); // no fast travel to a trainer yet
    t.page(Page::Map);
    t.press('i');
    t.page(Page::Journal);
    t.shot("journal",Page::Journal);
    t.keys("6\n");
    t.page(Page::World);
    assert(story::target(t.j,0) == story::Grass);
    t.keys("dd");
    t.wait(250);
    t.capture();
    assert(t.j.level[1] && t.j.level[3] && story::target(t.j,0) == 0);
    t.press('m');
    t.shot("map",Page::Map);
    t.press('k');
    t.walk(1);
    t.press('\n');
    t.page(Page::World); // cannot skip Pico
    t.checkText(125,"Pico is one step south of camp.");
    for (int box=0; box<3; ++box) t.tune(box);
    assert(t.j.caches == 7);
    t.keys("m5\n");
    assert(t.j.x == world::SpawnX && t.j.y == world::SpawnY);
    for (int x=world::SpawnX; x>4; --x) t.press('a');
    assert(t.j.x == 4);
    t.press('w');
    t.wait(250);
    if (t.g.page()==Page::World) t.press('\n');
    assert(t.g.wild().charge == 1 && t.g.wild().sky == Weather::Rain);
    t.capture();
    assert(caught(t.j) == 3);
    t.keys("m5\n");
}

void firstDuel(Trip& t) {
    t.walk(0);
    t.shot("pico",Page::World);
    t.press('\n');
    t.page(Page::Challenge);
    t.shot("challenge",Page::Challenge);
    const auto previous = t.j;
    t.keys("t\n");
    assert(t.g.state().team[0].charge == 1);
    const auto mate = t.g.state().team[0].id[1];
    assert(mate != circuit::team(t.j).reserve && t.j.level[mate]);
    assert(t.duel(true) == Result::GuestWin);
    same(previous,t.j);
    t.saved();
    t.press('\n');
    t.page(Page::Challenge);
    t.press('\n');
    assert(t.g.state().team[0].id[1] == mate);
    assert(t.duel() == Result::HostWin && t.j.circuit == 1);
    t.shot("prize",Page::Prize);
    t.saved();
    t.keys("\nm5\nm6\n");
    assert(world::trainer(t.j.x,t.j.y) == 0);
    const Journey after = t.j;
    const auto writes = storage.writes;
    t.keys("\n\n"); // practice never pays out or advances the story
    assert(t.duel() == Result::HostWin);
    t.press('\n');
    t.page(Page::World);
    same(after,t.j);
    assert(storage.writes == writes);
}

Journey campaign() {
    storage = {};
    Trip t;
    prepare(t);
    firstDuel(t);
    for (int id=1; id<circuit::Stages; ++id) {
        t.walk(id);
        const auto m = circuit::next(t.j);
        assert(circuit::nearby(t.j,m));
        t.press('\n');
        t.page(Page::Challenge);
        t.keys("i\n");
        if (id == 3) t.shot("forecast",Page::Battle);
        const auto& s = t.g.state();
        assert(s.team[1].id[0] == m.foe.lead && s.team[1].id[1] == m.foe.reserve);
        assert(s.team[0].charge == 2 && s.team[1].hp[0] == 14 && s.team[1].hp[1] == 14);
        storage.writable = id != 3;
        assert(t.duel() == Result::HostWin);
        assert(t.j.circuit == id+1);
        if (id == 3) {
            assert(t.g.dirty() && t.g.saveStatus() == WriteSave::WriteError);
            assert(Trip().j.circuit == id);
            storage.writable = true;
        } else t.saved();
        t.press('\n');
        if (id == story::LastTrainer) {
            t.page(Page::Chorus);
            t.shot("chorus",Page::Chorus);
            t.press('\n');
            t.shot("restored",Page::World);
        }
        t.page(Page::World);
        if (id == 3) t.press('p');
        t.saved();
    }
    t.keys("k4\n");
    t.page(Page::Home);
    return t.j;
}

void encore(const Journey& completed) {
    // A failed save must leave the score, both counters and the warning
    // visible together. Restart from the untouched finale save below.
    {
        Trip t;
        t.keys("\n\n\n");
        storage.writable = false;
        for (char move : "111411231213") if (move) t.move(move);
        t.page(Page::Prize);
        assert(t.g.state().result == Result::HostWin && t.j.streak == 1 && t.j.best == 1);
        t.checkText(89,"HP decision   You 4    Foe 2");
        t.checkText(100,"Win streak  1     Record  1");
        t.checkText(111,"Write failed. Retry save.");
        t.checkText(125,"ENTER Return to trail");
        storage.writable = true;
    }
    Trip t;
    same(completed,t.j);
    t.keys("\nj6\n");
    t.page(Page::Chorus);
    t.keys("\nm5\nm6\n");
    assert(world::trainer(t.j.x,t.j.y) == story::LastTrainer);
    t.press('\n');
    t.page(Page::Challenge);
    t.shot("encore",Page::Challenge);
    for (int attempt=0; attempt<10 && !t.j.streak; ++attempt) {
        t.keys("i\n"); // assist is unavailable for encores
        assert(t.g.state().team[0].charge == 1 && t.g.state().team[1].hp[0] == 20);
        t.duel();
        t.saved();
        t.press('\n');
    }
    t.page(Page::World);
    assert(t.j.streak == 1 && t.j.best == 1 && t.j.circuit == circuit::Stages);
    same(Trip().j,t.j);
    t.keys("\nk"); // backing out of a preview keeps the streak
    t.page(Page::World);
    assert(t.j.streak == 1);
    t.keys("\n\nkk");
    t.page(Page::Battle);
    assert(t.j.streak == 1);
    t.keys("k\n"); // abandoning an active duel breaks it
    t.page(Page::World);
    assert(t.j.streak == 0 && t.j.best == 1 && t.j.rotation == 0);
    t.saved();
    same(Trip().j,t.j);
}
} // namespace

int main() {
    puzzles();
    tracking();
    ownedFoe();
    burstCost();
    guardCharge();
    assistForecast();
    solo();
    encore(campaign());
    std::puts("Story passed, 9 trainers, all puzzles, retry, practice, travel, reload, finale and encore.");
}
