// End-to-end field trip. Only the display, persistence backend and radio are
// stubbed. Every action, including walking between habitats, uses Game input.
#include "game.h"
#include "world.h"
#include <cardgfx_hal.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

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
    assert(a.lead == b.lead && !std::memcmp(a.level, b.level, Count));
    assert(!std::memcmp(a.xp, b.xp, Count));
    assert(a.firstGrass == b.firstGrass && a.safeSteps == b.safeSteps && a.grassSteps == b.grassSteps);
}

void persisted(const Journey& j) {
    Journey saved;
    assert(readSave(0, saved) == ReadSave::Loaded);
    same(j, saved);
}

struct Trip {
    Offline device;
    Game g;
    explicit Trip(uint32_t seed = 3367, uint8_t slot = 0) : g(device, seed, slot) {}
    uint32_t now = UINT32_MAX - 380;
    const Journey& j = g.journey();
    void wait(uint32_t ms = 33) { now += ms; g.tick(now); }
    void press(char k) { wait(); g.key(k); }
    void keys(const char* s) { while (*s) press(*s++); }
    void page(Page p) const { assert(g.page() == p); }

    void flee() {
        page(Page::Wild);
        Journey before = j;
        before.safeSteps = 3;
        keys("k\n");
        page(Page::World);
        same(j, before);
        persisted(j);
    }

    void fight(bool capture) {
        page(Page::Wild);
        const int before = caught(j);
        for (int n = 0; n < 24 && g.page() == Page::Wild; ++n) {
            if (capture && chance(j, g.wild()) == 100) {
                assert(g.selected() == 3);
            } else {
                press(g.wild().turn % 3 == 0 ? '2' : '1');
            }
            press('\n');
            assert(g.animating());
            press('k');
            assert(!g.covered());
            wait(1100);
        }
        page(Page::Reward);
        assert(g.wild().result == (capture ? WildResult::Caught : WildResult::Won));
        assert(caught(j) == before + int(capture));
        persisted(j);
    }

    // Follow the main road. A chance encounter en route may pause a walk.
    void walk(char key) {
        page(Page::World);
        const uint32_t steps = j.steps;
        press(key);
        wait(250);
        assert(j.steps == steps + 1);
        if (j.steps % 32 == 0) persisted(j);
        if (g.page() == Page::Wild) flee();
    }

    void collectPair(Weather region) {
        assert(world::wild(j.x, j.y) && world::region(j.x, j.y) == region);
        const int before = caught(j);
        for (int i = 0; i < 24 && caught(j) < before + 2; ++i) {
            press('\n');
            page(Page::Wild);
            assert(g.wild().sky == region);
            assert(species(g.wild().id).affinity == region);
            if (j.level[g.wild().id]) {
                flee();
            } else {
                fight(true);
                press('\n');
                page(Page::World);
            }
        }
        assert(caught(j) == before + 2);
    }
};

Journey starterAndCapture() {
    Trip t;
    t.keys("\n4\n"); // take Bramble into Ember Meadow
    t.page(Page::World);
    assert(t.j.x == world::SpawnX && t.j.y == world::SpawnY);
    assert(t.j.lead == 3 && t.j.level[3] == 1 && caught(t.j) == 1);
    persisted(t.j);
    t.press('d');
    t.wait();
    t.g.repeat('d');
    assert(t.j.steps == 1);
    t.wait(120);
    t.g.repeat('d');
    assert(t.j.steps == 2);
    t.press('k'); // encounter pending, cannot open a menu
    t.page(Page::World);
    t.wait(220);
    t.page(Page::Wild);
    t.g.key('\n'); // input from the previous page cannot lock a move
    assert(!t.g.animating() && t.g.wild().id == 1);
    t.keys("3\n"); // no charge
    assert(!t.g.animating() && t.g.wild().turn == 1);
    t.fight(true);
    assert(t.j.level[1] == 1 && t.j.level[3] == 2 && t.g.wild().leveled);
    t.keys("t6\n"); // unrecruited companion
    t.page(Page::Pack);
    assert(t.j.lead == 3);
    t.keys("2\n");
    t.page(Page::World);
    assert(t.j.lead == 1);
    const Journey lastSave = t.j;
    persisted(lastSave);
    t.keys("\nkk");
    t.page(Page::Wild);
    assert(!t.g.covered());
    t.flee();
    t.walk('a');
    t.press('w'); // sign blocks the path
    assert(t.j.steps == 3);
    storage.writable = false;
    t.keys("k3\n");
    assert(!t.g.checkpoint());
    persisted(lastSave);
    storage.writable = true;
    t.keys("k3\n");
    t.page(Page::World);
    persisted(t.j);
    t.keys("k4\n");
    t.page(Page::Home);
    return t.j;
}

void tripAndDuel(const Journey& saved) {
    Trip t;
    t.press('\n');
    t.page(Page::World);
    same(t.j, saved);
    for (int x = t.j.x; x > 4; --x) t.walk('a');
    t.walk('w');
    t.collectPair(Weather::Rain);
    t.walk('s');
    for (int x = t.j.x; x < 32; ++x) t.walk('d');
    t.collectPair(Weather::Gale);
    assert(caught(t.j) == Count);
    t.keys("\n4\n"); // duplicates cannot be caught
    assert(!t.g.animating() && t.g.wild().turn == 1);
    t.fight(false);
    const Journey complete = t.j;
    t.keys("\nk4\n");
    t.page(Page::Home);
    const unsigned writes = storage.writes;
    t.keys("2\n1\n4\n2\n");
    t.page(Page::Battle);
    const auto& ours = t.g.state().team[0];
    assert(ours.id[0] == 3 && ours.id[1] == 1);
    assert(ours.hp[0] == 20 && ours.hp[1] == 20);
    assert(power(t.g.state(), 0, Action::Strike) == 5);
    t.press('\n');
    t.wait(1700);
    t.keys("k\n1\n");
    t.page(Page::World);
    assert(storage.writes == writes);
    same(t.j, complete);
    persisted(complete);
}

void unreadableSave() {
    const unsigned writes = storage.writes;
    storage.readable = false;
    Trip t;
    t.press('\n');
    t.page(Page::SaveWarning);
    t.keys("k\n\n");
    t.page(Page::Starter);
    storage.readable = true;
    t.press('\n');
    t.page(Page::World);
    assert(caught(t.j) == 1 && !t.g.checkpoint() && storage.writes == writes);
    Trip restored;
    assert(caught(restored.j) == Count);
}

void defeatOnSecondConsole() {
    // Seed 2 misses the first six full-health catch attempts against Sunchime.
    Trip t(2, 1);
    t.keys("\n4\ndd");
    t.wait(250);
    t.page(Page::Wild);
    for (int i = 0; i < 6; ++i) {
        t.keys("4\n");
        assert(t.g.animating());
        t.wait(1100);
    }
    t.page(Page::Reward);
    assert(t.g.wild().result == WildResult::Lost && caught(t.j) == 1);
    t.press('\n');
    t.page(Page::World);
    assert(t.j.x == world::SpawnX && t.j.y == world::SpawnY);
    Trip reloaded(734, 1), other;
    same(t.j, reloaded.j);
    assert(caught(other.j) == Count); // first console still has all six
}

void competingSessions() {
    storage = {};
    Trip a(1), empty, otherSlot(1,1), blankTitle;
    empty.keys("\n2"); // already picking a starter when another tab saved
    a.keys("\n4\n");
    empty.press('\n');
    assert(empty.g.saveStatus() == WriteSave::Conflict && storage.writes == 2);
    otherSlot.keys("\n2\n");
    assert(otherSlot.g.saveStatus() == WriteSave::Saved && storage.writes == 4);
    Trip b, idle;
    b.press('\n');
    a.keys("dd");
    a.wait(250);
    a.fight(true);
    a.press('\n');
    const auto updated = storage;
    auto unchanged = [&]() {
        assert(storage.writes == updated.writes);
        assert(!std::memcmp(storage.size,updated.size,sizeof(storage.size)));
        assert(!std::memcmp(storage.data,updated.data,sizeof(storage.data)));
        persisted(a.j);
    };
    for (Trip* title : {&blankTitle,&idle}) {
        title->press('\n');
        title->page(Page::World);
        same(title->j, a.j);
        assert(!title->g.dirty() && title->g.checkpoint());
        title->keys("k4\n"); // the refreshed revision must also pass a manual save
        title->page(Page::Home);
        unchanged();
    }
    b.press('p'); // stale even before walking
    assert(b.g.saveStatus() == WriteSave::Conflict);
    unchanged();
    b.press('a');
    assert(!b.g.checkpoint() && b.g.saveStatus() == WriteSave::Conflict);
    unchanged();
    b.keys("ak3\n");
    b.page(Page::World);
    assert(b.g.saveStatus() == WriteSave::Conflict);
    unchanged();
    b.keys("k4\n");
    b.page(Page::SaveWarning);
    assert(!b.g.checkpoint() && b.g.saveStatus() == WriteSave::Conflict);
    b.press('\n'); // explicitly leave unsaved
    b.page(Page::Home);
    const Journey unsaved = b.j;
    b.press('\n');
    same(b.j, unsaved);
    assert(b.g.dirty() && b.g.saveStatus() == WriteSave::Conflict);
    a.press('p');
    assert(a.g.saveStatus() == WriteSave::Saved);
    unchanged();
}

void continueAfterLoss() {
    for (int slot : {0,1}) {
        storage = {};
        Trip player(1,slot);
        player.keys("\n4\ndk4\n");
        player.page(Page::Home);
        const auto pair = storage;
        const int first = 2*slot;
        for (int size : {0,4}) for (bool both : {false,true}) {
            storage = pair;
            Trip idle(1,slot);
            storage.size[first] = size;
            if (both) storage.size[first+1] = size;
            idle.press('\n');
            idle.page(Page::World);
            same(idle.j, player.j);
            const auto reason = both ? (size ? WriteSave::Damaged : WriteSave::Missing)
                                     : WriteSave::BackupOnly;
            assert(idle.g.saveStatus() == reason && !idle.g.dirty());
            idle.press('p');
            idle.page(Page::SaveWarning);
            assert(storage.writes == pair.writes && idle.g.saveStatus() == reason);
            idle.press('\n');
            assert(idle.g.saveStatus() == WriteSave::Saved);
            same(Trip(1,slot).j, player.j);
        }
        storage = pair;
        storage.readable = false;
        player.press('\n');
        assert(player.g.saveStatus() == WriteSave::ReadError);
        storage.readable = true;
        player.press('p');
        assert(player.g.saveStatus() == WriteSave::Saved && storage.writes == pair.writes);
    }

    // A future-format record can also appear while a tab is at the title.
    constexpr uint8_t newer[32] =
        {87,66,5,0,1,0,0,0,21,14,4,3,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,120,226,219,27};
    storage = {};
    Trip player;
    player.keys("\n4\ndk4\n");
    const auto pair = storage;
    std::memcpy(storage.data[1],newer,sizeof(newer));
    for (char dismiss : {'\n','k'}) {
        player.press('\n');
        player.page(Page::SaveWarning);
        player.press(dismiss);
        player.page(Page::Home);
        assert(player.j.steps == 1 && storage.writes == pair.writes);
        assert(!std::memcmp(storage.data[1],newer,sizeof(newer)));
    }
    storage = pair;
    player.keys("\np");
    player.page(Page::World);
    assert(player.g.saveStatus() == WriteSave::Saved && storage.writes == pair.writes);
}

void legacyFallback() {
    // v3 Bramble at camp and one step east. Both legacy records survive
    // the import, a catch and the subsequent loss of both v4 records.
    constexpr uint8_t old[][32] = {
        {87,66,3,0,1,0,0,0,21,14,4,3,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,201,63,5,36},
        {87,66,3,0,2,0,0,0,22,14,6,3,0,0,0,1,0,0,0,0,0,0,0,0,1,0,0,0,205,215,218,110}
    };
    storage = {};
    std::memcpy(storage.data+4,old,sizeof(old));
    storage.size[4] = storage.size[5] = 32;
    Trip migrated(1), idle;
    migrated.keys("\npd");
    migrated.wait(250);
    migrated.fight(true);
    migrated.keys("\nk4\n");
    migrated.page(Page::Home);
    idle.press('\n'); // legacy title now sees v4
    same(idle.j,migrated.j);
    const auto pair = storage;

    CardGFX::Canvas c, glyphs;
    assert(c.create(240,135) && glyphs.create(240,7));
    auto label = [&](int x, int y, const char* text) {
        const int width = c.textWidth(text);
        assert(x >= 0 && x+width <= 240);
        glyphs.fill(0);
        glyphs.drawText(0,0,text,1);
        for (int row=0;row<7;++row) for (int col=0;col<width;++col)
            assert(bool(glyphs.getPixel(col,row)) == (c.getPixel(x+col,y+row)!=c.getPixel(0,y+row)));
    };
    for (int size : {0,4}) {
        storage = pair;
        Trip live;
        storage.size[0] = storage.size[1] = size;
        live.press('\n');
        same(live.j,migrated.j); // keep the recoverable catch, even with legacy keys
        assert(live.g.saveStatus() == (size ? WriteSave::Damaged : WriteSave::Missing));
        Trip cold;
        cold.press('\n');
        cold.page(Page::World);
        assert(!cold.g.dirty() && cold.g.checkpoint() && cold.j.steps == 1 && caught(cold.j) == 1);
        cold.g.draw(c);
        label(235-c.textWidth("OLDER"),3,"OLDER");
        const char* warning = "Older save. I Check team, then P.";
        label(120-c.textWidth(warning)/2,125,warning);
        cold.keys("ikk"); // check team, return to trail, open menu
        cold.page(Page::TrailMenu);
        cold.g.draw(c);
        label(62,53,"Older save. 2 Team  3 Import");
        assert(storage.writes == pair.writes);
        cold.keys("kp");
        assert(storage.writes == pair.writes+2 && !std::memcmp(storage.data+4,old,sizeof(old)));
        persisted(cold.j);
    }
}

void manualSaves() {
    storage = {};
    Trip t;
    t.keys("\n4\n");
    storage.readable = false;
    assert(t.g.checkpoint()); // routine, clean autosave does not touch storage
    t.press('p');
    assert(t.g.saveStatus() == WriteSave::ReadError && !t.g.checkpoint());
    t.keys("k3\n");
    assert(t.g.saveStatus() == WriteSave::ReadError && storage.writes == 2);
    t.keys("k4\n");
    t.page(Page::SaveWarning);
    t.press('k');
    t.page(Page::TrailMenu);
    storage.readable = true;
    t.press('\n');
    t.page(Page::Home);
    assert(t.g.saveStatus() == WriteSave::Saved && storage.writes == 2);

    t.keys("\na");
    t.g.saveSkipped();
    assert(t.g.saveStatus() == WriteSave::Busy && t.g.dirty());
    storage.writable = false;
    t.press('p');
    assert(t.g.saveStatus() == WriteSave::WriteError);
    t.keys("k3\n");
    assert(t.g.saveStatus() == WriteSave::WriteError);
    t.keys("k4\n");
    t.page(Page::SaveWarning);
    assert(t.g.saveStatus() == WriteSave::WriteError && t.g.dirty() && storage.writes == 2);
    assert(Trip().j.steps == 0 && t.j.steps == 1);
    storage.writable = true;
    t.keys("k\n");
    t.page(Page::Home);
    assert(!t.g.dirty() && t.g.saveStatus() == WriteSave::Saved);
    persisted(t.j);
}

void replaceRecords() {
    storage = {};
    storage.size[0] = storage.size[1] = 4;
    Trip t;
    t.press('\n');
    t.page(Page::SaveWarning);
    t.press('k');
    assert(!storage.writes);
    t.keys("\n\n4\nk4\n");
    t.page(Page::Home);
    assert(storage.writes == 2 && storage.size[0] == 32 && storage.size[1] == 32);
    persisted(t.j);
    t.press('\n');
    storage = {};
    t.press('p'); // clean but storage was cleared
    t.page(Page::SaveWarning);
    assert(t.g.saveStatus() == WriteSave::Missing && !t.g.checkpoint() && !storage.writes);
    t.keys("kk4\n");
    t.page(Page::SaveWarning);
    assert(t.g.saveStatus() == WriteSave::Missing && !storage.writes);
    t.keys("k3\n\n"); // back to menu, Save and confirm restoration
    t.page(Page::World);
    persisted(t.j);
    storage.size[0] = storage.size[1] = 4;
    t.press('p');
    assert(t.g.saveStatus() == WriteSave::Damaged);
    t.press('\n');
    persisted(t.j);
    storage = {};
    t.press('p');
    t.page(Page::SaveWarning);
    Trip another;
    another.keys("\n2\n"); // valid game appeared during the prompt
    t.press('\n');
    assert(t.g.saveStatus() == WriteSave::Conflict && storage.writes == 2);
    persisted(another.j);
}

void restoreLatest() {
    storage = {};
    Trip player(1);
    player.keys("\n4\ndd");
    player.wait(250);
    player.fight(true);
    player.press('\n');
    const auto pair = storage;
    assert(pair.writes == 3 && caught(player.j) == 2);
    for (int size : {0,4}) {
        storage = pair;
        Trip t;
        t.press('\n');
        storage.size[0] = size;
        t.press('p');
        t.page(Page::SaveWarning);
        assert(t.g.saveStatus() == WriteSave::BackupOnly);
        t.keys("ka"); // cancel and move, then try a lifecycle checkpoint
        assert(!t.g.checkpoint() && t.g.saveStatus() == WriteSave::BackupOnly);
        t.keys("k4\n");
        t.page(Page::SaveWarning);
        t.keys("k3\n");
        t.page(Page::SaveWarning);
        assert(storage.writes == pair.writes);
        t.press('\n');
        t.page(Page::World);
        assert(storage.writes == pair.writes+1 && !std::memcmp(storage.data[1],pair.data[1],32));
        persisted(t.j);
        assert(caught(Trip().j) == 2);
    }
    storage = pair;
    storage.size[0] = 4;
    player.press('p');
    player.page(Page::SaveWarning);
    Trip other;
    other.keys("\nap"); // another session saved while confirmation was open
    const auto changed = storage;
    player.press('\n');
    assert(player.g.saveStatus() == WriteSave::Conflict);
    assert(storage.writes == changed.writes && !std::memcmp(storage.data,changed.data,sizeof(storage.data)));
    persisted(other.j);
}

void coldRepair() {
    CardGFX::Canvas c;
    assert(c.create(240,135));
    auto footer = [&](Trip& t) {
        t.g.draw(c);
        return std::vector<uint16_t>(c.buffer()+120*240,c.buffer()+135*240);
    };
    for (int slot : {0,1}) for (int latest : {0,1}) {
        storage = {};
        Trip t(1,slot);
        t.keys("\n4\nap");
        if (latest) t.keys("ap");
        const auto pair = storage;
        const int key = 2*slot+latest;
        for (int size : {0,4}) for (const char* command : {"p","k3\n","k4\n"}) {
            storage = pair;
            storage.size[key] = size;
            Trip resumed(1,slot), stale(1,slot);
            resumed.press('\n');
            stale.press('\n');
            resumed.page(Page::World);
            assert(!resumed.g.dirty() && resumed.j.steps+1 == t.j.steps);
            const auto warning = footer(resumed);
            resumed.wait(3000);
            assert(warning != footer(resumed));
            resumed.keys(command);
            resumed.page(command[0]=='k' && command[1]=='4' ? Page::Home : Page::World);
            assert(!resumed.g.dirty() && resumed.g.saveStatus() == WriteSave::Saved);
            assert(storage.writes == pair.writes+1 && storage.size[key] == 32);
            assert(!std::memcmp(storage.data[key^1],pair.data[key^1],32));
            Journey saved;
            assert(readSave(slot,saved) == ReadSave::Loaded);
            same(resumed.j,saved);
            stale.press('p');
            assert(stale.g.saveStatus() == WriteSave::Conflict && storage.writes == pair.writes+1);
        }
    }
}

void passiveRecovery() {
    for (int slot : {0,1}) for (int latest : {0,1}) {
        storage = {};
        Trip source(1,slot);
        source.keys("\n4\nd");
        if (latest) source.press('p');
        source.press('d');
        source.wait(250);
        for (char move : {'1','1','1','4'}) {
            source.press(move);
            source.press('\n');
            source.wait(1100);
        }
        source.page(Page::Reward);
        assert(caught(source.j) == 2);
        const auto pair = storage;
        const int key = 2*slot+latest;
        for (int size : {0,4}) for (char competing : {' ','p','a'}) {
            storage = pair;
            Trip live(1,slot);
            live.press('\n');
            storage.size[key] = size;
            live.press('p');
            live.page(Page::SaveWarning);
            assert(live.g.saveStatus() == WriteSave::BackupOnly);
            Trip other(1,slot);
            other.press('\n');
            assert(caught(other.j) == 1 && !other.g.dirty());
            other.g.saveSkipped();
            assert(other.g.checkpoint() && storage.writes == pair.writes);
            other.keys("t\n"); // reselecting the same lead changes nothing
            if (!latest) other.keys("m5\n"); // flying home while still at camp
            assert(!other.g.dirty() && storage.size[key] == size);
            if (competing != ' ') {
                other.press(competing);
                assert(other.g.dirty() == (competing == 'a'));
                assert(other.g.checkpoint());
            }
            live.press('\n');
            assert(storage.writes == pair.writes+1);
            assert(!std::memcmp(storage.data[key^1],pair.data[key^1],32));
            Journey saved;
            assert(readSave(slot,saved) == ReadSave::Loaded);
            if (competing == ' ') {
                assert(live.g.saveStatus() == WriteSave::Saved && caught(saved) == 2);
                same(live.j,saved);
            } else {
                assert(live.g.saveStatus() == WriteSave::Conflict && caught(saved) == 1);
                same(other.j,saved);
            }
        }
    }
}

void partialSaveExit() {
    for (int slot : {0,1}) {
        storage = {};
        storage.failWrite = 2;
        Trip t(1,slot);
        t.keys("\n4\n");
        assert(t.g.saveStatus() == WriteSave::Partial && !t.g.dirty());
        const auto first = storage;
        t.keys("k4\n");
        t.page(Page::SaveWarning);
        assert(t.g.saveStatus() == WriteSave::Partial && storage.writes == 1);
        t.press('\n');
        t.page(Page::Home);
        Trip restarted(1,slot);
        restarted.press('\n');
        same(t.j,restarted.j);
        assert(!restarted.g.dirty());
        restarted.press('p');
        assert(restarted.g.saveStatus() == WriteSave::Partial);
        restarted.press('a');
        assert(restarted.g.dirty());
        restarted.keys("k4\n");
        restarted.page(Page::SaveWarning);
        assert(restarted.g.saveStatus() == WriteSave::WriteError && restarted.g.dirty());
        same(t.j,Trip(1,slot).j);
        storage.failWrite = 0;
        restarted.keys("k\n");
        restarted.page(Page::Home);
        assert(restarted.g.saveStatus() == WriteSave::Saved && !restarted.g.dirty());
        assert(storage.writes == 2 && !std::memcmp(first.data[2*slot],storage.data[2*slot],32));
        same(restarted.j,Trip(1,slot).j);
    }
}

void finishReplacement() {
    for (int bad : {0,1}) {
        storage = {};
        storage.size[bad] = 4;
        storage.failWrite = 2;
        Trip t;
        t.keys("\n\n4\n");
        assert(t.g.saveStatus() == WriteSave::Partial && !t.g.dirty());
        assert(storage.size[bad] == 4 && storage.size[bad^1] == 32);
        storage.failWrite = 0;
        t.press('p');
        assert(t.g.saveStatus() == WriteSave::Saved && storage.writes == 2);
        assert(storage.size[0] == 32 && storage.size[1] == 32);
        persisted(t.j);
    }
}

void encounterTiming() {
    storage = {};
    Trip t(1);
    t.keys("\n4\ndk4\n");
    t.page(Page::Home);
    assert(t.j.firstGrass && t.j.steps == 1);
    Trip cold(1);
    for (Trip* game : {&t,&cold}) {
        game->keys("\nd");
        game->wait(250);
        game->page(Page::Wild);
        assert(game->g.wild().id == 1 && !game->j.firstGrass);
    }
    cold.fight(true);
    for (int i = 3; i > 0; --i) {
        Trip next(3); // first random roll would cause an encounter
        assert(next.j.safeSteps == i);
        next.keys("\nd");
        next.wait(250);
        next.page(Page::World);
        assert(world::wild(next.j.x,next.j.y) && next.j.safeSteps == i-1);
        next.press('p');
        persisted(next.j);
    }
    Trip after(3);
    after.keys("\nd");
    after.wait(250);
    after.flee();
    assert(Trip().j.safeSteps == 3);
}

void approachAndExit() {
    storage = {};
    Trip first(1);
    first.keys("\n4\ndd");
    first.page(Page::World);
    assert(first.g.checkpoint() && first.j.firstGrass);
    Trip resumed(1);
    resumed.keys("\nd");
    resumed.wait(211);
    resumed.page(Page::Wild);
    assert(!resumed.j.firstGrass);
    resumed.flee();
    resumed.press('a');
    storage.writable = false;
    resumed.keys("k4\n\n");
    resumed.page(Page::Home);
    storage.writable = true;
    auto writes = storage.writes;
    assert(!resumed.g.checkpoint() && storage.writes == writes);
    resumed.press('\n');
    assert(resumed.g.checkpoint() && storage.writes == writes + 1);
    persisted(resumed.j);
}

void checkpointBoundary() {
    Journey j;
    j.x = world::SpawnX+1;
    j.y = world::SpawnY;
    j.steps = 31;
    j.firstGrass = false;
    j.level[0] = 1;
    for (int mode = 0; mode < 3; ++mode) {
        storage = {};
        j.safeSteps = mode == 0 ? 3 : 0;
        j.grassSteps = mode == 0 ? 0 : mode == 1 ? 4 : 5;
        assert(writeSave(0,j));
        Trip t(1);
        t.keys("\nd");
        assert(t.j.steps == 32);
        persisted(t.j); // during the approach animation, before battle starts
        t.wait(250);
        if (mode == 0) {
            assert(t.j.safeSteps == 2);
        } else if (mode == 1) {
            assert(t.j.grassSteps == 5);
            Trip reload(1);
            reload.keys("\nd");
            reload.wait(250);
            reload.page(Page::Wild);
        } else {
            t.page(Page::Wild);
            assert(t.j.grassSteps == 0);
        }
    }
}

void readableHints() {
    CardGFX::Canvas c;
    assert(c.create(240,135));
    auto hints = [&](bool online) {
        storage = {};
        storage.readable = online;
        Trip t;
        t.keys(online ? "\n4\n" : "\n\n4\n");
        auto footer = [&]() {
            t.g.draw(c);
            return std::vector<uint16_t>(c.buffer()+120*240,c.buffer()+135*240);
        };
        const auto initial = footer();
        t.wait(3500);
        const auto idle = footer();
        t.press('\n');
        auto sign = footer();
        assert(sign != initial && sign != idle);
        t.keys("a\n");
        const auto camp = footer();
        assert(camp != sign && camp != initial);
        assert(t.g.saveStatus() == (online ? WriteSave::Saved : WriteSave::Offline));
        sign.insert(sign.end(),camp.begin(),camp.end());
        return sign;
    };
    const auto normal = hints(true);
    assert(normal == hints(false));
}
} // namespace

int main() {
    storage = {};
    tripAndDuel(starterAndCapture());
    unreadableSave();
    defeatOnSecondConsole();
    competingSessions();
    continueAfterLoss();
    legacyFallback();
    manualSaves();
    replaceRecords();
    restoreLatest();
    coldRepair();
    passiveRecovery();
    partialSaveExit();
    finishReplacement();
    encounterTiming();
    checkpointBoundary();
    approachAndExit();
    readableHints();
    std::puts("Trail passed: collection, reload, conflicts, save errors, repair, safe steps, hints and CPU duel.");
}
