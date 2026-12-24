#include "wal/recovery_manager.h"

#include <chrono>
#include <stdexcept>

namespace minidb {

// Replay an individual WAL record

void RecoveryManager::replayRecord(
    const LogRecord& record,
    RecordStore& store,
    RecoveryStats& stats
) {

    switch (record.type) {

        case LogType::PUT: {

            auto existing = store.get(record.key);

            // Skip if the intended value
            // is already present

            if (existing.has_value() &&
                existing.value() == record.value) {

                ++stats.skippedOperations;

            } else {

                store.put(
                    record.key,
                    record.value
                );
            }

            ++stats.putOperations;

            break;
        }

        case LogType::DELETE: {

            // Deleting an absent key is safe

            if (!store.remove(record.key)) {

                ++stats.skippedOperations;
            }

            ++stats.deleteOperations;

            break;
        }

        default:

            throw std::runtime_error(
                "Unsupported WAL operation"
            );
    }

    ++stats.recordsProcessed;

    stats.lastReplayedLSN = record.lsn;
}

// Recover database from WAL

RecoveryStats RecoveryManager::recover(
    WALManager& wal,
    RecordStore& store
) {

    auto start =
        std::chrono::steady_clock::now();

    RecoveryStats stats;

    stats.recoveredIncompleteTail =
        wal.hasRecoveredTail();

    // Read and validate the complete WAL
    // before modifying database records

    auto records = wal.readAll();

    // Replay operations in sequence order

    for (const auto& record : records) {

        replayRecord(
            record,
            store,
            stats
        );
    }

    // Flush recovered database state

    store.flush();

    auto end =
        std::chrono::steady_clock::now();

    stats.recoveryTimeMs =
        std::chrono::duration<
            double,
            std::milli
        >(end - start).count();

    return stats;
}

}