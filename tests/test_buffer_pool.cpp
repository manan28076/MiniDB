#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <cmath>

#include "buffer/buffer_pool_manager.h"

void require(bool condition, const char* message) {

    if (!condition) {

        throw std::runtime_error(message);
    }
}

int main() {

    const std::string path =
        "test_buffer_pool.db";

    try {

        std::filesystem::remove(path);

        {

            minidb::DiskManager disk(path);

            // Create 10 test pages

            for (std::size_t i = 0; i < 10; ++i) {

                auto pageId = disk.allocatePage();

                minidb::PageData data{};

                data[0] =
                    static_cast<char>('A' + i);

                disk.writePage(pageId, data);
            }

            disk.flush();

            // Test 1: Buffer pool initialization

            minidb::BufferPoolManager pool(3, disk);

            require(
                pool.getPoolSize() == 3,
                "Incorrect pool size"
            );

            require(
                pool.getCachedPageCount() == 0,
                "Pool must initially be empty"
            );

            std::cout
                << "[PASS] Buffer pool initialization\n";

            // Test 2: Cache miss

            auto page = pool.fetchPage(0);

            require(
                page[0] == 'A',
                "Incorrect page data"
            );

            require(
                pool.contains(0),
                "Page was not cached"
            );

            require(
                pool.getStats().misses == 1,
                "Incorrect miss count"
            );

            require(
                pool.getStats().diskReads == 1,
                "Incorrect disk read count"
            );

            std::cout << "[PASS] Cache miss\n";

            // Test 3: Cache hit

            page = pool.fetchPage(0);

            require(
                page[0] == 'A',
                "Incorrect cached data"
            );

            require(
                pool.getStats().hits == 1,
                "Incorrect hit count"
            );

            require(
                pool.getStats().diskReads == 1,
                "Cache hit caused disk read"
            );

            std::cout << "[PASS] Cache hit\n";

            // Test 4: Fill buffer pool

            pool.fetchPage(1);

            pool.fetchPage(2);

            require(
                pool.getCachedPageCount() == 3,
                "Pool was not filled"
            );

            require(
                pool.getStats().evictions == 0,
                "Unexpected eviction"
            );

            std::cout << "[PASS] Fill buffer pool\n";

            // Test 5: Refresh LRU ordering

            pool.fetchPage(0);

            // Page 1 is now least recently used

            pool.fetchPage(3);

            require(
                !pool.contains(1),
                "Incorrect page evicted"
            );

            require(
                pool.contains(0),
                "Recently used page evicted"
            );

            require(
                pool.contains(2),
                "Incorrect page evicted"
            );

            require(
                pool.contains(3),
                "New page not cached"
            );

            require(
                pool.getStats().evictions == 1,
                "Incorrect eviction count"
            );

            std::cout << "[PASS] LRU eviction\n";

            // Test 6: Reload evicted page

            page = pool.fetchPage(1);

            require(
                page[0] == 'B',
                "Reloaded page data incorrect"
            );

            require(
                pool.contains(1),
                "Reloaded page not cached"
            );

            require(
                pool.getStats().evictions == 2,
                "Incorrect eviction count"
            );

            std::cout
                << "[PASS] Reload evicted page\n";

            // Test 7: Invalid page ID

            bool rejected = false;

            try {

                pool.fetchPage(999);

            } catch (const std::out_of_range&) {

                rejected = true;
            }

            require(
                rejected,
                "Invalid page ID accepted"
            );

            std::cout << "[PASS] Invalid page ID\n";

            // Test 8: Cache hit ratio

            auto stats = pool.getStats();

            require(
                stats.hits == 2,
                "Incorrect total hits"
            );

            require(
                stats.misses == 5,
                "Incorrect total misses"
            );

            double expectedRatio = 2.0 / 7.0;

            require(
                std::abs(
                    pool.getHitRatio() - expectedRatio
                ) < 0.000001,
                "Incorrect hit ratio"
            );

            std::cout << "[PASS] Cache hit ratio\n";

            // Test 9: Reset statistics

            pool.resetStats();

            require(
                pool.getStats().hits == 0,
                "Hits were not reset"
            );

            require(
                pool.getStats().misses == 0,
                "Misses were not reset"
            );

            require(
                pool.getCachedPageCount() == 3,
                "Reset unexpectedly cleared cache"
            );

            std::cout << "[PASS] Reset statistics\n";

            // Test 10: Repeated page access

            minidb::BufferPoolManager hotPool(4, disk);

            for (std::size_t i = 0; i < 10000; ++i) {

                auto data = hotPool.fetchPage(5);

                require(
                    data[0] == 'F',
                    "Repeated page data incorrect"
                );
            }

            auto hotStats = hotPool.getStats();

            require(
                hotStats.hits == 9999,
                "Incorrect repeated access hits"
            );

            require(
                hotStats.misses == 1,
                "Incorrect repeated access misses"
            );

            require(
                hotStats.diskReads == 1,
                "Unnecessary disk reads"
            );

            std::cout
                << "[PASS] 10,000 repeated page accesses\n";

            std::cout << "\nCache performance:\n";

            std::cout << "Cache hits: "
                      << hotStats.hits << '\n';

            std::cout << "Cache misses: "
                      << hotStats.misses << '\n';

            std::cout << "Disk reads: "
                      << hotStats.diskReads << '\n';

            std::cout << "Hit ratio: "
                      << hotPool.getHitRatio() * 100
                      << "%\n";
        }

        std::filesystem::remove(path);

        std::cout
            << "\nAll buffer pool tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr << "[FAIL] "
                  << e.what() << '\n';

        return 1;
    }
}