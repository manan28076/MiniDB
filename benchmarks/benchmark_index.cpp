
#include <iostream>
#include <iomanip>
#include <vector>
#include <random>
#include <chrono>
#include <algorithm>
#include <cstdint>
#include <stdexcept>

#include "index/bplus_tree.h"

using namespace minidb;
using Clock = std::chrono::steady_clock;

constexpr std::size_t QUERY_COUNT = 10000;
constexpr int REPETITIONS = 3;

struct BenchmarkResult {
    double elapsedMs;
    double operationsPerSecond;
    double averageLatencyUs;
    std::uint64_t checksum;
};

template <typename SearchFunction>
BenchmarkResult measureSearch(
    const std::vector<Key>& queries,
    SearchFunction search
) {
    std::uint64_t checksum = 0;

    const auto start = Clock::now();

    for (Key key : queries) {
        checksum += search(key);
    }

    const auto end = Clock::now();

    const double seconds =
        std::chrono::duration<double>(end - start).count();

    return {
        seconds * 1000.0,
        queries.size() / seconds,
        seconds * 1000000.0 / queries.size(),
        checksum
    };
}

BenchmarkResult medianResult(
    std::vector<BenchmarkResult> results
) {
    std::sort(
        results.begin(),
        results.end(),
        [](const auto& a, const auto& b) {
            return a.elapsedMs < b.elapsedMs;
        }
    );

    return results[results.size() / 2];
}

void runBenchmark(std::size_t recordCount) {
    BPlusTree tree(32);

    std::vector<std::pair<Key, PageId>> records;
    records.reserve(recordCount);

    for (std::size_t i = 1; i <= recordCount; ++i) {
        const Key key = static_cast<Key>(i);
        const PageId pageId = static_cast<PageId>(i);

        tree.insert(key, pageId);
        records.emplace_back(key, pageId);
    }

    std::mt19937_64 generator(12345);

    std::uniform_int_distribution<Key> distribution(
        1,
        static_cast<Key>(recordCount)
    );

    std::vector<Key> queries;
    queries.reserve(QUERY_COUNT);

    std::uint64_t expectedChecksum = 0;

    for (std::size_t i = 0; i < QUERY_COUNT; ++i) {
        const Key key = distribution(generator);
        queries.push_back(key);
        expectedChecksum += key;
    }

    auto linearSearch = [&](Key key) -> PageId {
        for (const auto& record : records) {
            if (record.first == key) {
                return record.second;
            }
        }

        throw std::runtime_error(
            "Linear search failed"
        );
    };

    auto treeSearch = [&](Key key) -> PageId {
        const auto result = tree.search(key);

        if (!result.has_value()) {
            throw std::runtime_error(
                "B+ Tree search failed"
            );
        }

        return result.value();
    };

    // Warm up and verify individual query results.
    for (Key key : queries) {
        if (linearSearch(key) != key ||
            treeSearch(key) != key) {
            throw std::runtime_error(
                "Warm-up verification failed"
            );
        }
    }

    std::vector<BenchmarkResult> linearResults;
    std::vector<BenchmarkResult> treeResults;

    for (int run = 0; run < REPETITIONS; ++run) {
        BenchmarkResult linear;
        BenchmarkResult indexed;

        // Alternate execution order.
        if (run % 2 == 0) {
            linear = measureSearch(queries, linearSearch);
            indexed = measureSearch(queries, treeSearch);
        } else {
            indexed = measureSearch(queries, treeSearch);
            linear = measureSearch(queries, linearSearch);
        }

        if (linear.checksum != expectedChecksum ||
            indexed.checksum != expectedChecksum) {
            throw std::runtime_error(
                "Benchmark verification failed"
            );
        }

        linearResults.push_back(linear);
        treeResults.push_back(indexed);
    }

    const auto linear = medianResult(linearResults);
    const auto indexed = medianResult(treeResults);

    const double speedup =
        linear.elapsedMs / indexed.elapsedMs;

    std::cout << "\n========================================\n";
    std::cout << "Records: " << recordCount << '\n';
    std::cout << "Queries: " << QUERY_COUNT << '\n';
    std::cout << "B+ Tree height: "
              << tree.getHeight() << '\n';

    std::cout << "\nLinear Search\n";
    std::cout << "Time (ms): "
              << linear.elapsedMs << '\n';
    std::cout << "Operations/sec: "
              << linear.operationsPerSecond << '\n';
    std::cout << "Average latency (us): "
              << linear.averageLatencyUs << '\n';

    std::cout << "\nB+ Tree Search\n";
    std::cout << "Time (ms): "
              << indexed.elapsedMs << '\n';
    std::cout << "Operations/sec: "
              << indexed.operationsPerSecond << '\n';
    std::cout << "Average latency (us): "
              << indexed.averageLatencyUs << '\n';

    std::cout << "\nSpeedup: "
              << speedup << "x\n";

    std::cout << "Correctness: PASSED\n";
}

int main() {
    try {
        std::cout << std::fixed
                  << std::setprecision(3);

        std::cout << "MiniDB Index Benchmark\n";
        std::cout << "B+ Tree vs Linear Search\n";
        std::cout << "Median of "
                  << REPETITIONS << " runs\n";

        runBenchmark(1000);
        runBenchmark(10000);
        runBenchmark(100000);

        std::cout << "\nAll benchmarks completed.\n";

        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Benchmark failed: "
                  << error.what() << '\n';

        return 1;
    }
}
