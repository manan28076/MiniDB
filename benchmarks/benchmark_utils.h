
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

namespace benchmark {

using Clock = std::chrono::steady_clock;

inline void require(
    bool condition,
    const std::string& message
) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

struct Result {
    std::size_t operations = 0;

    double elapsedMs = 0;
    double operationsPerSecond = 0;

    double averageUs = 0;
    double p50Us = 0;
    double p95Us = 0;
    double p99Us = 0;
    double maximumUs = 0;
};

inline double percentile(
    const std::vector<double>& sorted,
    double p
) {
    if (sorted.empty()) {
        return 0.0;
    }

    const auto rank = static_cast<std::size_t>(
        std::ceil(p * sorted.size())
    );

    const auto index = std::min(
        sorted.size() - 1,
        std::max<std::size_t>(1, rank) - 1
    );

    return sorted[index];
}

template <typename Operation>
Result measure(
    std::size_t operationCount,
    Operation operation
) {
    require(
        operationCount > 0,
        "Operation count must be positive"
    );

    std::vector<double> latencies;
    latencies.reserve(operationCount);

    const auto totalStart = Clock::now();

    for (std::size_t i = 0;
         i < operationCount;
         ++i) {

        const auto start = Clock::now();

        operation(i);

        const auto end = Clock::now();

        const double latency =
            std::chrono::duration<
                double,
                std::micro
            >(end - start).count();

        latencies.push_back(latency);
    }

    const auto totalEnd = Clock::now();

    const double seconds =
        std::chrono::duration<double>(
            totalEnd - totalStart
        ).count();

    require(seconds > 0, "Invalid elapsed time");

    const double totalLatency = std::accumulate(
        latencies.begin(),
        latencies.end(),
        0.0
    );

    std::sort(
        latencies.begin(),
        latencies.end()
    );

    Result result;

    result.operations = operationCount;
    result.elapsedMs = seconds * 1000.0;

    result.operationsPerSecond =
        operationCount / seconds;

    result.averageUs =
        totalLatency / operationCount;

    result.p50Us = percentile(latencies, 0.50);
    result.p95Us = percentile(latencies, 0.95);
    result.p99Us = percentile(latencies, 0.99);
    result.maximumUs = latencies.back();

    return result;
}

inline Result medianResult(
    std::vector<Result> results
) {
    require(!results.empty(), "No benchmark results");

    std::sort(
        results.begin(),
        results.end(),
        [](const Result& a, const Result& b) {
            return a.elapsedMs < b.elapsedMs;
        }
    );

    return results[results.size() / 2];
}

inline void printResult(
    const std::string& name,
    const Result& result
) {
    std::cout << std::fixed
              << std::setprecision(3);

    std::cout << "\n" << name << '\n';

    std::cout << "Operations: "
              << result.operations << '\n';

    std::cout << "Total time (ms): "
              << result.elapsedMs << '\n';

    std::cout << "Operations/sec: "
              << result.operationsPerSecond << '\n';

    std::cout << "Average latency (us): "
              << result.averageUs << '\n';

    std::cout << "P50 latency (us): "
              << result.p50Us << '\n';

    std::cout << "P95 latency (us): "
              << result.p95Us << '\n';

    std::cout << "P99 latency (us): "
              << result.p99Us << '\n';

    std::cout << "Maximum latency (us): "
              << result.maximumUs << '\n';
}

class TemporaryDirectory {
public:
    explicit TemporaryDirectory(
        const std::string& prefix
    ) {
        const auto timestamp =
            Clock::now().time_since_epoch().count();

        path_ = std::filesystem::temp_directory_path()
            / (prefix + std::to_string(timestamp));

        require(
            std::filesystem::create_directory(path_),
            "Failed to create temporary directory"
        );
    }

    TemporaryDirectory(
        const TemporaryDirectory&
    ) = delete;

    TemporaryDirectory& operator=(
        const TemporaryDirectory&
    ) = delete;

    ~TemporaryDirectory() {
        std::error_code error;

        std::filesystem::remove_all(
            path_,
            error
        );
    }

    std::string file(
        const std::string& name
    ) const {
        return (path_ / name).string();
    }

private:
    std::filesystem::path path_;
};

} // namespace benchmark
