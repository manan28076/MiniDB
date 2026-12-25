
#include <iostream>
#include <iomanip>
#include <vector>
#include <string>
#include <random>
#include <cstdint>
#include <algorithm>
#include <exception>

#include "benchmark_utils.h"
#include "engine/database_engine.h"

using namespace minidb;

constexpr std::size_t RECORD_COUNT = 2000;
constexpr std::size_t READ_COUNT = 20000;
constexpr std::size_t WARMUP_COUNT = 5000;
constexpr std::size_t HOT_RECORD_COUNT = 200;
constexpr int REPETITIONS = 3;

struct CacheResult {
    benchmark::Result performance;
    BufferPoolStats stats;
    double hitRatio = 0;
};

std::vector<std::uint64_t> generateQueries(
    bool hotspot
) {
    std::mt19937_64 generator(12345);

    std::uniform_int_distribution<std::uint64_t>
        uniformDistribution(1, RECORD_COUNT);

    std::uniform_int_distribution<std::uint64_t>
        hotDistribution(1, HOT_RECORD_COUNT);

    std::uniform_int_distribution<std::uint64_t>
        coldDistribution(
            HOT_RECORD_COUNT + 1,
            RECORD_COUNT
        );

    std::bernoulli_distribution hotAccess(0.80);

    std::vector<std::uint64_t> queries;

    queries.reserve(
        WARMUP_COUNT + READ_COUNT
    );

    for (std::size_t i = 0;
         i < WARMUP_COUNT + READ_COUNT;
         ++i) {

        if (!hotspot) {

            queries.push_back(
                uniformDistribution(generator)
            );

        } else if (hotAccess(generator)) {

            queries.push_back(
                hotDistribution(generator)
            );

        } else {

            queries.push_back(
                coldDistribution(generator)
            );
        }
    }

    return queries;
}

void prepareDatabase(
    const std::string& dbPath,
    const std::vector<std::string>& values
) {
    DatabaseEngine engine(dbPath, 64);

    for (std::size_t i = 1;
         i <= RECORD_COUNT;
         ++i) {

        engine.put(i, values[i]);
    }

    engine.checkpoint();

    benchmark::require(
        engine.getRecordCount() == RECORD_COUNT,
        "Database preparation failed"
    );
}

CacheResult runBenchmark(
    const std::string& dbPath,
    std::size_t poolSize,
    const std::vector<std::uint64_t>& queries,
    const std::vector<std::string>& values
) {
    // Reopen with a fresh MiniDB buffer pool.
    DatabaseEngine engine(dbPath, poolSize);

    benchmark::require(
        engine.getRecordCount() == RECORD_COUNT,
        "Incorrect initial record count"
    );

    // Warm-up phase.
    for (std::size_t i = 0;
         i < WARMUP_COUNT;
         ++i) {

        const auto key = queries[i];
        const auto value = engine.get(key);

        benchmark::require(
            value.has_value() &&
            value.value() == values[key],
            "Warm-up verification failed"
        );
    }

    // Preserve cached pages but reset counters.
    engine.resetCacheStats();

    CacheResult result;

    // Measured read workload.
    result.performance = benchmark::measure(
        READ_COUNT,
        [&](std::size_t i) {

            const auto key =
                queries[WARMUP_COUNT + i];

            const auto value = engine.get(key);

            if (!value.has_value() ||
                value.value() != values[key]) {

                throw std::runtime_error(
                    "Incorrect GET result"
                );
            }
        }
    );

    result.stats = engine.getCacheStats();
    result.hitRatio = engine.getCacheHitRatio();

    benchmark::require(
        result.stats.hits +
        result.stats.misses == READ_COUNT,
        "Incorrect cache access count"
    );

    benchmark::require(
        result.stats.diskReads ==
        result.stats.misses,
        "Unexpected disk read count"
    );

    benchmark::require(
        result.stats.diskWrites == 0,
        "Read workload performed disk writes"
    );

    benchmark::require(
        result.stats.dirtyEvictions == 0,
        "Unexpected dirty eviction"
    );

    benchmark::require(
        engine.getCachedPageCount() <= poolSize,
        "Buffer pool exceeded capacity"
    );

    benchmark::require(
        engine.isHealthy(),
        "Database engine is unhealthy"
    );

    return result;
}

CacheResult medianCacheResult(
    std::vector<CacheResult> results
) {
    benchmark::require(
        !results.empty(),
        "No cache benchmark results"
    );

    std::sort(
        results.begin(),
        results.end(),
        [](const CacheResult& a,
           const CacheResult& b) {

            return a.performance.elapsedMs <
                   b.performance.elapsedMs;
        }
    );

    return results[results.size() / 2];
}

void printCacheResult(
    std::size_t poolSize,
    const CacheResult& result,
    const CacheResult& baseline
) {
    const double speedup =
        baseline.performance.elapsedMs /
        result.performance.elapsedMs;

    double readReduction = 0;

    if (baseline.stats.diskReads > 0) {

        readReduction =
            (1.0 -
                static_cast<double>(
                    result.stats.diskReads
                ) /
                static_cast<double>(
                    baseline.stats.diskReads
                )
            ) * 100.0;
    }

    std::cout << std::fixed
              << std::setprecision(3);

    std::cout << "\n================================\n";

    std::cout << "Buffer pool pages: "
              << poolSize << '\n';

    std::cout << "Page capacity (KB): "
              << poolSize * PAGE_SIZE / 1024
              << '\n';

    benchmark::printResult(
        "GET Performance",
        result.performance
    );

    std::cout << "\nCache Statistics\n";

    std::cout << "Cache hits: "
              << result.stats.hits << '\n';

    std::cout << "Cache misses: "
              << result.stats.misses << '\n';

    std::cout << "Cache hit ratio: "
              << result.hitRatio * 100.0
              << "%\n";

    std::cout << "Evictions: "
              << result.stats.evictions << '\n';

    std::cout << "Disk-manager reads: "
              << result.stats.diskReads << '\n';

    std::cout << "Disk-manager writes: "
              << result.stats.diskWrites << '\n';

    std::cout << "\nCompared with 1-page pool\n";

    std::cout << "Throughput speedup: "
              << speedup << "x\n";

    std::cout << "Disk-manager read reduction: "
              << readReduction << "%\n";

    std::cout << "Correctness: PASSED\n";
}

void runWorkload(
    const std::string& dbPath,
    const std::vector<std::string>& values,
    bool hotspot
) {
    const auto queries =
        generateQueries(hotspot);

    const std::vector<std::size_t> poolSizes = {
        1, 16, 64, 256, 2048
    };

    std::cout << "\n################################\n";

    std::cout << (
        hotspot
        ? "HOTSPOT ACCESS WORKLOAD"
        : "UNIFORM RANDOM WORKLOAD"
    ) << '\n';

    std::cout << "################################\n";

    // Collect repeated measurements per capacity.
    std::vector<std::vector<CacheResult>>
        measurements(poolSizes.size());

    for (int run = 0;
         run < REPETITIONS;
         ++run) {

        // Alternate capacity order between runs.
        for (std::size_t position = 0;
             position < poolSizes.size();
             ++position) {

            const std::size_t index =
                run % 2 == 0
                ? position
                : poolSizes.size() - 1 - position;

            measurements[index].push_back(
                runBenchmark(
                    dbPath,
                    poolSizes[index],
                    queries,
                    values
                )
            );
        }

        std::cout << "Repetition "
                  << run + 1
                  << " completed\n";
    }

    const auto baseline =
        medianCacheResult(measurements[0]);

    for (std::size_t i = 0;
         i < poolSizes.size();
         ++i) {

        const auto result =
            medianCacheResult(measurements[i]);

        printCacheResult(
            poolSizes[i],
            result,
            baseline
        );
    }
}

int main() {
    try {
        benchmark::TemporaryDirectory directory(
            "minidb_buffer_benchmark_"
        );

        const std::string dbPath =
            directory.file("benchmark.db");

        std::vector<std::string> values(
            RECORD_COUNT + 1
        );

        for (std::size_t i = 1;
             i <= RECORD_COUNT;
             ++i) {

            values[i] =
                "MiniDB_Record_" +
                std::to_string(i) +
                "_" +
                std::string(100, 'A');
        }

        std::cout << "MiniDB Buffer Pool Benchmark\n";
        std::cout << "============================\n";

        std::cout << "Records: "
                  << RECORD_COUNT << '\n';

        std::cout << "Measured reads per run: "
                  << READ_COUNT << '\n';

        std::cout << "Warm-up reads: "
                  << WARMUP_COUNT << '\n';

        std::cout << "Repetitions: "
                  << REPETITIONS << '\n';

        std::cout << "Baseline: 1-page buffer pool\n";

        std::cout << "\nPreparing database...\n";

        prepareDatabase(dbPath, values);

        std::cout << "Database preparation: PASSED\n";

        runWorkload(dbPath, values, false);
        runWorkload(dbPath, values, true);

        std::cout << "\n============================\n";
        std::cout << "All cache benchmarks completed.\n";
        std::cout << "Correctness: PASSED\n";

        return 0;

    } catch (const std::exception& error) {

        std::cerr << "Benchmark failed: "
                  << error.what() << '\n';

        return 1;
    }
}
