#include <iostream>
#include <thread>
#include <vector>
#include <atomic>
#include <barrier>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <exception>
#include <chrono>
#include <cstdint>

#include "engine/database_engine.h"

using namespace minidb;

constexpr int RECORD_COUNT = 200;

constexpr int READER_COUNT = 6;

constexpr int READ_ROUNDS = 5;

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
// Main tests
// ==========================================

int main() {

    try {

        auto uniqueId =
            std::chrono::steady_clock::now()
                .time_since_epoch().count();

        auto testDirectory =
            std::filesystem::current_path() /
            ("minidb_rw_test_" +
             std::to_string(uniqueId));

        require(
            std::filesystem::create_directory(
                testDirectory
            ),
            "Could not create test directory"
        );

        const std::string dbPath =
            (testDirectory / "rw_test.db")
                .string();

        {

            // Small buffer pool forces evictions

            DatabaseEngine db(dbPath, 8);

            for (
                int key = 1;
                key <= RECORD_COUNT;
                ++key
            ) {

                db.put(
                    key,
                    "Value_" +
                    std::to_string(key)
                );
            }

            db.checkpoint();

            // ==================================
            // Test 1: Concurrent point reads
            // ==================================

            runParallel(
                READER_COUNT,
                [&](int threadId) {

                    for (
                        int round = 0;
                        round < READ_ROUNDS;
                        ++round
                    ) {

                        for (
                            int i = 0;
                            i < RECORD_COUNT;
                            ++i
                        ) {

                            int key =
                                (i + threadId * 17)
                                % RECORD_COUNT + 1;

                            auto value = db.get(key);

                            require(
                                value.has_value(),
                                "Record missing"
                            );

                            require(
                                value.value() ==
                                    "Value_" +
                                    std::to_string(key),
                                "Incorrect point read"
                            );
                        }
                    }
                }
            );

            std::cout
                << "[PASS] Concurrent point reads: "
                << READER_COUNT *
                   READ_ROUNDS *
                   RECORD_COUNT
                << " operations\n";

            // ==================================
            // Test 2: Concurrent range queries
            // ==================================

            runParallel(
                READER_COUNT,
                [&](int threadId) {

                    std::uint64_t first =
                        1 + threadId * 10;

                    std::uint64_t last =
                        first + 49;

                    for (
                        int round = 0;
                        round < 10;
                        ++round
                    ) {

                        auto records =
                            db.range(first, last);

                        require(
                            records.size() == 50,
                            "Incorrect range size"
                        );

                        for (
                            std::size_t i = 0;
                            i < records.size();
                            ++i
                        ) {

                            require(
                                records[i].key ==
                                    first + i,
                                "Range order incorrect"
                            );

                            require(
                                records[i].value ==
                                    "Value_" +
                                    std::to_string(
                                        first + i
                                    ),
                                "Range value incorrect"
                            );
                        }
                    }
                }
            );

            std::cout
                << "[PASS] Concurrent range queries\n";

            // ==================================
            // Test 3: Concurrent LIST operations
            // ==================================

            runParallel(
                READER_COUNT,
                [&](int) {

                    for (int i = 0; i < 5; ++i) {

                        auto records = db.list();

                        require(
                            records.size() ==
                                RECORD_COUNT,
                            "Incorrect LIST size"
                        );

                        for (
                            std::size_t j = 0;
                            j < records.size();
                            ++j
                        ) {

                            require(
                                records[j].key == j + 1,
                                "LIST order incorrect"
                            );

                            require(
                                records[j].value ==
                                    "Value_" +
                                    std::to_string(j + 1),
                                "LIST value incorrect"
                            );
                        }
                    }
                }
            );

            std::cout
                << "[PASS] Concurrent LIST operations\n";

            // ==================================
            // Test 4: Cache statistics during reads
            // ==================================

            db.resetCacheStats();

            runParallel(
                READER_COUNT + 1,
                [&](int threadId) {

                    if (threadId == READER_COUNT) {

                        for (
                            int i = 0;
                            i < 1000;
                            ++i
                        ) {

                            auto stats =
                                db.getCacheStats();

                            require(
                                stats.dirtyEvictions == 0,
                                "Unexpected dirty eviction"
                            );

                            double ratio =
                                db.getCacheHitRatio();

                            require(
                                ratio >= 0.0 &&
                                ratio <= 1.0,
                                "Invalid cache hit ratio"
                            );

                            require(
                                db.getCachedPageCount()
                                    <= db.getBufferPoolSize(),
                                "Buffer capacity exceeded"
                            );
                        }

                    } else {

                        for (
                            int i = 0;
                            i < RECORD_COUNT;
                            ++i
                        ) {

                            int key =
                                (i + threadId)
                                % RECORD_COUNT + 1;

                            require(
                                db.get(key).has_value(),
                                "Concurrent read failed"
                            );
                        }
                    }
                }
            );

            auto stats = db.getCacheStats();

            require(
                stats.hits + stats.misses ==
                    READER_COUNT * RECORD_COUNT,
                "Cache statistics lost updates"
            );

            require(
                stats.evictions > 0,
                "Expected cache evictions"
            );

            std::cout
                << "[PASS] Thread-safe cache statistics\n";

            // ==================================
            // Test 5: Readers and writer
            // ==================================

            runParallel(
                READER_COUNT + 1,
                [&](int threadId) {

                    if (threadId == READER_COUNT) {

                        for (
                            int key = 1;
                            key <= RECORD_COUNT;
                            ++key
                        ) {

                            db.put(
                                key,
                                "Updated_" +
                                std::to_string(key)
                            );
                        }

                    } else {

                        for (
                            int round = 0;
                            round < READ_ROUNDS;
                            ++round
                        ) {

                            for (
                                int key = 1;
                                key <= RECORD_COUNT;
                                ++key
                            ) {

                                auto value = db.get(key);

                                require(
                                    value.has_value(),
                                    "Record disappeared"
                                );

                                std::string oldValue =
                                    "Value_" +
                                    std::to_string(key);

                                std::string newValue =
                                    "Updated_" +
                                    std::to_string(key);

                                require(
                                    value.value() ==
                                        oldValue ||
                                    value.value() ==
                                        newValue,
                                    "Inconsistent read"
                                );
                            }
                        }
                    }
                }
            );

            for (
                int key = 1;
                key <= RECORD_COUNT;
                ++key
            ) {

                require(
                    db.get(key).value() ==
                        "Updated_" +
                        std::to_string(key),
                    "Writer update lost"
                );
            }

            require(
                db.getRecordCount() ==
                    RECORD_COUNT,
                "Incorrect final record count"
            );

            require(
                db.getWALStats().recordCount ==
                    RECORD_COUNT,
                "Incorrect WAL count"
            );

            std::cout
                << "[PASS] Concurrent readers and writer\n";

            // ==================================
            // Test 6: Readers and checkpoints
            // ==================================

            runParallel(
                READER_COUNT + 1,
                [&](int threadId) {

                    if (threadId == READER_COUNT) {

                        for (int i = 0; i < 5; ++i) {

                            db.checkpoint();
                        }

                    } else {

                        for (
                            int key = 1;
                            key <= RECORD_COUNT;
                            ++key
                        ) {

                            require(
                                db.get(key).value() ==
                                    "Updated_" +
                                    std::to_string(key),
                                "Checkpoint disrupted read"
                            );
                        }
                    }
                }
            );

            require(
                db.getWALStats().recordCount == 0,
                "Checkpoint failed"
            );

            require(
                db.isHealthy(),
                "Engine became unhealthy"
            );

            std::cout
                << "[PASS] Readers and checkpoints\n";
        }

        // ======================================
        // Test 7: Persistence after restart
        // ======================================

        {

            DatabaseEngine db(dbPath, 8);

            require(
                db.getRecordCount() ==
                    RECORD_COUNT,
                "Persistent record count incorrect"
            );

            for (
                int key = 1;
                key <= RECORD_COUNT;
                ++key
            ) {

                require(
                    db.get(key).value() ==
                        "Updated_" +
                        std::to_string(key),
                    "Persistent value incorrect"
                );
            }

            require(
                db.getRecoveryStats()
                    .recordsProcessed == 0,
                "Unexpected WAL recovery"
            );

            std::cout
                << "[PASS] Persistence after restart\n";
        }

        // Remove isolated test files

        std::filesystem::remove(dbPath);

        std::filesystem::remove(
            dbPath + ".wal"
        );

        std::filesystem::remove(testDirectory);

        std::cout
            << "\nAll Read/Write Synchronization "
            << "tests passed!\n";

        std::cout
            << "Reader threads tested: "
            << READER_COUNT << '\n';

        std::cout
            << "Final records verified: "
            << RECORD_COUNT << '\n';

        return 0;

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}