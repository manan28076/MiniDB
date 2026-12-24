#include "engine/database_engine.h"
#include "engine/crash_injector.h"

#include <stdexcept>
#include <mutex>
#include <shared_mutex>

namespace minidb {

// ==========================================
// Constructor and automatic recovery
// ==========================================

DatabaseEngine::DatabaseEngine(
    const std::string& dbPath,
    std::size_t bufferPoolSize
)
    : wal_(dbPath + ".wal"),
      store_(dbPath, bufferPoolSize) {

    recoveryStats_ =
        RecoveryManager::recover(wal_, store_);

    store_.sync();
}

// ==========================================
// Health validation
// ==========================================

void DatabaseEngine::ensureHealthy() const {

    if (failed_) {

        throw std::runtime_error(
            "Database engine is unhealthy. "
            "Restart required."
        );
    }
}

// ==========================================
// PUT operation
// ==========================================

void DatabaseEngine::put(
    std::uint64_t key,
    const std::string& value
) {

    std::unique_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    putUnlocked(key, value);
}

// ==========================================
// Private WAL-protected write helper
// ==========================================

void DatabaseEngine::putUnlocked(
    std::uint64_t key,
    const std::string& value
) {

    // Caller must hold exclusive engine lock

    if (value.size() >
        RecordSerializer::MAX_VALUE_SIZE) {

        throw std::invalid_argument(
            "Record value exceeds maximum size"
        );
    }

    try {

        CrashInjector::check(
            CrashPoint::BEFORE_WAL_APPEND
        );

        wal_.appendPut(key, value);

        CrashInjector::check(
            CrashPoint::AFTER_WAL_SYNC
        );

        store_.put(key, value);

        CrashInjector::check(
            CrashPoint::AFTER_DATA_WRITE
        );

    } catch (...) {

        failed_ = true;

        throw;
    }
}

// ==========================================
// Compare-And-Swap operation
// ==========================================

bool DatabaseEngine::compareAndSwap(
    std::uint64_t key,
    const std::string& expectedValue,
    const std::string& newValue
) {

    std::unique_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    if (newValue.size() >
        RecordSerializer::MAX_VALUE_SIZE) {

        throw std::invalid_argument(
            "Record value exceeds maximum size"
        );
    }

    auto currentValue = store_.get(key);

    // Record does not exist

    if (!currentValue.has_value()) {

        return false;
    }

    // Another operation changed the value

    if (currentValue.value() != expectedValue) {

        return false;
    }

    // Expected value matches current value

    putUnlocked(key, newValue);

    return true;
}

// ==========================================
// GET operation
// ==========================================

std::optional<std::string>
DatabaseEngine::get(std::uint64_t key) {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    return store_.get(key);
}

// ==========================================
// DELETE operation
// ==========================================

bool DatabaseEngine::remove(
    std::uint64_t key
) {

    std::unique_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    if (!store_.get(key).has_value()) {

        return false;
    }

    try {

        CrashInjector::check(
            CrashPoint::BEFORE_WAL_APPEND
        );

        wal_.appendDelete(key);

        CrashInjector::check(
            CrashPoint::AFTER_WAL_SYNC
        );

        bool removed = store_.remove(key);

        CrashInjector::check(
            CrashPoint::AFTER_DATA_WRITE
        );

        return removed;

    } catch (...) {

        failed_ = true;

        throw;
    }
}

// ==========================================
// LIST operation
// ==========================================

std::vector<Record> DatabaseEngine::list() {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    return store_.list();
}

// ==========================================
// RANGE operation
// ==========================================

std::vector<Record> DatabaseEngine::range(
    std::uint64_t start,
    std::uint64_t end
) {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    return store_.range(start, end);
}

// ==========================================
// Flush
// ==========================================

void DatabaseEngine::flush() {

    std::unique_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    try {

        wal_.sync();

        store_.sync();

    } catch (...) {

        failed_ = true;

        throw;
    }
}

// ==========================================
// Checkpoint
// ==========================================

void DatabaseEngine::checkpoint() {

    std::unique_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    try {

        wal_.sync();

        store_.sync();

        CrashInjector::check(
            CrashPoint::BEFORE_WAL_RESET
        );

        wal_.resetAfterCheckpoint();

        CrashInjector::check(
            CrashPoint::AFTER_WAL_RESET
        );

        ++checkpointCount_;

    } catch (...) {

        failed_ = true;

        throw;
    }
}

// ==========================================
// WAL statistics
// ==========================================

WALStats DatabaseEngine::getWALStats() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return WALStats{

        wal_.getRecordCount(),

        wal_.getFileSize(),

        wal_.getNextLSN(),

        checkpointCount_
    };
}

// ==========================================
// Recovery statistics
// ==========================================

RecoveryStats
DatabaseEngine::getRecoveryStats() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return recoveryStats_;
}

// ==========================================
// Database health
// ==========================================

bool DatabaseEngine::isHealthy() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return !failed_;
}

// ==========================================
// Storage statistics
// ==========================================

PageId DatabaseEngine::getPageCount() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return store_.getPageCount();
}

std::size_t
DatabaseEngine::getRecordCount() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return store_.getRecordCount();
}

std::size_t
DatabaseEngine::getFreePageCount() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return store_.getFreePageCount();
}

std::size_t
DatabaseEngine::getIndexHeight() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return store_.getIndexHeight();
}

void DatabaseEngine::printIndex() const {

    std::unique_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    store_.printIndex();
}

// ==========================================
// Cache statistics
// ==========================================

BufferPoolStats
DatabaseEngine::getCacheStats() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return store_.getCacheStats();
}

std::size_t
DatabaseEngine::getBufferPoolSize() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return store_.getBufferPoolSize();
}

std::size_t
DatabaseEngine::getCachedPageCount() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return store_.getCachedPageCount();
}

double
DatabaseEngine::getCacheHitRatio() const {

    std::shared_lock<std::shared_mutex> lock(
        mutex_
    );

    return store_.getCacheHitRatio();
}

void DatabaseEngine::resetCacheStats() {

    std::unique_lock<std::shared_mutex> lock(
        mutex_
    );

    ensureHealthy();

    store_.resetCacheStats();
}

} // namespace minidb