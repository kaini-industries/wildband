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

namespace {
using namespace wb;
using wb::save_test::storage;

Journey example() {
    Journey j;
    j.x = world::SpawnX;
    j.y = world::SpawnY;
    j.facing = 3;
    j.lead = 5;
    j.level[0] = 10;
    j.level[3] = 1;
    j.level[5] = 7;
    j.xp[5] = xpGoal(7)-1;
    j.steps = 0xab12cd34;
    j.firstGrass = false;
    j.grassSteps = 5;
    j.circuit = 9; j.caches = 7; j.streak = 50; j.best = 99;
    j.rotation = 20;
    return j;
}

bool same(const Journey& a, const Journey& b) {
    return a.circuit == b.circuit && a.caches == b.caches && a.streak == b.streak && a.best == b.best &&
           a.rotation == b.rotation &&
           a.x == b.x && a.y == b.y && a.facing == b.facing && a.lead == b.lead &&
           a.firstGrass == b.firstGrass && a.safeSteps == b.safeSteps && a.grassSteps == b.grassSteps &&
           a.steps == b.steps && !std::memcmp(a.level, b.level, Count) &&
           !std::memcmp(a.xp, b.xp, Count);
}

void slotsAndFailures() {
    storage = {};
    Journey a = example(), b = a, out = a;
    b.lead = 3;
    ++b.steps;
    assert(readSave(0, out) == ReadSave::Empty && same(out, a));
    assert(readSave(2, out) == ReadSave::Unavailable && !writeSave(2, a));
    assert(writeSave(0, a));
    assert(storage.size[0] == 32 && storage.size[1] == 32);
    assert(writeSave(0, a) && storage.writes == 2);
    assert(readSave(1, out) == ReadSave::Empty);
    assert(writeSave(1, b));
    assert(readSave(1, out) == ReadSave::Loaded && same(out, b));
    assert(readSave(0, out) == ReadSave::Loaded && same(out, a));
    assert(writeSave(0, b));
    assert(storage.size[1] == 32 && storage.writes == 5);
    assert(readSave(0, out) == ReadSave::Loaded && same(out, b));

    storage.readable = false;
    assert(readSave(0, out) == ReadSave::Unavailable && same(out, b));
    assert(!writeSave(0, a) && storage.writes == 5);
    storage.readable = true;
    storage.writable = false;
    assert(!writeSave(0, a) && storage.writes == 5);
    assert(readSave(0, out) == ReadSave::Loaded && same(out, b));
    storage.writable = true;

    // The next record supersedes B. Every possible single-bit error in the
    // new A copy must fall back to B, including a damaged generation field.
    assert(writeSave(0, a) && storage.writes == 6);
    assert(readSave(0, out) == ReadSave::Loaded && same(out, a));
    for (int bit = 0; bit < 256; ++bit) {
        storage.data[1][bit/8] ^= uint8_t(1u << (bit % 8));
        assert(readSave(0, out) == ReadSave::Recovered && same(out, b));
        storage.data[1][bit/8] ^= uint8_t(1u << (bit % 8));
    }
    storage.size[1] = 11; // torn write
    assert(readSave(0, out) == ReadSave::Recovered && same(out, b));
    assert(writeSave(0, b) && storage.writes == 7); // repair bad backup once
    assert(writeSave(0, b) && storage.writes == 7);
    assert(readSave(0, out) == ReadSave::Loaded && same(out, b));
    storage.size[0] = 64;
    storage.data[1][0] = 0;
    out = a;
    assert(readSave(0, out) == ReadSave::Damaged && same(out, a));
    assert(readSave(1, out) == ReadSave::Loaded && same(out, b));
    SaveRevision revision;
    assert(writeSave(0, a, revision) == WriteSave::Damaged);
    assert(writeSave(0, a, revision, WriteSave::Damaged) == WriteSave::Saved);
    assert(readSave(0, out) == ReadSave::Loaded && same(out, a));
    assert(storage.size[0] == 32 && storage.size[1] == 32);
    assert(writeSave(0, b));
    assert(readSave(0, out) == ReadSave::Loaded && same(out, b));
}

void interruptedReplacement() {
    for (int damaged = 0; damaged <= 3; ++damaged) {
        storage = {};
        storage.size[0] = (damaged & 1) ? 4 : 0;
        storage.size[1] = (damaged & 2) ? 4 : 0;
        storage.failWrite = 2;
        SaveRevision revision;
        Journey j = example(), out;
        const auto intent = damaged ? WriteSave::Damaged : WriteSave::Saved;
        assert(writeSave(0, j, revision, intent) == WriteSave::Partial);
        assert(storage.writes == 1);
        assert(readSave(0, out) == ReadSave::Recovered && same(out,j));
        const auto first = revision;
        assert(writeSave(0, j, revision) == WriteSave::Partial);
        ++out.steps;
        assert(writeSave(0, out, revision) == WriteSave::WriteError);
        assert(storage.writes == 1 && !std::memcmp(first.bytes,revision.bytes,32));
        storage.failWrite = 0;
        assert(writeSave(0, j, revision) == WriteSave::Saved);
        assert(!std::memcmp(first.bytes,revision.previous,32));
        assert(storage.writes == 2 && storage.size[0] == 32 && storage.size[1] == 32);
        assert(readSave(0, out) == ReadSave::Loaded && same(out,j));
    }
}

void lostLatest() {
    storage = {};
    SaveRevision live, reopened;
    Journey j = example(), out;
    assert(writeSave(0, j, live) == WriteSave::Saved);
    for (int latest = 0; latest < 2; ++latest) {
        ++j.steps;
        assert(writeSave(0, j, live) == WriteSave::Saved);
        assert(readSave(0, out, &reopened) == ReadSave::Loaded && same(j,out));
        assert(!std::memcmp(live.previous,storage.data[latest^1],32));
        assert(!std::memcmp(reopened.previous,live.previous,32));
        const auto pair = storage;
        for (int size = 0; size <= 4; size += 4) {
            storage.size[latest] = size;
            SaveRevision r = size ? live : reopened;
            assert(writeSave(0, j, r) == WriteSave::BackupOnly);
            assert(writeSave(0, j, r, WriteSave::Damaged) == WriteSave::BackupOnly);
            assert(storage.writes == pair.writes);
            assert(writeSave(0, j, r, WriteSave::BackupOnly) == WriteSave::Saved);
            assert(storage.writes == pair.writes + 1);
            assert(!std::memcmp(storage.data[latest^1],pair.data[latest^1],32));
            assert(readSave(0, out) == ReadSave::Loaded && same(j,out));
            storage = pair;
        }
        // Restoring the pair during confirmation invalidates the request.
        assert(writeSave(0, j, reopened, WriteSave::BackupOnly) == WriteSave::Conflict);
        assert(storage.writes == pair.writes);
    }
}

void revisions() {
    storage = {};
    SaveRevision a, b;
    Journey j = example(), other = j;
    assert(writeSave(0, j, a) == WriteSave::Saved);
    assert(writeSave(0, j, b) == WriteSave::Conflict); // opened when empty
    assert(readSave(0, other, &b) == ReadSave::Loaded);
    ++j.steps;
    assert(writeSave(0, j, a) == WriteSave::Saved);
    const auto updated = storage;
    assert(writeSave(0, other, b) == WriteSave::Conflict);
    assert(writeSave(0, j, b, WriteSave::Damaged) == WriteSave::Conflict);
    assert(!std::memcmp(storage.data, updated.data, sizeof(storage.data)));
    storage = {};
    assert(writeSave(0, j, a) == WriteSave::Missing);
    assert(writeSave(0, j, a, WriteSave::Damaged) == WriteSave::Missing);
    assert(storage.writes == 0);
    assert(writeSave(0, j, a, WriteSave::Missing) == WriteSave::Saved);
    // B's original generation is current again, but its contents differ.
    assert(writeSave(0, other, b) == WriteSave::Conflict && storage.writes == 2);
    storage.failVerification = storage.writes+1;
    assert(writeSave(0, other, a) == WriteSave::ReadError && storage.writes == 3);
    storage.readable = true;
    storage.failVerification = 0;
    assert(writeSave(0, other, a) == WriteSave::Saved && storage.writes == 3);
}

void migration() {
    // Exact V1 snapshots, with CRCs independent of today's encoder. The
    // second fixture also crosses the 32-bit generation boundary on upgrade.
    constexpr uint8_t old[][32] = {
        {'W','B',1,0,1,0,0,0,22,14,2,3,0,0,0,1,0,0,0,0,0,0,0,0,1,0,0,0,140,226,38,40},
        {'W','B',1,0,255,255,255,255,23,14,2,3,0,1,0,2,0,0,0,0,0,4,0,0,2,0,0,0,233,181,145,114}
    };
    for (int i = 0; i < 2; ++i) {
        storage = {};
        std::memcpy(storage.data[4], old[i], 32);
        storage.size[4] = 32;
        SaveRevision revision;
        Journey j, reloaded;
        assert(readSave(0, j, &revision) == (i ? ReadSave::Recovered : ReadSave::Loaded));
        assert(revision.legacy && revision.matches(j));
        assert(j.x == 22+i && j.y == 14 && j.facing == 2 && j.lead == 3 && j.steps == unsigned(i+1));
        assert(j.level[3] == i+1 && j.level[1] == i && j.xp[3] == 4*i);
        assert(j.firstGrass == (i==0) && j.safeSteps == i*3 && j.grassSteps == 0);
        assert(storage.writes == 0);
        assert(writeSave(0, j, revision) == WriteSave::Saved);
        assert(storage.writes == 2 && !std::memcmp(storage.data[4], old[i], 32));
        assert(storage.data[0][2] == 4 && storage.data[0][4] == (i ? 0 : 2));
        assert(storage.data[1][2] == 4 && storage.data[1][4] == (i ? 1 : 3));
        SaveRevision next;
        assert(readSave(0, reloaded, &next) == ReadSave::Loaded && same(j,reloaded));
        assert(!std::memcmp(next.bytes, storage.data[1], 32));
        const auto pair = storage;
        for (int missing : {0,1}) {
            storage = pair;
            storage.size[missing] = 0;
            assert(readSave(0, reloaded, &next) == ReadSave::Recovered && same(j,reloaded));
            assert(!next.legacy && writeSave(0, reloaded, next) == WriteSave::Saved);
            assert(storage.writes == 3 && storage.size[missing] == 32);
            assert(readSave(0, reloaded) == ReadSave::Loaded && same(j,reloaded));
        }
    }
}

// Fixtures use independent CRCs. V3 has a capped tower streak and high XP
// in the two bytes that now share space with the encore rotation.
constexpr uint8_t v2[][32] = {
    {87,66,2,0,13,0,0,0,23,14,179,3,0,1,0,2,0,0,0,0,0,4,0,0,2,0,0,0,64,30,10,212},
    {87,66,2,1,13,0,0,0,23,14,179,3,0,1,0,2,0,0,0,0,0,4,0,0,2,0,0,0,78,142,129,113}
};
constexpr uint8_t v3[][32] = {
    {87,66,3,0,14,0,0,0,23,14,179,3,153,121,48,98,48,96,31,30,0,4,0,0,2,0,0,0,48,167,2,150},
    {87,66,3,1,14,0,0,0,23,14,179,3,153,121,48,98,48,96,31,30,0,4,0,0,2,0,0,0,62,55,137,51}
};
constexpr uint8_t future[][32] = {
    {87,66,5,0,16,0,0,0,23,14,179,3,153,121,48,98,48,96,31,30,0,4,0,0,2,0,0,0,82,107,135,180},
    {87,66,5,1,16,0,0,0,23,14,179,3,153,121,48,98,48,96,31,30,0,4,0,0,2,0,0,0,92,251,12,17}
};

void install(int index, const uint8_t (&record)[32]) {
    std::memcpy(storage.data[index], record, 32);
    storage.size[index] = 32;
}

void upgradeFromV2() {
    storage = {};
    install(4,v2[0]);
    SaveRevision revision;
    Journey j;
    assert(readSave(0,j,&revision)==ReadSave::Recovered);
    assert(revision.matches(j));
    assert(j.x==23 && j.y==14 && j.lead==3 && j.level[1]==1 && j.level[3]==2 && j.xp[3]==4);
    assert(j.grassSteps==5 && j.safeSteps==2 && !j.firstGrass && j.facing==3 && j.steps==2);
    assert(!j.circuit && !j.caches && !j.streak && !j.best);
    assert(writeSave(0,j,revision)==WriteSave::Saved);
    assert(!std::memcmp(v2[0],storage.data[4],32) && storage.data[1][2]==4);
    Journey check;
    assert(readSave(0,check)==ReadSave::Loaded && same(j,check));
}

void upgradeFromV3() {
    for (int slot : {0,1}) for (int side : {0,1}) {
        const int first = 2*slot, latest = first+4+side;
        storage = {};
        install(latest^1, v2[slot]);
        install(latest, v3[slot]);
        const auto legacy = storage;
        Journey j, out;
        SaveRevision start;
        assert(readSave(slot,j,&start) == ReadSave::Loaded && start.legacy && start.matches(j));
        assert(j.circuit == 9 && j.caches == 7 && j.streak == 99 && j.best == 99);
        assert(j.rotation == 9 && j.xp[0] == 31 && j.xp[1] == 30);
        assert(!storage.writes);

        // The initial import must recheck the legacy snapshot under lock.
        storage.size[latest] = 0;
        assert(writeSave(slot,j,start) == WriteSave::BackupOnly && !storage.writes);
        SaveRevision stale;
        assert(readSave(slot,out,&stale) == ReadSave::Recovered);
        storage = legacy;
        assert(writeSave(slot,out,stale) == WriteSave::Conflict && !storage.writes);

        ++j.steps;
        assert(!start.matches(j));
        for (int copy : {1,2}) for (bool verify : {false,true}) {
            storage = legacy;
            SaveRevision revision = start;
            if (verify) storage.failVerification = copy;
            else storage.failWrite = copy;
            const auto error = copy == 2 ? WriteSave::Partial :
                               verify ? WriteSave::ReadError : WriteSave::WriteError;
            assert(writeSave(slot,j,revision) == error);
            assert(!std::memcmp(storage.data+4,legacy.data+4,4*32));
            storage.failWrite = 0;
            storage.failVerification = 0;
            storage.readable = true;
            if (copy == 1 && !verify) {
                assert(!storage.writes && revision.legacy);
                // A torn first write still allows importing the old pair.
                storage.size[first] = 6;
                assert(readSave(slot,out) == ReadSave::Recovered && out.steps == j.steps-1);
            } else if (copy == 2 && verify) {
                // The second commit succeeded but its read-back failed.
                // A retry must recheck the pair without writing a third time.
                assert(storage.writes == 2 && !revision.legacy);
                assert(!std::memcmp(revision.previous,storage.data[first],32));
                assert(readSave(slot,out) == ReadSave::Loaded && same(j,out));
            } else {
                assert(storage.writes == 1 && !revision.legacy && !revision.previous[0]);
                assert(readSave(slot,out) == ReadSave::Recovered && same(j,out));
                assert(writeSave(slot,j,start) == WriteSave::Conflict);
            }
            assert(writeSave(slot,j,revision) == WriteSave::Saved);
            assert(readSave(slot,out) == ReadSave::Loaded && same(j,out));
            assert(storage.writes == 2 && !std::memcmp(storage.data+4,legacy.data+4,4*32));
            assert(!std::memcmp(storage.size+4,legacy.size+4,4));
            assert(storage.size[first] == 32 && storage.size[first+1] == 32);
            // Simulate a legacy tab overwriting the old V3 checkpoint.
            install(latest,v2[slot]);
            assert(readSave(slot,out) == ReadSave::Loaded && same(j,out));
            assert(writeSave(slot,out,revision) == WriteSave::Saved && storage.writes == 2);
            storage.size[first] = storage.size[first+1] = 0;
            assert(writeSave(slot,j,revision) == WriteSave::Missing);
            assert(writeSave(slot,j,revision,WriteSave::Missing) == WriteSave::Saved);
            assert(readSave(slot,out) == ReadSave::Loaded && same(j,out));
        }
    }
}

void generationRollover() {
    // A migration starting two counts before wrap commits UINT32_MAX,
    // then zero. Losing either copy must still leave a repairable save.
    constexpr uint8_t beforeWrap[] =
        {87,66,3,0,254,255,255,255,23,14,179,3,153,121,48,98,48,96,31,30,0,4,0,0,2,0,0,0,38,153,41,41};
    storage = {};
    install(4,beforeWrap);
    Journey j, out;
    SaveRevision revision;
    assert(readSave(0,j,&revision) == ReadSave::Recovered);
    assert(writeSave(0,j,revision) == WriteSave::Saved);
    assert(readSave(0,out,&revision) == ReadSave::Loaded && same(j,out));
    for (int k = 4; k < 8; ++k) assert(revision.bytes[k] == 0 && revision.previous[k] == 255);
    const auto pair = storage;
    for (int missing : {0,1}) {
        storage = pair;
        storage.size[missing] = 0;
        assert(readSave(0,out,&revision) == ReadSave::Recovered && same(j,out));
        assert(writeSave(0,out,revision) == WriteSave::Saved && storage.writes == 3);
        assert(readSave(0,out,&revision) == ReadSave::Loaded && same(j,out));
        assert(!std::memcmp(revision.bytes,storage.data[missing],32));
    }
}

void newerVersion() {
    for (int slot : {0,1}) for (int base : {0,4}) for (int side : {0,1}) {
        storage = {};
        const int key = base + slot*2 + side;
        Journey j = example(), out = j;
        SaveRevision live;
        if (base) {
            install(key^1, v3[slot]);
            assert(readSave(slot,out,&live) == ReadSave::Recovered);
        } else {
            assert(writeSave(slot,j,live) == WriteSave::Saved);
        }
        install(key, future[slot]);
        const auto untouched = storage;
        ++j.steps;
        out = j;
        assert(readSave(slot,out) == ReadSave::Newer && same(j,out));
        for (auto intent : {WriteSave::Saved, WriteSave::Missing, WriteSave::Damaged, WriteSave::BackupOnly})
            assert(writeSave(slot,j,live,intent) == WriteSave::Newer);
        storage.size[key^1] = 0;
        assert(readSave(slot,out) == ReadSave::Newer && same(j,out));
        assert(writeSave(slot,j,live) == WriteSave::Newer);
        assert(storage.writes == untouched.writes);
        assert(!std::memcmp(storage.data, untouched.data, sizeof(storage.data)));
    }
}

void rotationAndXP() {
    storage = {};
    Journey j = example(), out;
    j.streak = j.best = 99;
    j.level[0] = j.level[1] = 9;
    SaveRevision revision;
    for (int rotation = 0; rotation < 30; ++rotation) {
        j.rotation = rotation;
        for (int xp = 0; xp < 32; ++xp) {
            j.xp[0] = xp;
            j.xp[1] = 31-xp;
            assert(writeSave(0,j,revision) == WriteSave::Saved);
            assert(readSave(0,out) == ReadSave::Loaded && same(j,out));
        }
    }
}

void validation() {
    storage = {};
    auto bad = [](auto change) {
        Journey j = example();
        change(j);
        assert(!writeSave(0, j));
    };
    bad([](Journey& j){ j.caches = 8; });
    bad([](Journey& j){ j.circuit = 10; });
    bad([](Journey& j){ j.circuit = 8; });
    bad([](Journey& j){ j.best = 49; });
    bad([](Journey& j){ j.best = 100; });
    bad([](Journey& j){ j.rotation = 30; });
    bad([](Journey& j){ j.streak = j.best = j.circuit = 0; });
    bad([](Journey& j){ j.lead = 6; });
    bad([](Journey& j){ j.lead = 2; });
    bad([](Journey& j){ j.facing = 4; });
    bad([](Journey& j){ j.safeSteps = 4; });
    bad([](Journey& j){ j.grassSteps = 6; });
    bad([](Journey& j){ j.level[3] = 11; });
    bad([](Journey& j){ j.xp[0] = 1; });
    bad([](Journey& j){ j.xp[2] = 1; });
    bad([](Journey& j){ j.xp[5] = xpGoal(7); });
    bad([](Journey& j){ j.x = 255; });
    bad([](Journey& j){ j.x = j.y = 0; });
    assert(storage.writes == 0);

    // Even a correctly checksummed record from the other slot is invalid.
    Journey j = example();
    assert(writeSave(0, j));
    std::memcpy(storage.data[2], storage.data[0], 32);
    storage.size[2] = 32;
    assert(readSave(1, j) == ReadSave::Damaged);
}
} // namespace

int main() {
    slotsAndFailures();
    interruptedReplacement();
    lostLatest();
    revisions();
    migration();
    upgradeFromV2();
    upgradeFromV3();
    generationRollover();
    newerVersion();
    rotationAndXP();
    validation();
    std::puts("Save tests passed, including 256 bit flips, v1-v3 migration, future saves, rotation and interrupted repair.");
}
