#include "game.h"
#include "world.h"
#include <cstring>

namespace wb {
void Game::toast(const char* message) {
    notice_ = message;
    noticeAt_ = now_;
}

const char* Game::saveMessage() const {
    switch (write_) {
    case WriteSave::Saved: return "Progress saved.";
    case WriteSave::Partial: return dirty_ ? "Changes pending. P to save." : "One copy saved. P to retry.";
    case WriteSave::Missing: return "Save records missing.";
    case WriteSave::Damaged: return "Save records damaged.";
    case WriteSave::BackupOnly: return "Only the backup remains.";
    case WriteSave::Conflict:
#if defined(__EMSCRIPTEN__)
        return "Save changed. Export first.";
#else
        return "Save changed. Restart game.";
#endif
    case WriteSave::ReadError: return "Read failed. Retry save.";
    case WriteSave::WriteError: return "Write failed. Retry save.";
    case WriteSave::Busy: return "Save skipped. Try again.";
    case WriteSave::Offline: return "Storage offline. No saves.";
    case WriteSave::Newer: return "Save needs a newer version.";
    }
    return "Unsaved.";
}

const char* Game::trailSaveNotice() const {
    if (saveFailed()) return saveMessage();
    if (revision_.legacy) return "Older save. I Check team, then P.";
    return saved_ == ReadSave::Recovered ? "One copy left. P to repair." : nullptr;
}

bool Game::storeTrip(WriteSave replace) {
    // A tab can retry before the previous warning fades. Keep unrelated
    // trail notices but retire the old warning before updating the status.
    if (page_ == Page::World && notice_) {
        const auto prior = trailSaveNotice();
        if (prior && !std::strcmp(notice_, prior)) notice_ = nullptr;
    }
    // An I/O error at startup could hide an existing save. Never overwrite it.
    const bool offline = saved_ == ReadSave::Unavailable && !revision_.bytes[0];
    write_ = offline ? WriteSave::Offline : writeSave(slot_, trip_, revision_, replace);
    if (write_ == WriteSave::Partial) {
        saved_ = ReadSave::Recovered;
        dirty_ = false; // The journey itself was verified. Only the backup needs work.
    }
    if (saveFailed()) {
        if (page_ == Page::World && !notice_) toast(saveMessage());
        return false;
    }
    saved_ = ReadSave::Loaded;
    dirty_ = false;
    return true;
}

bool Game::checkpoint() {
    // Flying home at camp can request a checkpoint without changing any
    // saved field. It must not implicitly repair or import an older record.
    if (dirty_ && (saved_ == ReadSave::Recovered || revision_.legacy) && revision_.matches(trip_))
        dirty_ = false;
    // Leave unsaved also applies to tab hiding at the title or in a duel.
    // Keep the trip in memory, and resume checkpointing only on Continue.
    if (!dirty_ || page_ == Page::SaveWarning || exitUnsaved_) return !saveFailed();
    return storeTrip();
}

void Game::saveSkipped() {
    if (dirty_ && page_ != Page::SaveWarning && !saveFailed()) write_ = WriteSave::Busy;
}

void Game::manualSave(bool leave) {
    // Explicit saves always check the durable revision, even without changes.
    const bool saved = storeTrip();
    if (saved && leave) {
        go(Page::Home);
    } else if (leave || write_ == WriteSave::Missing || write_ == WriteSave::Damaged ||
               write_ == WriteSave::BackupOnly) {
        exitUnsaved_ = leave;
        go(Page::SaveWarning);
    } else {
        toWorld(saveMessage());
    }
}

void Game::saveWarning(bool confirm) {
    if (!caught(trip_) || saved_ == ReadSave::Newer) {
        if (confirm && saved_ != ReadSave::Newer) go(Page::Starter,3);
        else go(Page::Home);
    } else if (exitUnsaved_) {
        if (confirm) go(Page::Home);
        else {
            exitUnsaved_ = false;
            go(Page::TrailMenu, 3);
        }
    } else {
        // Recheck under the same lock as the write. Another session may
        // have restored the adventure while this question was on screen.
        if (confirm) storeTrip(write_);
        toWorld(confirm ? saveMessage() : nullptr);
    }
}

void Game::toWorld(const char* message) {
    go(Page::World);
    moved_ = now_ - 200;
    approaching_ = false;
    toast(message);
}

void Game::enterTrail() {
    const bool keep = keepTrip();
    exitUnsaved_ = false;
    // Another tab may have saved since this title opened. Never replace
    // unsaved play, or trade a restorable checkpoint for its backup.
    if (!keep) {
        saved_ = refreshSave(slot_, trip_, revision_);
        write_ = WriteSave::Saved;
        if (saved_ == ReadSave::Newer) {
            go(Page::SaveWarning);
            return;
        }
        if (caught(trip_)) {
            if (saved_ == ReadSave::BackupOnly) write_ = WriteSave::BackupOnly;
            else if (saved_ == ReadSave::Empty) write_ = WriteSave::Missing;
            else if (saved_ == ReadSave::Damaged) write_ = WriteSave::Damaged;
            else if (saved_ == ReadSave::Unavailable) write_ = WriteSave::ReadError;
        }
    }
    if (caught(trip_)) {
        // The target lives in this tab. A checkpoint loaded from another
        // tab can already include the upgrade we're still looking for.
        if (tracking_ && (trip_.caches & (1 << (tracking_-1)))) tracking_ = 0;
        // Leave a surviving checkpoint untouched until an explicit save or
        // a gameplay change. Another tab may still have the lost progress.
        if (!saveSupported()) write_ = WriteSave::Offline;
        toWorld(trailSaveNotice());
    } else {
        if (!saveSupported()) saved_ = ReadSave::Unavailable;
        if (saved_ == ReadSave::Empty) go(Page::Starter,3); // Bramble is easy to learn.
        else go(Page::SaveWarning);
    }
}

void Game::newTrip() {
    trip_ = Journey{};
    trip_.lead = cursor_;
    trip_.level[cursor_] = 1;
    trip_.x = world::SpawnX;
    trip_.y = world::SpawnY;
    dirty_ = true;
    storeTrip(saved_ == ReadSave::Damaged ? WriteSave::Damaged : WriteSave::Saved);
    toWorld(saveFailed() ? saveMessage() : nullptr);
}

void Game::walk(uint8_t direction) {
    static constexpr int dx[] = {0,-1,1,0}, dy[] = {1,0,0,-1};
    const int x = trip_.x + dx[direction], y = trip_.y + dy[direction];
    dirty_ |= trip_.facing != direction;
    trip_.facing = direction;
    gated_ = true;
    notice_ = nullptr;
    if (!world::walkable(x,y)) {
        moved_ = now_-200;
        if (const char* local = world::hint(trip_.x,trip_.y)) toast(local);
        return;
    }
    trip_.x = x;
    trip_.y = y;
    ++trip_.steps;
    dirty_ = true;
    moved_ = now_;
    if (trip_.safeSteps) --trip_.safeSteps;
    else if (world::wild(x,y)) {
        // Guarantee a first find and cap the wait at six grass steps.
        if (trip_.firstGrass || ++trip_.grassSteps >= 6 || random()%100 < 27) prepareWild();
    }
    if (trip_.steps%32 == 0) checkpoint();
}

void Game::look() {
    if (world::wild(trip_.x,trip_.y)) {
        prepareWild();
        beginWild();
        return;
    }
    if (visit()) return;
    const auto local = world::hint(trip_.x,trip_.y);
    toast(local ? local : "Search the tall grass for creatures.");
}

void Game::prepareWild() {
    // The approach can be checkpointed before a fight appears. Preserve
    // the first encounter or guarantee the next grass tile on a reload.
    if (!trip_.firstGrass) trip_.grassSteps = 5;
    dirty_ = approaching_ = true;
}

void Game::beginWild() {
    approaching_ = false;
    trip_.grassSteps = 0;
    trip_.firstGrass = false;
    dirty_ = true;
    foe_ = encounter(trip_,world::region(trip_.x,trip_.y),random());
    go(Page::Wild);
}

void Game::wildTurn() {
    choice_ = WildMove(cursor_);
    if (!available(trip_,foe_,choice_)) return;
    prior_ = foe_;
    if (!playWild(trip_,foe_,choice_,random())) return;
    animatedAt_ = now_;
    animation_ = gated_ = true;
    if (foe_.result == WildResult::Playing) return;
    trip_.safeSteps = 3;
    if (foe_.result == WildResult::Lost) {
        trip_.x = world::SpawnX;
        trip_.y = world::SpawnY;
        trip_.facing = 0;
    }
    dirty_ = true;
    checkpoint();
}
} // namespace wb
