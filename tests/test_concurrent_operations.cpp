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

#include "engine/database_engine.h"

using namespace minidb;

constexpr int THREAD_COUNT = 4;

constexpr int OPERATIONS_PER_THREAD = 100;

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

    std::vector<std::exception_ptr>
        errors(count);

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
// Database snapshot helper
// ==========================================

std::map<std::uint64_t, std::string>
snapshot(DatabaseEngine& db) {

    std::map<std::uint64_t, std::string> result;

    for (const auto& record : db.list()) {

        auto inserted = result.emplace(
            record.key,
            record.value
        );

        require(
            inserted.second,
            "Duplicate key in database"
        );
    }

    return result;
}

// ==========================================
// Main tests
// ==========================================

int main() {

    try {

        auto uniqueId =
            std::chrono::steady_clock::now()
                .time_since_epoch().count();

        auto testDirectory =
            std::filesystem::current_path() /
            ("minidb_concurrent_test_" +
             std::to_string(uniqueId));

        require(
            std::filesystem::create_directory(
                testDirectory
            ),
            "Could not create test directory"
        );

        const std::string dbPath =
            (testDirectory / "concurrent.db")
                .string();

        std::map<std::uint64_t, std::string>
            expected;

        {

            DatabaseEngine db(dbPath, 16);

            // ==================================
            // Test 1: Basic CAS
            // ==================================

            db.put(1, "Original");

            require(
                db.compareAndSwap(
                    1,
                    "Original",
                    "Updated"
                ),
                "Valid CAS failed"
            );

            require(
                db.get(1).value() == "Updated",
                "CAS value incorrect"
            );

            expected[1] = "Updated";

            std::cout
                << "[PASS] Basic Compare-And-Swap\n";

            // ==================================
            // Test 2: Failed CAS creates no WAL
            // ==================================

            auto before = db.getWALStats();

            require(
                !db.compareAndSwap(
                    1,
                    "Wrong Value",
                    "Invalid Update"
                ),
                "CAS accepted incorrect value"
            );

            require(
                !db.compareAndSwap(
                    999,
                    "Missing",
                    "New Value"
                ),
                "CAS accepted missing key"
            );

            auto after = db.getWALStats();

            require(
                before.recordCount ==
                    after.recordCount,
                "Failed CAS created WAL record"
            );

            require(
                before.nextLSN == after.nextLSN,
                "Failed CAS consumed LSN"
            );

            require(
                db.get(1).value() == "Updated",
                "Failed CAS modified record"
            );

            std::cout
                << "[PASS] Failed CAS has no side effects "
                << "on records or WAL\n";

            // ==================================
            // Test 3: Concurrent atomic increments
            // ==================================

            constexpr std::uint64_t counterKey = 2;

            db.put(counterKey, "0");

            db.checkpoint();

            std::atomic<std::size_t>
                casRetries{0};

            runParallel(
                THREAD_COUNT,
                [&](int) {

                    for (
                        int i = 0;
                        i < OPERATIONS_PER_THREAD;
                        ++i
                    ) {

                        bool updated = false;

                        while (!updated) {

                            auto current =
                                db.get(counterKey);

                            require(
                                current.has_value(),
                                "Counter missing"
                            );

                            int number =
                                std::stoi(
                                    current.value()
                                );

                            std::string next =
                                std::to_string(
                                    number + 1
                                );

                            updated =
                                db.compareAndSwap(
                                    counterKey,
                                    current.value(),
                                    next
                                );

                            if (!updated) {

                                ++casRetries;

                                std::this_thread::yield();
                            }
                        }
                    }
                }
            );

            int expectedCounter =
                THREAD_COUNT *
                OPERATIONS_PER_THREAD;

            require(
                db.get(counterKey).value() ==
                    std::to_string(expectedCounter),
                "Lost counter updates"
            );

            require(
                db.getWALStats().recordCount ==
                    static_cast<std::size_t>(
                        expectedCounter
                    ),
                "Incorrect successful CAS WAL count"
            );

            require(
                db.getWALStats().nextLSN ==
                    static_cast<LSN>(
                        expectedCounter + 1
                    ),
                "Incorrect WAL sequence"
            );

            expected[counterKey] =
                std::to_string(expectedCounter);

            std::cout
                << "[PASS] Atomic counter: "
                << expectedCounter
                << " successful increments\n";

            std::cout
                << "       CAS retries: "
                << casRetries.load()
                << '\n';

            // ==================================
            // Test 4: Mixed concurrent workload
            // ==================================

            runParallel(
                THREAD_COUNT,
                [&](int threadId) {

                    for (
                        int i = 0;
                        i < OPERATIONS_PER_THREAD;
                        ++i
                    ) {

                        std::uint64_t key =
                            1000 +
                            threadId *
                            OPERATIONS_PER_THREAD +
                            i;

                        std::string original =
                            "Value_" +
                            std::to_string(key);

                        std::string updated =
                            "Updated_" +
                            std::to_string(key);

                        db.put(key, original);

                        require(
                            db.get(key).value() ==
                                original,
                            "Mixed workload GET failed"
                        );

                        require(
                            db.compareAndSwap(
                                key,
                                original,
                                updated
                            ),
                            "Mixed workload CAS failed"
                        );

                        if (i % 2 == 0) {

                            require(
                                db.remove(key),
                                "Mixed workload DELETE failed"
                            );

                            require(
                                !db.get(key).has_value(),
                                "Deleted key still exists"
                            );

                        } else {

                            require(
                                db.get(key).value() ==
                                    updated,
                                "Updated value incorrect"
                            );
                        }
                    }
                }
            );

            for (
                int t = 0;
                t < THREAD_COUNT;
                ++t
            ) {

                for (
                    int i = 1;
                    i < OPERATIONS_PER_THREAD;
                    i += 2
                ) {

                    std::uint64_t key =
                        1000 +
                        t * OPERATIONS_PER_THREAD +
                        i;

                    expected[key] =
                        "Updated_" +
                        std::to_string(key);
                }
            }

            require(
                snapshot(db) == expected,
                "Mixed workload state mismatch"
            );

            require(
                db.getRecordCount() ==
                    expected.size(),
                "Mixed workload count mismatch"
            );

            std::cout
                << "[PASS] Mixed concurrent CRUD and CAS\n";

            // ==================================
            // Test 5: Concurrent same-key CAS
            // ==================================

            constexpr std::uint64_t sharedKey = 3;

            db.put(sharedKey, "Available");

            std::atomic<int> winners{0};

            runParallel(
                THREAD_COUNT,
                [&](int threadId) {

                    bool success =
                        db.compareAndSwap(
                            sharedKey,
                            "Available",
                            "Owner_" +
                            std::to_string(threadId)
                        );

                    if (success) {

                        ++winners;
                    }
                }
            );

            require(
                winners.load() == 1,
                "Multiple threads won same-key CAS"
            );

            auto owner = db.get(sharedKey);

            require(
                owner.has_value(),
                "Shared key missing"
            );

            bool validOwner = false;

            for (
                int t = 0;
                t < THREAD_COUNT;
                ++t
            ) {

                if (
                    owner.value() ==
                    "Owner_" + std::to_string(t)
                ) {

                    validOwner = true;
                }
            }

            require(
                validOwner,
                "Invalid owner value"
            );

            expected[sharedKey] = owner.value();

            std::cout
                << "[PASS] Same-key CAS: exactly one winner\n";

            // ==================================
            // Test 6: Writes during checkpoints
            // ==================================

            runParallel(
                THREAD_COUNT + 1,
                [&](int threadId) {

                    if (threadId == THREAD_COUNT) {

                        for (int i = 0; i < 10; ++i) {

                            db.checkpoint();

                            std::this_thread::yield();
                        }

                    } else {

                        for (
                            int i = 0;
                            i < 50;
                            ++i
                        ) {

                            std::uint64_t key =
                                5000 +
                                threadId * 50 +
                                i;

                            db.put(
                                key,
                                "Checkpoint_" +
                                std::to_string(key)
                            );

                            require(
                                db.get(key).value() ==
                                    "Checkpoint_" +
                                    std::to_string(key),
                                "Checkpoint disrupted write"
                            );
                        }
                    }
                }
            );

            for (
                int t = 0;
                t < THREAD_COUNT;
                ++t
            ) {

                for (int i = 0; i < 50; ++i) {

                    std::uint64_t key =
                        5000 + t * 50 + i;

                    expected[key] =
                        "Checkpoint_" +
                        std::to_string(key);
                }
            }

            require(
                snapshot(db) == expected,
                "Concurrent checkpoint lost records"
            );

            require(
                db.isHealthy(),
                "Database became unhealthy"
            );

            std::cout
                << "[PASS] Concurrent writes and checkpoints\n";

            // ==================================
            // Test 7: WAL sequence verification
            // ==================================

            auto walStats = db.getWALStats();

            require(
                walStats.nextLSN ==
                    walStats.recordCount + 1,
                "WAL sequence inconsistent"
            );

            db.flush();

            std::cout
                << "[PASS] WAL sequence consistency\n";

            // Leave remaining WAL for recovery
        }

        // ======================================
        // Test 8: Reopen and verify recovery
        // ======================================

        {

            DatabaseEngine db(dbPath, 16);

            require(
                snapshot(db) == expected,
                "Recovery state mismatch"
            );

            require(
                db.getRecordCount() ==
                    expected.size(),
                "Recovery count mismatch"
            );

            db.checkpoint();

            require(
                db.getWALStats().recordCount == 0,
                "Final checkpoint failed"
            );

            std::cout
                << "[PASS] Recovery after concurrent workload\n";
        }

        // ======================================
        // Test 9: Final persistence verification
        // ======================================

        {

            DatabaseEngine db(dbPath, 16);

            require(
                snapshot(db) == expected,
                "Final persistence mismatch"
            );

            require(
                db.getRecoveryStats()
                    .recordsProcessed == 0,
                "Unexpected recovery records"
            );

            std::cout
                << "[PASS] Final persistence verification\n";
        }

        // Clean up isolated test files

        std::filesystem::remove(dbPath);

        std::filesystem::remove(
            dbPath + ".wal"
        );

        std::filesystem::remove(testDirectory);

        std::cout
            << "\nAll Concurrent Operations tests passed!\n";

        std::cout
            << "Final records verified: "
            << expected.size()
            << '\n';

        return 0;

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}