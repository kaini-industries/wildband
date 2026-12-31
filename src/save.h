#pragma once
#include "training.h"

namespace wb {
enum class ReadSave : uint8_t { Empty, Loaded, Recovered, Damaged, Unavailable, Newer, BackupOnly };
enum class WriteSave : uint8_t {
    Saved, Missing, Damaged, Conflict, ReadError, WriteError, Busy, Offline, BackupOnly, Newer,
    Partial // Current journey verified in one v4 record. Retry to finish the pair.
};

// Keep both records last loaded or committed. Generations can repeat after
// a reset or rollback. An all-zero entry means no valid record was seen.
struct SaveRevision {
    uint8_t bytes[32]{}, previous[32]{};
    bool legacy = false;
    bool matches(const Journey& j) const;
};

// Only Loaded and Recovered replace the caller's journey. Slots 0 and 1
// belong to the two browser consoles. The handheld uses slot 0.
ReadSave readSave(uint8_t slot, Journey& j, SaveRevision* revision = nullptr);
// Recheck a clean title snapshot. Preserve both journey and revision if the
// latest was lost and memory can still restore it.
ReadSave refreshSave(uint8_t slot, Journey& j, SaveRevision& revision);
bool saveSupported();
// Replacement requires confirmation for the specific condition observed.
WriteSave writeSave(uint8_t slot, const Journey& j, SaveRevision& revision,
                    WriteSave replace = WriteSave::Saved);

#if !defined(ESP_PLATFORM) && !defined(ARDUINO_ARCH_ESP32) && !defined(__EMSCRIPTEN__)
// Current pairs for slots 0 and 1, then the two read-only legacy pairs.
namespace save_test {
struct Memory {
    uint8_t data[8][32]{};
    uint8_t size[8]{};
    unsigned writes = 0;
    unsigned failWrite = 0, failVerification = 0; // One-based write numbers.
    bool readable = true, writable = true;
};
extern Memory storage;
}
// Native fixture setup only. The game always uses its own loaded revision.
inline bool writeSave(uint8_t slot, const Journey& j) {
    Journey ignored;
    SaveRevision revision;
    readSave(slot, ignored, &revision);
    return writeSave(slot, j, revision) == WriteSave::Saved;
}
#endif
}
