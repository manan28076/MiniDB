#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <string>

#include "storage/record_store.h"

void require(bool condition, const char* message) {

    if (!condition) {

        throw std::runtime_error(message);
    }
}

int main() {

    const std::string path =
        "test_record_store_cache.db";

    try {

        std::filesystem::remove(path);

        {

            minidb::RecordStore store(path, 3);

            // Test 1: Initialization

            require(
                store.getBufferPoolSize() == 3,
                "Incorrect buffer pool capacity"
            );

            require(
                store.getCachedPageCount() == 0,
                "Cache must initially be empty"
            );

            std::cout
                << "[PASS] Cache initialization\n";

            // Test 2: Insert records

            store.put(1, "Alice");
            store.put(2, "Bob");
            store.put(3, "Charlie");

            require(
                store.getCachedPageCount() == 3,
                "Inserted pages not cached"
            );

            require(
                store.getRecordCount() == 3,
                "Incorrect record count"
            );

            std::cout
                << "[PASS] Cached inserts\n";

            // Test 3: Repeated record retrieval

            store.resetCacheStats();

            for (std::size_t i = 0;
                 i < 10000; ++i) {

                require(
                    store.get(1).value() == "Alice",
                    "Incorrect cached record"
                );
            }

            auto stats = store.getCacheStats();

            require(
                stats.hits == 10000,
                "Incorrect cache hits"
            );

            require(
                stats.diskReads == 0,
                "Unexpected disk reads"
            );

            std::cout
                << "[PASS] 10,000 cached record reads\n";

            // Test 4: Update cached record

            store.put(1, "Alice Updated");

            require(
                store.get(1).value() == "Alice Updated",
                "Cache returned stale value"
            );

            require(
                store.getPageCount() == 3,
                "Update allocated extra page"
            );

            std::cout
                << "[PASS] Cached record update\n";

            // Test 5: Cache eviction

            store.put(4, "David");

            require(
                store.getCachedPageCount() == 3,
                "Cache exceeded capacity"
            );

            require(
                store.getCacheStats().evictions > 0,
                "Expected cache eviction"
            );

            std::cout
                << "[PASS] Cache eviction\n";

            // Test 6: Reload evicted record

            auto readsBefore =
                store.getCacheStats().diskReads;

            require(
                store.get(2).value() == "Bob",
                "Evicted record could not be reloaded"
            );

            require(
                store.getCacheStats().diskReads
                    == readsBefore + 1,
                "Expected cache miss and disk read"
            );

            std::cout
                << "[PASS] Reload evicted record\n";

            // Test 7: Range query

            auto records = store.range(1, 4);

            require(
                records.size() == 4,
                "Incorrect range result count"
            );

            for (std::size_t i = 0;
                 i < records.size(); ++i) {

                require(
                    records[i].key == i + 1,
                    "Range results not sorted"
                );
            }

            std::cout
                << "[PASS] Cached range query\n";

            // Test 8: Delete record

            require(
                store.remove(2),
                "Record deletion failed"
            );

            require(
                !store.get(2).has_value(),
                "Deleted record still accessible"
            );

            require(
                store.getFreePageCount() == 1,
                "Deleted page not reusable"
            );

            std::cout
                << "[PASS] Cached record deletion\n";

            // Test 9: Reuse deleted page

            auto pageCount = store.getPageCount();

            store.put(5, "Emma");

            require(
                store.getPageCount() == pageCount,
                "Free page was not reused"
            );

            require(
                store.get(5).value() == "Emma",
                "Reused page contains stale data"
            );

            require(
                !store.get(2).has_value(),
                "Deleted key unexpectedly returned"
            );

            std::cout
                << "[PASS] Cached page reuse\n";

            // Test 10: Flush

            store.flush();

            std::cout
                << "[PASS] Explicit database flush\n";
        }

        // Test 11: Restart and persistence

        {

            minidb::RecordStore store(path, 3);

            require(
                store.getCachedPageCount() == 0,
                "Startup scan polluted cache"
            );

            require(
                store.getRecordCount() == 4,
                "Incorrect record count after restart"
            );

            require(
                store.get(1).value() == "Alice Updated",
                "Updated value not persisted"
            );

            require(
                !store.get(2).has_value(),
                "Deleted record restored"
            );

            require(
                store.get(5).value() == "Emma",
                "Reused page not persisted"
            );

            std::cout
                << "[PASS] Persistence after restart\n";

            // Test 12: Cold cache performance

            minidb::RecordStore coldStore(path, 3);

            for (std::size_t i = 0;
                 i < 10000; ++i) {

                require(
                    coldStore.get(1).value()
                        == "Alice Updated",
                    "Incorrect record value"
                );
            }

            auto stats = coldStore.getCacheStats();

            require(
                stats.hits == 9999,
                "Incorrect cold cache hits"
            );

            require(
                stats.misses == 1,
                "Incorrect cold cache misses"
            );

            require(
                stats.diskReads == 1,
                "Unexpected disk reads"
            );

            std::cout
                << "[PASS] Cold cache performance\n";

            std::cout << "\nCache performance:\n";

            std::cout << "Total requests: 10000\n";

            std::cout << "Cache hits: "
                      << stats.hits << '\n';

            std::cout << "Cache misses: "
                      << stats.misses << '\n';

            std::cout << "Disk reads: "
                      << stats.diskReads << '\n';

            std::cout << "Hit ratio: "
                      << coldStore.getCacheHitRatio()
                         * 100
                      << "%\n";
        }

        std::filesystem::remove(path);

        std::cout
            << "\nAll RecordStore cache tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}