// NVS error handling and CRC-32 adapted from Cardputer ADV Chess. See LICENSE.chess.
#include "save.h"
#include "world.h"
#include "circuit.h"
#include <cstring>

#if defined(ESP_PLATFORM) || defined(ARDUINO_ARCH_ESP32)
#include "nvs_guard.h"
#include <nvs.h>
#elif defined(__EMSCRIPTEN__)
#include "game.h"
#include <emscripten.h>

// The browser edition is one offline file. Storage can be disabled even if
// the API exists, or a write can fail after a successful read.
EM_JS(int, wbLocksAvailable, (), {
    return Module['wbLocksAvailable'] ? 1 : 0;
});

EM_JS(int, wbHasLock, (int slot), {
    return Module['wbLockedSlot'] === slot ? 1 : 0;
});

EM_JS(int, wbReadRecord, (const char* key, uint8_t* out, int size), {
    try {
        const text = localStorage.getItem('wildband.' + UTF8ToString(key));
        if (text === null) return 0;
        if (text.length !== 2 * size || /[^0-9a-f]/i.test(text)) return 2;
        for (let i = 0; i < size; ++i) {
            HEAPU8[out+i] = parseInt(text.slice(2*i, 2*i+2), 16);
        }
        return 1;
    } catch (error) { return 3; }
});

EM_JS(int, wbWriteRecord, (const char* key, const uint8_t* src, int size), {
    try {
        let text = "";
        for (let i = 0; i < size; ++i) {
            text += HEAPU8[src+i].toString(16).padStart(2, '0');
        }
        localStorage.setItem('wildband.' + UTF8ToString(key), text);
        return 1;
    } catch (error) { return 0; }
});
#else
namespace wb::save_test { Memory storage; }
#endif

namespace wb {
namespace {
// Exact wire layout, independent of compiler padding or native endianness.
// WB, format, slot, generation LE32, x/y/flags/lead, levels, XP, steps LE32, CRC LE32.
// V1 stored facing alone. V2 uses its spare bits for encounter timing.
static_assert(Count == 6, "A roster change requires a save format migration");
// V3 keeps the record size. The high halves of the six level bytes
// store the circuit, signal boxes and the two tower counters.
// V4 stores the encore rotation in five spare bits of the first two XP
// bytes (maximum saved XP is 31).
constexpr uint8_t Version = 4;
constexpr uint8_t Rotations = Count * (Count - 1);
constexpr uint8_t LegacyOffset = 4;
using Bytes = decltype(SaveRevision::bytes);
struct Record : SaveRevision {
    Journey journey{};
};
enum class Status { Missing = 0, Found = 1, Invalid = 2, IoError = 3 };

#if defined(ESP_PLATFORM) || defined(ARDUINO_ARCH_ESP32) || defined(__EMSCRIPTEN__)
constexpr const char* Keys[] = {"trail0a", "trail0b", "trail1a", "trail1b",
                                "journey0a", "journey0b", "journey1a", "journey1b"};
#endif

Status fetch(uint8_t index, Bytes& out) {
#if defined(ESP_PLATFORM) || defined(ARDUINO_ARCH_ESP32)
    if (!nvsReady()) return Status::IoError;
    nvs_handle_t handle;
    esp_err_t err = nvs_open("wildband", NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return Status::Missing;
    if (err != ESP_OK) return Status::IoError;
    size_t size = sizeof(out);
    err = nvs_get_blob(handle, Keys[index], out, &size);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return Status::Missing;
    if (err == ESP_ERR_NVS_INVALID_LENGTH || err == ESP_ERR_NVS_TYPE_MISMATCH)
        return Status::Invalid;
    if (err != ESP_OK) return Status::IoError;
    return size == sizeof(out) ? Status::Found : Status::Invalid;
#elif defined(__EMSCRIPTEN__)
    return Status(wbReadRecord(Keys[index], out, sizeof(out)));
#else
    auto& mem = save_test::storage;
    if (!mem.readable) return Status::IoError;
    if (!mem.size[index]) return Status::Missing;
    if (mem.size[index] != sizeof(out)) return Status::Invalid;
    std::memcpy(out, mem.data[index], sizeof(out));
    return Status::Found;
#endif
}

bool store(uint8_t index, const Bytes& data) {
    if (index >= LegacyOffset) return false; // Older releases own those keys.
#if defined(ESP_PLATFORM) || defined(ARDUINO_ARCH_ESP32)
    if (!nvsReady()) return false;
    nvs_handle_t handle;
    if (nvs_open("wildband", NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(handle, Keys[index], data, sizeof(data));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err == ESP_OK;
#elif defined(__EMSCRIPTEN__)
    return wbWriteRecord(Keys[index], data, sizeof(data)) != 0;
#else
    auto& mem = save_test::storage;
    if (!mem.writable || mem.failWrite == mem.writes+1) return false;
    std::memcpy(mem.data[index], data, sizeof(data));
    mem.size[index] = sizeof(data);
    ++mem.writes;
    if (mem.failVerification == mem.writes) mem.readable = false;
    return true;
#endif
}

uint32_t checksum(const Bytes& bytes) {
    uint32_t crc = 0xffffffffu;
    for (int i = 0; i < 28; ++i) {
        crc ^= bytes[i];
        for (int j = 0; j < 8; ++j)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return ~crc;
}
void put32(uint8_t* dst, uint32_t value) {
    for (int i = 0; i < 4; ++i) dst[i] = uint8_t(value >> (8*i));
}
uint32_t get32(const uint8_t* src) {
    uint32_t value = 0;
    for (int i = 0; i < 4; ++i) value |= uint32_t(src[i]) << (8*i);
    return value;
}

bool validJourney(const Journey& j) {
    if (j.lead >= Count || !j.level[j.lead] || j.facing > 3 ||
        j.safeSteps > 3 || j.grassSteps > 5 ||
        !world::walkable(j.x, j.y) || j.circuit > circuit::Stages || j.caches > 7 ||
        j.streak > j.best || j.best > circuit::MaxStreak || j.rotation >= Rotations ||
        ((j.best || j.rotation) && j.circuit != circuit::Stages)) return false;
    for (int i = 0; i < Count; ++i) {
        if (j.level[i] > 10) return false;
        if (j.level[i] == 0 || j.level[i] == 10) {
            if (j.xp[i] != 0) return false;
        } else if (j.xp[i] >= xpGoal(j.level[i])) return false;
    }
    return true;
}

bool validHeader(const Bytes& d, uint8_t slot) {
    return d[0] == 'W' && d[1] == 'B' && d[2] && d[3] == slot &&
           get32(d + 28) == checksum(d);
}

bool decode(Record& r) {
    const auto& d = r.bytes;
    auto& j = r.journey;
    j.x = d[8];
    j.y = d[9];
    j.facing = d[2] == 1 ? d[10] : d[10] & 3;
    j.lead = d[11];
    std::memcpy(j.level, d + 12, Count);
    if (d[2] >= 3) {
        j.circuit = d[12] >> 4;
        j.caches = d[13] >> 4;
        j.streak = (d[14] >> 4) | (d[15] & 0xf0);
        j.best = (d[16] >> 4) | (d[17] & 0xf0);
        for (auto& level : j.level) level &= 15;
    }
    std::memcpy(j.xp, d + 18, Count);
    if (d[2] >= 4) {
        j.rotation = (d[18] >> 5) | ((d[19] >> 5) << 3);
        j.xp[0] &= 31;
        j.xp[1] &= 31;
    } else {
        j.rotation = j.streak % Rotations;
    }
    j.steps = get32(d + 24);
    if (d[2] == 1) {
        if (!validJourney(j)) return false;
        // Old records cannot distinguish an unfought starter from a team
        // that only fled or lost. Preserve the first find in either case.
        j.firstGrass = caught(j) == 1 && j.level[j.lead] == 1 && !j.xp[j.lead];
        j.safeSteps = j.firstGrass ? 0 : 3;
    } else {
        j.firstGrass = (d[10] & 4) != 0;
        j.safeSteps = (d[10] >> 3) & 3;
        j.grassSteps = d[10] >> 5;
        if (!validJourney(j)) return false;
    }
    return true;
}

void encodeJourney(const Journey& j, Bytes& data) {
    data[8] = j.x;
    data[9] = j.y;
    data[10] = j.facing | (j.firstGrass << 2) | (j.safeSteps << 3) | (j.grassSteps << 5);
    data[11] = j.lead;
    std::memcpy(data + 12, j.level, Count);
    data[12] |= j.circuit << 4;
    data[13] |= j.caches << 4;
    data[14] |= (j.streak & 15) << 4;
    data[15] |= j.streak & 0xf0;
    data[16] |= (j.best & 15) << 4;
    data[17] |= j.best & 0xf0;
    std::memcpy(data + 18, j.xp, Count);
    data[18] |= (j.rotation & 7) << 5;
    data[19] |= (j.rotation >> 3) << 5;
    put32(data + 24, j.steps);
}

bool sameJourney(const Bytes& a, const Bytes& b) {
    return !std::memcmp(a + 8, b + 8, 20);
}

// An unreadable key might hold the newest copy. Neither an I/O failure nor
// an intact record from a future release authorizes a repair.
ReadSave scanPair(uint8_t slot, uint8_t first, Record& current, uint8_t& target) {
    target = first;
    bool found = false, invalid = false;
    for (uint8_t i = first; i < first+2; ++i) {
        Record r;
        const Status status = fetch(i, r.bytes);
        if (status == Status::IoError) return ReadSave::Unavailable;
        if (status == Status::Missing) {
            // Fill a missing key first. If replacement is interrupted, the
            // damaged key will still signal the need to finish the repair.
            if (invalid) target = i;
            continue;
        }
        if (status == Status::Invalid || !validHeader(r.bytes, slot)) {
            invalid = true;
            continue;
        }
        if (r.bytes[2] > Version) return ReadSave::Newer;
        if (!decode(r)) {
            invalid = true;
            continue;
        }
        // Adjacent generations remain ordered over a 32-bit counter wrap.
        const uint32_t delta = get32(r.bytes+4) - get32(current.bytes+4);
        if (!found || (delta && delta < 0x80000000u)) {
            if (found) std::memcpy(r.previous, current.bytes, sizeof(r.previous));
            current = r;
            target = i ^ 1;
            found = true;
        } else {
            std::memcpy(current.previous, r.bytes, sizeof(current.previous));
        }
    }
    if (!found) return invalid ? ReadSave::Damaged : ReadSave::Empty;
    // Only pre-v4 releases intentionally left the first save unpaired.
    const bool firstSave = current.bytes[2] < 4 && get32(current.bytes + 4) == 1;
    return invalid || (!current.previous[0] && !firstSave) ? ReadSave::Recovered : ReadSave::Loaded;
}

ReadSave scan(uint8_t slot, Record& current, uint8_t& target, const SaveRevision& known) {
    if (slot > 1) return ReadSave::Unavailable;
    const auto status = scanPair(slot, 2*slot, current, target);
    // A single committed new record takes precedence over both legacy
    // records. If this session already saw v4, never silently fall back
    // to a legacy record when the current pair disappears.
    if ((known.bytes[0] && !known.legacy) ||
        (status != ReadSave::Empty && status != ReadSave::Damaged))
        return status;
    uint8_t ignored;
    const auto old = scanPair(slot, LegacyOffset + 2*slot, current, ignored);
    if (old == ReadSave::Empty) return status;
    if (old == ReadSave::Loaded || old == ReadSave::Recovered) {
        current.legacy = true;
        if (status == ReadSave::Damaged) return ReadSave::Recovered;
    }
    return old;
}

// A lost latest record is recoverable only while the sole survivor
// exactly matches our known backup. Recheck this on confirmation.
bool backupOnly(const SaveRevision& current, const SaveRevision& known) {
    return current.legacy == known.legacy && current.bytes[0] && !current.previous[0] &&
           !std::memcmp(current.bytes, known.previous, sizeof(current.bytes)) &&
           std::memcmp(current.bytes, known.bytes, sizeof(current.bytes));
}
} // namespace

bool SaveRevision::matches(const Journey& j) const {
    if (!bytes[0]) return false;
    Bytes data{};
    encodeJourney(j,data);
    if (bytes[2] == Version) return sameJourney(data,bytes);
    // Compare imported checkpoints using today's encounter and tower fields.
    Record old;
    std::memcpy(old.bytes,bytes,sizeof(bytes));
    if (!decode(old)) return false;
    encodeJourney(old.journey,old.bytes);
    return sameJourney(data,old.bytes);
}

ReadSave readSave(uint8_t slot, Journey& j, SaveRevision* revision) {
    SaveRevision latest;
    const auto status = refreshSave(slot, j, latest);
    if (revision) *revision = latest;
    return status;
}

ReadSave refreshSave(uint8_t slot, Journey& j, SaveRevision& revision) {
    Record current;
    uint8_t target;
    const auto status = scan(slot, current, target, revision);
    if (status == ReadSave::Loaded || status == ReadSave::Recovered) {
        if (backupOnly(current, revision)) return ReadSave::BackupOnly;
        j = current.journey;
        revision = current;
    }
    return status;
}

bool saveSupported() {
#if defined(__EMSCRIPTEN__)
    return wbLocksAvailable();
#else
    return true;
#endif
}

WriteSave writeSave(uint8_t slot, const Journey& j, SaveRevision& revision, WriteSave replace) {
    if (!validJourney(j)) return WriteSave::WriteError;
#if defined(__EMSCRIPTEN__)
    // play.html holds this slot's exclusive Web Lock across scan, compare,
    // write and verification, including saves from lifecycle callbacks.
    if (!saveSupported()) return WriteSave::Offline;
    if (!wbHasLock(slot)) return WriteSave::Busy;
#endif
    Record current;
    uint8_t target;
    const auto status = scan(slot, current, target, revision);
    if (status == ReadSave::Unavailable) return WriteSave::ReadError;
    if (status == ReadSave::Newer) return WriteSave::Newer;
    const bool restoring = backupOnly(current, revision);
    if (restoring) {
        if (replace != WriteSave::BackupOnly) return WriteSave::BackupOnly;
    } else if (replace == WriteSave::BackupOnly) {
        return WriteSave::Conflict;
    } else if (status == ReadSave::Empty) {
        if (revision.bytes[0] && replace != WriteSave::Missing) return WriteSave::Missing;
    } else if (status == ReadSave::Damaged) {
        if (replace != WriteSave::Damaged) return WriteSave::Damaged;
    } else if (current.legacy != revision.legacy ||
               std::memcmp(current.bytes, revision.bytes, sizeof(current.bytes))) {
        return WriteSave::Conflict;
    }

    Bytes data = {'W', 'B', Version, slot};
    encodeJourney(j,data);
    const bool matches = !current.legacy && !restoring && current.bytes[2] == Version &&
                         sameJourney(data,current.bytes);
    if (matches && status == ReadSave::Loaded) return WriteSave::Saved;

    // First save, migration and replacement each establish a fresh pair.
    // Commit the latest state first so even a single write is recoverable.
    uint32_t generation = get32((restoring ? revision.bytes : current.bytes) + 4);
    const int copies = current.legacy || !current.bytes[0] ? 2 : 1;
    for (int i = 0; i < copies; ++i) {
        // Either the first pass verified this exact journey, or a retry
        // just found it on disk. A failed update to a newer journey is
        // still a full failure, even if an older checkpoint survives.
        const bool verified = i != 0 || matches;
        const auto failure = verified ? WriteSave::Partial : WriteSave::WriteError;
        put32(data + 4, ++generation);
        put32(data + 28, checksum(data));
        if (!store(target, data)) return failure;
        Bytes verify;
        const Status check = fetch(target, verify);
        if (check != Status::IoError &&
            (check != Status::Found || std::memcmp(verify, data, sizeof(data))))
            return failure;
        // The store acknowledged the commit. Even if read-back is offline,
        // a retry can revalidate these exact bytes before doing anything.
        if (!i && current.legacy) std::memset(revision.previous, 0, sizeof(data));
        else std::memcpy(revision.previous, i ? revision.bytes : current.bytes, sizeof(data));
        std::memcpy(revision.bytes, data, sizeof(data));
        revision.legacy = false;
        if (check == Status::IoError) return verified ? WriteSave::Partial : WriteSave::ReadError;
        target ^= 1;
    }
    return WriteSave::Saved;
}

#if defined(__EMSCRIPTEN__)
// A portable file contains one journey, never a copy of the destination's
// revision history. Assign generations only through the normal locked writer.
Game::Export Game::exportJourney(SaveRevision& file) {
    if (page_ != Page::Home && page_ != Page::World && page_ != Page::TrailMenu &&
        page_ != Page::SaveWarning) return Export::Empty;
    if (page_ == Page::SaveWarning && saved_ == ReadSave::Newer) return Export::Newer;
    Journey snapshot = trip_;
    bool fallback = false;
    if (page_ == Page::Home && !keepTrip()) {
        auto revision = revision_;
        const auto status = refreshSave(slot_, snapshot, revision);
        if (status == ReadSave::Newer) return Export::Newer;
        fallback = status != ReadSave::Loaded && status != ReadSave::Recovered;
        if (status == ReadSave::Unavailable && !caught(snapshot)) return Export::Unavailable;
        // A title opened before another tab created this save should now
        // offer Continue. Never discard an existing in-memory backup here.
        if (!fallback && !caught(trip_)) {
            trip_ = snapshot;
            revision_ = revision;
            saved_ = status;
        }
    }
    if (!validJourney(snapshot)) return Export::Empty;
    file = SaveRevision{};
    auto& data = file.bytes;
    data[0] = 'W'; data[1] = 'B'; data[2] = Version; data[3] = slot_;
    encodeJourney(snapshot, data);
    put32(data + 28, checksum(data));
    return fallback ? Export::Fallback : Export::Ready;
}

// Reload only this console, without overwriting either tab's storage or
// resetting a live game on the other console. A conflict needs user consent.
bool Game::reloadJourney() {
    if (page_ != Page::Home || !wbHasLock(slot_) ||
        (keepTrip() && write_ != WriteSave::Conflict)) return false;
    const auto status = refreshSave(slot_, trip_, revision_);
    if (status != ReadSave::Loaded && status != ReadSave::Recovered) return false;
    saved_ = status;
    write_ = WriteSave::Saved;
    dirty_ = exitUnsaved_ = false;
    tracking_ = cursor_ = 0;
    return true;
}

WriteSave Game::importJourney(const SaveRevision& file, bool commit, bool restore) {
    Record incoming;
    const auto& data = file.bytes;
    std::memcpy(incoming.bytes, data, sizeof(data));
    if (data[3] > 1 || !validHeader(data, data[3]) || data[2] != Version || !decode(incoming))
        return WriteSave::WriteError; // Invalid file, distinct from a damaged destination.
    if (page_ != Page::Home || keepTrip()) return WriteSave::Conflict;
    if (!saveSupported() || saved_ == ReadSave::Unavailable) return WriteSave::Offline;
    if (saved_ == ReadSave::Newer) return WriteSave::Newer;
    if (saved_ == ReadSave::Damaged && !restore) return WriteSave::Damaged;
    if (restore && saved_ != ReadSave::Damaged) return WriteSave::Conflict;
    if (!restore && saved_ != ReadSave::Empty && saved_ != ReadSave::Loaded) return WriteSave::BackupOnly;
    if (!commit) return WriteSave::Saved;

    auto revision = revision_;
    const auto result = writeSave(slot_, incoming.journey, revision,
                                  restore ? WriteSave::Damaged : WriteSave::Saved);
    if (result == WriteSave::Conflict) reloadJourney(); // Clean title now shows Continue.
    if (result != WriteSave::Saved && result != WriteSave::Partial) return result;
    trip_ = incoming.journey;
    revision_ = revision;
    saved_ = result == WriteSave::Partial ? ReadSave::Recovered : ReadSave::Loaded;
    write_ = result;
    tracking_ = cursor_ = 0;
    exitUnsaved_ = false;
    return result;
}
#endif
} // namespace wb
