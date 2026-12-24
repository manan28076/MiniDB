#pragma once

#include <cstddef>

#include "wal/wal_manager.h"
#include "storage/record_store.h"

namespace minidb {

struct RecoveryStats {

    std::size_t recordsProcessed = 0;

    std::size_t putOperations = 0;

    std::size_t deleteOperations = 0;

    std::size_t skippedOperations = 0;

    LSN lastReplayedLSN = 0;

    double recoveryTimeMs = 0.0;

    bool recoveredIncompleteTail = false;
};

class RecoveryManager {
public:

    static RecoveryStats recover(
        WALManager& wal,
        RecordStore& store
    );

private:

    static void replayRecord(
        const LogRecord& record,
        RecordStore& store,
        RecoveryStats& stats
    );
};

}