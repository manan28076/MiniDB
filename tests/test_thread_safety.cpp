#include <iostream>
#include <thread>
#include <vector>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <atomic>
#include <exception>
#include <chrono>
#include <cstdint>

#include "engine/database_engine.h"

using namespace minidb;

constexpr int THREAD_COUNT = 4;

constexpr int RECORDS_PER_THREAD = 100;

constexpr int TOTAL_RECORDS =
    THREAD_COUNT * RECORDS_PER_THREAD;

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
// Generate unique keys
// ==========================================

std::uint64_t makeKey(
    int threadId,
    int recordId
) {

    return static_cast<std::uint64_t>(
        threadId * RECORDS_PER_THREAD +
        recordId + 1
    );
}

// ==========================================
// Parallel execution helper
// ==========================================

template<typename Function>
void runParallel(Function function) {

    std::vector<std::jthread> threads;

    std::vector<std::exception_ptr>
        errors(THREAD_COUNT);

    std::atomic<bool> start{false};

    threads.reserve(THREAD_COUNT);

    try {

        for (int t = 0; t < THREAD_COUNT; ++t) {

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
// Main testing function
// ==========================================

int main() {

    try {

        auto uniqueId =
            std::chrono::steady_clock::now()
                .time_since_epoch().count();

        auto testDirectory =
            std::filesystem::current_path() /
            ("minidb_thread_test_" +
             std::to_string(uniqueId));

        require(
            std::filesystem::create_directory(
                testDirectory
            ),
            "Could not create isolated test directory"
        );

        const std::string dbPath =
            (testDirectory / "thread_test.db")
                .string();

        {

            DatabaseEngine db(dbPath, 16);

            // ==================================
            // Test 1: Concurrent inserts
            // ==================================

            runParallel([&](int threadId) {

                for (
                    int i = 0;
                    i < RECORDS_PER_THREAD;
                    ++i
                ) {

                    auto key =
                        makeKey(threadId, i);

                    db.put(
                        key,
                        "Value_" +
                        std::to_string(key)
                    );
                }
            });

            require(
                db.getRecordCount() ==
                    TOTAL_RECORDS,
                "Concurrent inserts lost records"
            );

            require(
                db.getWALStats().recordCount ==
                    TOTAL_RECORDS,
                "Incorrect WAL record count"
            );

            require(
                db.getWALStats().nextLSN ==
                    TOTAL_RECORDS + 1,
                "Incorrect next LSN"
            );

            std::cout
                << "[PASS] Concurrent inserts: "
                << TOTAL_RECORDS
                << " records\n";

            // ==================================
            // Test 2: Concurrent reads
            // ==================================

            runParallel([&](int threadId) {

                for (
                    int i = 0;
                    i < RECORDS_PER_THREAD;
                    ++i
                ) {

                    auto key =
                        makeKey(threadId, i);

                    auto value = db.get(key);

                    require(
                        value.has_value(),
                        "Record missing during read"
                    );

                    require(
                        value.value() ==
                            "Value_" +
                            std::to_string(key),
                        "Incorrect concurrent read"
                    );
                }
            });

            std::cout
                << "[PASS] Concurrent reads: "
                << TOTAL_RECORDS
                << " records\n";

            // ==================================
            // Test 3: Concurrent updates
            // ==================================

            runParallel([&](int threadId) {

                for (
                    int i = 0;
                    i < RECORDS_PER_THREAD;
                    ++i
                ) {

                    auto key =
                        makeKey(threadId, i);

                    db.put(
                        key,
                        "Updated_" +
                        std::to_string(key)
                    );
                }
            });

            require(
                db.getRecordCount() ==
                    TOTAL_RECORDS,
                "Updates created duplicate records"
            );

            for (
                int key = 1;
                key <= TOTAL_RECORDS;
                ++key
            ) {

                require(
                    db.get(key).value() ==
                        "Updated_" +
                        std::to_string(key),
                    "Concurrent update lost"
                );
            }

            std::cout
                << "[PASS] Concurrent updates: "
                << TOTAL_RECORDS
                << " records\n";

            // ==================================
            // Test 4: Concurrent statistics
            // ==================================

            runParallel([&](int) {

                for (int i = 0; i < 100; ++i) {

                    require(
                        db.getRecordCount() ==
                            TOTAL_RECORDS,
                        "Incorrect record count"
                    );

                    require(
                        db.isHealthy(),
                        "Database became unhealthy"
                    );

                    auto stats =
                        db.getWALStats();

                    require(
                        stats.recordCount ==
                            TOTAL_RECORDS * 2,
                        "Incorrect WAL statistics"
                    );

                    auto cacheStats =
                        db.getCacheStats();

                    (void)cacheStats;

                    double ratio =
                        db.getCacheHitRatio();

                    require(
                        ratio >= 0.0 &&
                        ratio <= 1.0,
                        "Invalid cache hit ratio"
                    );
                }
            });

            std::cout
                << "[PASS] Concurrent statistics\n";

            // ==================================
            // Test 5: Concurrent deletes
            // ==================================

            runParallel([&](int threadId) {

                for (
                    int i = 0;
                    i < RECORDS_PER_THREAD;
                    i += 2
                ) {

                    auto key =
                        makeKey(threadId, i);

                    require(
                        db.remove(key),
                        "Concurrent delete failed"
                    );
                }
            });

            require(
                db.getRecordCount() ==
                    TOTAL_RECORDS / 2,
                "Incorrect count after deletes"
            );

            for (
                int key = 1;
                key <= TOTAL_RECORDS;
                ++key
            ) {

                auto value = db.get(key);

                if (key % 2 == 1) {

                    require(
                        !value.has_value(),
                        "Deleted record still exists"
                    );

                } else {

                    require(
                        value.has_value(),
                        "Unexpected record deletion"
                    );

                    require(
                        value.value() ==
                            "Updated_" +
                            std::to_string(key),
                        "Remaining record corrupted"
                    );
                }
            }

            std::cout
                << "[PASS] Concurrent deletes: "
                << TOTAL_RECORDS / 2
                << " records\n";

            // ==================================
            // Test 6: Concurrent same-key writes
            // ==================================

            constexpr std::uint64_t sharedKey =
                99999;

            runParallel([&](int threadId) {

                for (int i = 0; i < 20; ++i) {

                    db.put(
                        sharedKey,
                        "Thread_" +
                        std::to_string(threadId)
                    );
                }
            });

            require(
                db.getRecordCount() ==
                    TOTAL_RECORDS / 2 + 1,
                "Duplicate shared-key record"
            );

            auto sharedValue =
                db.get(sharedKey);

            require(
                sharedValue.has_value(),
                "Shared record missing"
            );

            bool validValue = false;

            for (
                int t = 0;
                t < THREAD_COUNT;
                ++t
            ) {

                if (
                    sharedValue.value() ==
                    "Thread_" + std::to_string(t)
                ) {

                    validValue = true;
                }
            }

            require(
                validValue,
                "Shared record corrupted"
            );

            require(
                db.getWALStats().recordCount ==
                    TOTAL_RECORDS * 2 +
                    TOTAL_RECORDS / 2 +
                    THREAD_COUNT * 20,
                "Incorrect final WAL count"
            );

            std::cout
                << "[PASS] Concurrent same-key writes\n";

            // ==================================
            // Test 7: Exception-safe locking
            // ==================================

            bool rejected = false;

            try {

                db.put(
                    88888,
                    std::string(
                        RecordSerializer::
                            MAX_VALUE_SIZE + 1,
                        'X'
                    )
                );

            } catch (
                const std::invalid_argument&
            ) {

                rejected = true;
            }

            require(
                rejected,
                "Invalid record not rejected"
            );

            require(
                db.isHealthy(),
                "Validation error poisoned engine"
            );

            db.put(88888, "Lock Released");

            require(
                db.get(88888).value() ==
                    "Lock Released",
                "Mutex not released after exception"
            );

            std::cout
                << "[PASS] Exception-safe locking\n";

            // ==================================
            // Test 8: Checkpoint
            // ==================================

            db.checkpoint();

            require(
                db.getWALStats().recordCount == 0,
                "Checkpoint did not clear WAL"
            );

            require(
                db.getWALStats().fileSize == 0,
                "WAL file not empty"
            );

            std::cout
                << "[PASS] Checkpoint after "
                << "concurrent workload\n";
        }

        // ======================================
        // Test 9: Persistence after reopening
        // ======================================

        {

            DatabaseEngine db(dbPath, 16);

            require(
                db.getRecordCount() ==
                    TOTAL_RECORDS / 2 + 2,
                "Record count changed after restart"
            );

            for (
                int key = 1;
                key <= TOTAL_RECORDS;
                ++key
            ) {

                auto value = db.get(key);

                if (key % 2 == 1) {

                    require(
                        !value.has_value(),
                        "Deleted record reappeared"
                    );

                } else {

                    require(
                        value.has_value(),
                        "Persistent record missing"
                    );

                    require(
                        value.value() ==
                            "Updated_" +
                            std::to_string(key),
                        "Persistent record corrupted"
                    );
                }
            }

            require(
                db.get(99999).has_value(),
                "Shared record not persisted"
            );

            require(
                db.get(88888).value() ==
                    "Lock Released",
                "Final record not persisted"
            );

            std::cout
                << "[PASS] Persistence after "
                << "concurrent workload\n";
        }

        // Clean up isolated test files

        std::filesystem::remove(dbPath);

        std::filesystem::remove(
            dbPath + ".wal"
        );

        std::filesystem::remove(testDirectory);

        std::cout
            << "\nAll Thread Safety tests passed!\n";

        std::cout
            << "Threads tested: "
            << THREAD_COUNT << '\n';

        std::cout
            << "Final records verified: "
            << TOTAL_RECORDS / 2 + 2
            << '\n';

        return 0;

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}