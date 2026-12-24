#pragma once

#include <string>
#include <optional>
#include <vector>
#include <cstdint>
#include <cstddef>
#include <mutex>
#include <shared_mutex>

#include "storage/record_store.h"
#include "wal/wal_manager.h"
#include "wal/recovery_manager.h"

namespace minidb {

struct WALStats {

    std::size_t recordCount = 0;

    std::uintmax_t fileSize = 0;

    LSN nextLSN = 1;

    std::size_t checkpoints = 0;
};

class DatabaseEngine {
public:

    explicit DatabaseEngine(
        const std::string& dbPath,
        std::size_t bufferPoolSize = 64
    );

    DatabaseEngine(const DatabaseEngine&) = delete;

    DatabaseEngine& operator=(
        const DatabaseEngine&
    ) = delete;

    // Database operations

    void put(
        std::uint64_t key,
        const std::string& value
    );

    std::optional<std::string> get(
        std::uint64_t key
    );

    bool remove(std::uint64_t key);

    bool compareAndSwap(
        std::uint64_t key,
        const std::string& expectedValue,
        const std::string& newValue
    );

    std::vector<Record> list();

    std::vector<Record> range(
        std::uint64_t start,
        std::uint64_t end
    );

    // Durability operations

    void flush();

    void checkpoint();

    // WAL and recovery statistics

    WALStats getWALStats() const;

    RecoveryStats getRecoveryStats() const;

    bool isHealthy() const;

    // Storage statistics

    PageId getPageCount() const;

    std::size_t getRecordCount() const;

    std::size_t getFreePageCount() const;

    std::size_t getIndexHeight() const;

    void printIndex() const;

    // Cache statistics

    BufferPoolStats getCacheStats() const;

    std::size_t getBufferPoolSize() const;

    std::size_t getCachedPageCount() const;

    double getCacheHitRatio() const;

    void resetCacheStats();

private:

    // Protects all shared database state

    mutable std::shared_mutex mutex_;

    WALManager wal_;

    RecordStore store_;

    RecoveryStats recoveryStats_;

    std::size_t checkpointCount_ = 0;

    bool failed_ = false;

    // Caller must already hold mutex_

    void ensureHealthy() const;

    void putUnlocked(
        std::uint64_t key,
        const std::string& value
    );
};

} // namespace minidb