
#include <iostream>
#include <thread>
#include <vector>
#include <atomic>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <exception>
#include <chrono>
#include <cstdint>
#include <map>
#include <random>
#include <optional>
#include <iomanip>
#include <utility>

#include "engine/database_engine.h"

using namespace minidb;

constexpr int OPERATIONS_PER_THREAD = 500;

constexpr int KEYS_PER_THREAD = 100;

constexpr int COUNTER_INCREMENTS = 100;

using ReferenceMap =
    std::map<std::uint64_t, std::string>;

// ==========================================
// Assertion helper
// ==========================================

void require(
    bool condition,
    const char* message
) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

// ==========================================
// Parallel execution helper
// ==========================================

template<typename Function>
void runParallel(
    int count,
    Function function
) {
    std::vector<std::exception_ptr> errors(count);

    std::atomic<bool> start{false};

    std::vector<std::jthread> threads;

    threads.reserve(count);

    try {
        for (int t = 0; t < count; ++t) {

            threads.emplace_back([&, t]() {

                while (!start.load()) {
                    std::this_thread::yield();
                }

                try {
                    function(t);

                } catch (...) {
                    errors[t] =
                        std::current_exception();
                }
            });
        }

    } catch (...) {

        start.store(true);

        throw;
    }

    start.store(true);

    for (auto& thread : threads) {
        thread.join();
    }

    for (const auto& error : errors) {

        if (error) {
            std::rethrow_exception(error);
        }
    }
}

// ==========================================
// Database snapshot
// ==========================================

ReferenceMap snapshot(DatabaseEngine& db) {

    ReferenceMap result;

    for (const auto& record : db.list()) {

        auto inserted = result.emplace(
            record.key,
            record.value
        );

        require(
            inserted.second,
            "Duplicate database key"
        );
    }

    return result;
}

// ==========================================
// Workload statistics
// ==========================================

struct WorkloadStats {

    std::size_t puts = 0;

    std::size_t gets = 0;

    std::size_t deletes = 0;

    std::size_t successfulDeletes = 0;

    std::size_t casAttempts = 0;

    std::size_t successfulCAS = 0;

    std::size_t ranges = 0;

    std::size_t total() const {

        return puts +
               gets +
               deletes +
               casAttempts +
               ranges;
    }
};

// ==========================================
// Verify a range against reference model
// ==========================================

void verifyRange(
    DatabaseEngine& db,
    const ReferenceMap& model,
    std::uint64_t first,
    std::uint64_t last
) {
    auto actual = db.range(first, last);

    std::vector<
        std::pair<std::uint64_t, std::string>
    > expected;

    auto it = model.lower_bound(first);

    while (
        it != model.end() &&
        it->first <= last
    ) {
        expected.emplace_back(
            it->first,
            it->second
        );

        ++it;
    }

    require(
        actual.size() == expected.size(),
        "Range size mismatch"
    );

    for (
        std::size_t i = 0;
        i < actual.size();
        ++i
    ) {
        require(
            actual[i].key == expected[i].first,
            "Range key mismatch"
        );

        require(
            actual[i].value == expected[i].second,
            "Range value mismatch"
        );
    }
}

// ==========================================
// Randomized worker
// ==========================================

void runWorker(
    DatabaseEngine& db,
    int threadId,
    ReferenceMap& model,
    WorkloadStats& stats
) {
    // Fixed seed for reproducible workloads

    std::mt19937 rng(
        12345u +
        static_cast<unsigned>(threadId) * 997u
    );

    std::uniform_int_distribution<int>
        operationDistribution(0, 99);

    std::uniform_int_distribution<int>
        keyDistribution(0, KEYS_PER_THREAD - 1);

    std::uint64_t firstKey =
        1000 +
        static_cast<std::uint64_t>(threadId) *
        KEYS_PER_THREAD;

    std::uint64_t lastKey =
        firstKey + KEYS_PER_THREAD - 1;

    for (
        int i = 0;
        i < OPERATIONS_PER_THREAD;
        ++i
    ) {
        int operation =
            operationDistribution(rng);

        std::uint64_t key =
            firstKey + keyDistribution(rng);

        std::string newValue =
            "Thread_" +
            std::to_string(threadId) +
            "_Operation_" +
            std::to_string(i);

        // ==================================
        // 30% PUT
        // ==================================

        if (operation < 30) {

            db.put(key, newValue);

            model[key] = newValue;

            ++stats.puts;
        }

        // ==================================
        // 35% GET
        // ==================================

        else if (operation < 65) {

            auto actual = db.get(key);

            auto expected = model.find(key);

            if (expected == model.end()) {

                require(
                    !actual.has_value(),
                    "GET returned nonexistent key"
                );

            } else {

                require(
                    actual.has_value(),
                    "GET lost existing key"
                );

                require(
                    actual.value() ==
                        expected->second,
                    "GET returned incorrect value"
                );
            }

            ++stats.gets;
        }

        // ==================================
        // 15% DELETE
        // ==================================

        else if (operation < 80) {

            bool expected =
                model.find(key) != model.end();

            bool actual = db.remove(key);

            require(
                actual == expected,
                "DELETE result mismatch"
            );

            if (actual) {

                model.erase(key);

                ++stats.successfulDeletes;
            }

            ++stats.deletes;
        }

        // ==================================
        // 15% CAS
        // ==================================

        else if (operation < 95) {

            auto it = model.find(key);

            bool exists =
                it != model.end();

            // Alternate valid and invalid CAS

            bool useCorrectValue =
                (i % 2 == 0) && exists;

            std::string expectedValue =
                useCorrectValue
                    ? it->second
                    : "__INVALID_EXPECTED_VALUE__";

            bool actual = db.compareAndSwap(
                key,
                expectedValue,
                newValue
            );

            require(
                actual == useCorrectValue,
                "CAS result mismatch"
            );

            if (actual) {

                model[key] = newValue;

                ++stats.successfulCAS;
            }

            ++stats.casAttempts;
        }

        // ==================================
        // 5% RANGE
        // ==================================

        else {

            std::uint64_t rangeEnd = key + 10;

            if (rangeEnd > lastKey) {
                rangeEnd = lastKey;
            }

            verifyRange(
                db,
                model,
                key,
                rangeEnd
            );

            ++stats.ranges;
        }

        if (i % 25 == 0) {
            std::this_thread::yield();
        }
    }
}

// ==========================================
// Stress test for one configuration
// ==========================================

std::size_t runStressConfiguration(
    const std::filesystem::path& directory,
    int threadCount,
    std::size_t bufferPoolSize
) {
    std::string dbPath =
        (
            directory /
            (
                "stress_" +
                std::to_string(threadCount) +
                ".db"
            )
        ).string();

    std::vector<ReferenceMap>
        models(threadCount);

    std::vector<WorkloadStats>
        workerStats(threadCount);

    ReferenceMap expected;

    WorkloadStats combined;

    std::size_t recoveryRecords = 0;

    auto startTime =
        std::chrono::steady_clock::now();

    {
        DatabaseEngine db(
            dbPath,
            bufferPoolSize
        );

        std::atomic<int> completedWorkers{0};

        // One additional checkpoint thread

        runParallel(
            threadCount + 1,
            [&](int threadId) {

                if (threadId == threadCount) {

                    do {

                        db.checkpoint();

                        std::this_thread::sleep_for(
                            std::chrono::milliseconds(10)
                        );

                    } while (
                        completedWorkers.load() <
                        threadCount
                    );

                } else {

                    try {

                        runWorker(
                            db,
                            threadId,
                            models[threadId],
                            workerStats[threadId]
                        );

                    } catch (...) {

                        ++completedWorkers;

                        throw;
                    }

                    ++completedWorkers;
                }
            }
        );

        // Merge independent reference models

        for (const auto& model : models) {

            for (const auto& entry : model) {

                auto inserted =
                    expected.emplace(entry);

                require(
                    inserted.second,
                    "Overlapping worker key ranges"
                );
            }
        }

        // Combine operation statistics

        for (const auto& stats : workerStats) {

            combined.puts += stats.puts;

            combined.gets += stats.gets;

            combined.deletes += stats.deletes;

            combined.successfulDeletes +=
                stats.successfulDeletes;

            combined.casAttempts +=
                stats.casAttempts;

            combined.successfulCAS +=
                stats.successfulCAS;

            combined.ranges += stats.ranges;
        }

        require(
            combined.total() ==
                static_cast<std::size_t>(
                    threadCount *
                    OPERATIONS_PER_THREAD
                ),
            "Operation count mismatch"
        );

        require(
            snapshot(db) == expected,
            "Final database state mismatch"
        );

        require(
            db.getRecordCount() ==
                expected.size(),
            "Final record count mismatch"
        );

        require(
            db.isHealthy(),
            "Database became unhealthy"
        );

        auto cacheStats = db.getCacheStats();

        require(
            cacheStats.evictions > 0,
            "Expected cache evictions"
        );

        require(
            db.getCachedPageCount() <=
                bufferPoolSize,
            "Buffer pool capacity exceeded"
        );

        // Create a known WAL suffix so that
        // recovery is guaranteed to be exercised.

        db.checkpoint();

        constexpr std::uint64_t recoveryKey = 1;

        db.put(
            recoveryKey,
            "Recovery Verification"
        );

        expected[recoveryKey] =
            "Recovery Verification";

        require(
            db.getWALStats().recordCount == 1,
            "Unexpected WAL suffix"
        );

        // Deliberately leave WAL uncheckpointed.
    }

    // ======================================
    // Reopen and verify WAL recovery
    // ======================================

    {
        DatabaseEngine db(
            dbPath,
            bufferPoolSize
        );

        recoveryRecords =
            db.getRecoveryStats()
                .recordsProcessed;

        require(
            recoveryRecords == 1,
            "Expected WAL recovery record"
        );

        require(
            snapshot(db) == expected,
            "Recovery state mismatch"
        );

        require(
            db.getRecordCount() ==
                expected.size(),
            "Recovery record count mismatch"
        );

        db.checkpoint();

        require(
            db.getWALStats().fileSize == 0,
            "Final WAL checkpoint failed"
        );
    }

    // ======================================
    // Verify checkpointed persistence
    // ======================================

    {
        DatabaseEngine db(
            dbPath,
            bufferPoolSize
        );

        require(
            snapshot(db) == expected,
            "Checkpointed persistence mismatch"
        );

        require(
            db.getRecoveryStats()
                .recordsProcessed == 0,
            "Unexpected recovery after checkpoint"
        );
    }

    auto endTime =
        std::chrono::steady_clock::now();

    double elapsedMs =
        std::chrono::duration<
            double,
            std::milli
        >(endTime - startTime).count();

    std::cout
        << "\n[PASS] Stress configuration\n"
        << "       Worker threads: "
        << threadCount << '\n'
        << "       Buffer pool: "
        << bufferPoolSize << " pages\n"
        << "       Operations: "
        << combined.total() << '\n'
        << "       PUT: "
        << combined.puts << '\n'
        << "       GET: "
        << combined.gets << '\n'
        << "       DELETE attempts: "
        << combined.deletes << '\n'
        << "       CAS attempts: "
        << combined.casAttempts << '\n'
        << "       RANGE: "
        << combined.ranges << '\n'
        << "       Final records: "
        << expected.size() << '\n'
        << "       Recovery records: "
        << recoveryRecords << '\n'
        << "       Elapsed time: "
        << std::fixed
        << std::setprecision(2)
        << elapsedMs << " ms\n";

    std::filesystem::remove(dbPath);

    std::filesystem::remove(
        dbPath + ".wal"
    );

    return combined.total();
}

// ==========================================
// Heavy same-key contention test
// ==========================================

void runContentionTest(
    const std::filesystem::path& directory
) {
    constexpr int THREAD_COUNT = 16;

    constexpr std::uint64_t counterKey = 1;

    std::string dbPath =
        (directory / "contention.db").string();

    std::atomic<std::size_t> retries{0};

    int expectedCounter =
        THREAD_COUNT * COUNTER_INCREMENTS;

    {
        DatabaseEngine db(dbPath, 4);

        db.put(counterKey, "0");

        db.checkpoint();

        runParallel(
            THREAD_COUNT,
            [&](int) {

                for (
                    int i = 0;
                    i < COUNTER_INCREMENTS;
                    ++i
                ) {
                    bool success = false;

                    while (!success) {

                        auto current =
                            db.get(counterKey);

                        require(
                            current.has_value(),
                            "Counter record missing"
                        );

                        int number =
                            std::stoi(
                                current.value()
                            );

                        success =
                            db.compareAndSwap(
                                counterKey,
                                current.value(),
                                std::to_string(
                                    number + 1
                                )
                            );

                        if (!success) {

                            ++retries;

                            std::this_thread::yield();
                        }
                    }
                }
            }
        );

        require(
            db.get(counterKey).value() ==
                std::to_string(expectedCounter),
            "Lost updates under heavy contention"
        );

        require(
            db.getRecordCount() == 1,
            "Duplicate counter records"
        );

        require(
            db.getWALStats().recordCount ==
                static_cast<std::size_t>(
                    expectedCounter
                ),
            "Contention WAL count mismatch"
        );

        // Leave WAL intact for recovery.
    }

    // Independently inspect the on-disk WAL.

    {
        WALManager wal(dbPath + ".wal");

        auto records = wal.readAll();

        require(
            records.size() ==
                static_cast<std::size_t>(
                    expectedCounter
                ),
            "On-disk WAL count mismatch"
        );

        for (
            std::size_t i = 0;
            i < records.size();
            ++i
        ) {
            require(
                records[i].lsn ==
                    static_cast<LSN>(i + 1),
                "On-disk WAL LSN mismatch"
            );

            require(
                records[i].type == LogType::PUT,
                "Unexpected WAL operation"
            );

            require(
                records[i].key == counterKey,
                "Unexpected WAL key"
            );

            require(
                records[i].value ==
                    std::to_string(i + 1),
                "Incorrect WAL update ordering"
            );
        }
    }

    {
        DatabaseEngine db(dbPath, 4);

        require(
            db.get(counterKey).value() ==
                std::to_string(expectedCounter),
            "Counter recovery failed"
        );

        require(
            db.getRecoveryStats()
                .recordsProcessed ==
                    static_cast<std::size_t>(
                        expectedCounter
                    ),
            "Counter WAL replay mismatch"
        );

        db.checkpoint();
    }

    std::cout
        << "\n[PASS] Heavy same-key contention\n"
        << "       Worker threads: "
        << THREAD_COUNT << '\n'
        << "       Successful increments: "
        << expectedCounter << '\n'
        << "       CAS retries: "
        << retries.load() << '\n'
        << "       Final counter: "
        << expectedCounter << '\n'
        << "       On-disk WAL ordering: Verified\n"
        << "       Lost updates: 0\n";

    std::filesystem::remove(dbPath);

    std::filesystem::remove(
        dbPath + ".wal"
    );
}

// ==========================================
// Main
// ==========================================

int main() {

    try {

        auto uniqueId =
            std::chrono::steady_clock::now()
                .time_since_epoch().count();

        auto testDirectory =
            std::filesystem::current_path() /
            (
                "minidb_stress_test_" +
                std::to_string(uniqueId)
            );

        require(
            std::filesystem::create_directory(
                testDirectory
            ),
            "Could not create stress test directory"
        );

        std::cout
            << "MiniDB Multithreaded Stress Tests\n"
            << "=================================\n";

        std::vector<int> threadCounts = {
            1, 2, 4, 8, 16
        };

        std::vector<std::size_t> poolSizes = {
            4, 8, 16, 32, 64
        };

        std::size_t totalOperations = 0;

        for (
            std::size_t i = 0;
            i < threadCounts.size();
            ++i
        ) {
            totalOperations +=
                runStressConfiguration(
                    testDirectory,
                    threadCounts[i],
                    poolSizes[i]
                );
        }

        runContentionTest(testDirectory);

        require(
            totalOperations == 15500,
            "Incorrect total operation count"
        );

        std::filesystem::remove(testDirectory);

        std::cout
            << "\n=================================\n"
            << "All Stress Tests passed!\n"
            << "Configurations tested: 5\n"
            << "Randomized operations: "
            << totalOperations << '\n'
            << "Atomic counter increments: 1600\n"
            << "Total workload operations: "
            << totalOperations + 1600 << '\n'
            << "=================================\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}
