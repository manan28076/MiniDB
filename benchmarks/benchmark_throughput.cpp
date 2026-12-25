
#include <iostream>
#include <vector>
#include <string>
#include <random>
#include <cstdint>
#include <exception>

#include "benchmark_utils.h"
#include "engine/database_engine.h"

using namespace minidb;

constexpr std::size_t RECORD_COUNT = 2000;
constexpr std::size_t READ_COUNT = 20000;
constexpr std::size_t UPDATE_COUNT = 1000;
constexpr std::size_t DELETE_COUNT = 500;

constexpr std::size_t BUFFER_POOL_SIZE = 64;
constexpr int REPETITIONS = 3;

struct ThroughputResults {
    benchmark::Result inserts;
    benchmark::Result reads;
    benchmark::Result updates;
    benchmark::Result deletes;
};

ThroughputResults runBenchmark(int run) {

    benchmark::TemporaryDirectory directory(
        "minidb_throughput_"
    );

    const std::string dbPath =
        directory.file("benchmark.db");

    std::vector<std::string> values(
        RECORD_COUNT + 1
    );

    std::vector<std::string> updatedValues(
        UPDATE_COUNT + 1
    );

    // Prepare values outside the measured workload.
    for (std::size_t i = 1;
         i <= RECORD_COUNT;
         ++i) {

        values[i] =
            "MiniDB_Record_" +
            std::to_string(i) +
            "_" +
            std::string(100, 'A');
    }

    for (std::size_t i = 1;
         i <= UPDATE_COUNT;
         ++i) {

        updatedValues[i] =
            "Updated_Record_" +
            std::to_string(i) +
            "_" +
            std::string(100, 'B');
    }

    // Prepare reproducible random read queries.
    std::mt19937_64 generator(12345);

    std::uniform_int_distribution<std::uint64_t>
        distribution(1, RECORD_COUNT);

    std::vector<std::uint64_t> queries;
    queries.reserve(READ_COUNT);

    for (std::size_t i = 0;
         i < READ_COUNT;
         ++i) {

        queries.push_back(
            distribution(generator)
        );
    }

    ThroughputResults results;

    {
        DatabaseEngine engine(
            dbPath,
            BUFFER_POOL_SIZE
        );

        // ================================
        // INSERT BENCHMARK
        // ================================

        results.inserts = benchmark::measure(
            RECORD_COUNT,
            [&](std::size_t i) {
                const auto key = i + 1;

                engine.put(
                    key,
                    values[key]
                );
            }
        );

        benchmark::require(
            engine.getRecordCount() == RECORD_COUNT,
            "Incorrect record count after inserts"
        );

        // Checkpoint outside measured time.
        engine.checkpoint();

        // ================================
        // GET BENCHMARK
        // ================================

        // Warm up the database cache.
        for (std::size_t i = 0;
             i < 2000;
             ++i) {

            const auto key = queries[i];
            const auto value = engine.get(key);

            benchmark::require(
                value.has_value() &&
                value.value() == values[key],
                "Read warm-up failed"
            );
        }

        engine.resetCacheStats();

        results.reads = benchmark::measure(
            READ_COUNT,
            [&](std::size_t i) {

                const auto key = queries[i];
                const auto value = engine.get(key);

                if (!value.has_value() ||
                    value.value() != values[key]) {

                    throw std::runtime_error(
                        "Incorrect GET result"
                    );
                }
            }
        );

        const auto cacheStats =
            engine.getCacheStats();

        const double hitRatio =
            engine.getCacheHitRatio();

        // ================================
        // UPDATE BENCHMARK
        // ================================

        results.updates = benchmark::measure(
            UPDATE_COUNT,
            [&](std::size_t i) {

                const auto key = i + 1;

                engine.put(
                    key,
                    updatedValues[key]
                );
            }
        );

        for (std::size_t i = 1;
             i <= UPDATE_COUNT;
             ++i) {

            const auto value = engine.get(i);

            benchmark::require(
                value.has_value() &&
                value.value() == updatedValues[i],
                "Update verification failed"
            );
        }

        benchmark::require(
            engine.getRecordCount() == RECORD_COUNT,
            "Update changed record count"
        );

        // ================================
        // DELETE BENCHMARK
        // ================================

        results.deletes = benchmark::measure(
            DELETE_COUNT,
            [&](std::size_t i) {

                const auto key = i + 1;

                if (!engine.remove(key)) {
                    throw std::runtime_error(
                        "DELETE operation failed"
                    );
                }
            }
        );

        for (std::size_t i = 1;
             i <= DELETE_COUNT;
             ++i) {

            benchmark::require(
                !engine.get(i).has_value(),
                "Deleted record still exists"
            );
        }

        benchmark::require(
            engine.getRecordCount() ==
                RECORD_COUNT - DELETE_COUNT,
            "Incorrect final record count"
        );

        benchmark::require(
            engine.isHealthy(),
            "Database engine is unhealthy"
        );

        engine.checkpoint();

        std::cout << "\nRun "
                  << run << " completed\n";

        std::cout << "GET cache hits: "
                  << cacheStats.hits << '\n';

        std::cout << "GET cache misses: "
                  << cacheStats.misses << '\n';

        std::cout << "GET cache hit ratio: "
                  << hitRatio * 100.0 << "%\n";
    }

    // Verify persistence after reopening.
    {
        DatabaseEngine reopened(
            dbPath,
            BUFFER_POOL_SIZE
        );

        benchmark::require(
            reopened.getRecordCount() ==
                RECORD_COUNT - DELETE_COUNT,
            "Persistence record count mismatch"
        );

        for (std::size_t i = 1;
             i <= RECORD_COUNT;
             ++i) {

            const auto value = reopened.get(i);

            if (i <= DELETE_COUNT) {

                benchmark::require(
                    !value.has_value(),
                    "Deleted record recovered"
                );

            } else if (i <= UPDATE_COUNT) {

                benchmark::require(
                    value.has_value() &&
                    value.value() == updatedValues[i],
                    "Updated value not persisted"
                );

            } else {

                benchmark::require(
                    value.has_value() &&
                    value.value() == values[i],
                    "Original value not persisted"
                );
            }
        }
    }

    std::cout << "Persistence verification: PASSED\n";

    return results;
}

int main() {
    try {
        std::cout << std::fixed
                  << std::setprecision(3);

        std::cout << "MiniDB Throughput Benchmark\n";
        std::cout << "============================\n";

        std::cout << "Records: "
                  << RECORD_COUNT << '\n';

        std::cout << "Random GET operations: "
                  << READ_COUNT << '\n';

        std::cout << "Buffer pool size: "
                  << BUFFER_POOL_SIZE << '\n';

        std::cout << "Repetitions: "
                  << REPETITIONS << '\n';

        std::cout << "WAL durability: ENABLED\n";

        std::vector<benchmark::Result> inserts;
        std::vector<benchmark::Result> reads;
        std::vector<benchmark::Result> updates;
        std::vector<benchmark::Result> deletes;

        for (int run = 1;
             run <= REPETITIONS;
             ++run) {

            const auto result = runBenchmark(run);

            inserts.push_back(result.inserts);
            reads.push_back(result.reads);
            updates.push_back(result.updates);
            deletes.push_back(result.deletes);
        }

        std::cout << "\n============================\n";
        std::cout << "FINAL BENCHMARK RESULTS\n";
        std::cout << "Median of 3 runs per workload\n";
        std::cout << "============================\n";

        benchmark::printResult(
            "INSERT Performance",
            benchmark::medianResult(inserts)
        );

        benchmark::printResult(
            "GET Performance",
            benchmark::medianResult(reads)
        );

        benchmark::printResult(
            "UPDATE Performance",
            benchmark::medianResult(updates)
        );

        benchmark::printResult(
            "DELETE Performance",
            benchmark::medianResult(deletes)
        );

        std::cout << "\nCorrectness: PASSED\n";
        std::cout << "All benchmarks completed.\n";

        return 0;

    } catch (const std::exception& error) {

        std::cerr << "Benchmark failed: "
                  << error.what() << '\n';

        return 1;
    }
}
