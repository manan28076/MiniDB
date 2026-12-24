#include <iostream>
#include <stdexcept>
#include <filesystem>

#include "buffer/buffer_pool_manager.h"

void require(bool condition, const char* message) {

    if (!condition) {

        throw std::runtime_error(message);
    }
}

int main() {

    const std::string path =
        "test_buffer_pool_write.db";

    try {

        std::filesystem::remove(path);

        {

            minidb::DiskManager disk(path);

            // Create five test pages

            for (std::size_t i = 0; i < 5; ++i) {

                auto id = disk.allocatePage();

                minidb::PageData data{};

                data[0] =
                    static_cast<char>('A' + i);

                disk.writePage(id, data);
            }

            disk.flush();

            minidb::BufferPoolManager pool(2, disk);

            // Test 1: Pin page

            pool.pinPage(0);

            require(
                pool.getPinCount(0) == 1,
                "Incorrect initial pin count"
            );

            std::cout << "[PASS] Pin page\n";

            // Test 2: Multiple pins

            pool.pinPage(0);

            require(
                pool.getPinCount(0) == 2,
                "Multiple pins failed"
            );

            std::cout << "[PASS] Multiple pins\n";

            // Test 3: Unpin page

            require(
                pool.unpinPage(0),
                "Unpin failed"
            );

            require(
                pool.getPinCount(0) == 1,
                "Incorrect pin count"
            );

            std::cout << "[PASS] Unpin page\n";

            // Test 4: All frames pinned

            pool.pinPage(1);

            bool rejected = false;

            try {

                pool.pinPage(2);

            } catch (const std::runtime_error&) {

                rejected = true;
            }

            require(
                rejected,
                "Pinned frame was evicted"
            );

            require(
                pool.contains(0) && pool.contains(1),
                "Pinned pages were lost"
            );

            std::cout << "[PASS] All frames pinned\n";

            // Test 5: Dirty page tracking

            minidb::PageData modified{};

            modified[0] = 'X';

            pool.writePage(0, modified);

            require(
                pool.isDirty(0),
                "Modified page not marked dirty"
            );

            require(
                pool.fetchPage(0)[0] == 'X',
                "Cached data not updated"
            );

            require(
                disk.readPage(0)[0] == 'A',
                "Page written to disk too early"
            );

            std::cout << "[PASS] Dirty page tracking\n";

            // Test 6: Explicit flush

            require(
                pool.flushPage(0),
                "Flush failed"
            );

            require(
                !pool.isDirty(0),
                "Dirty flag not cleared"
            );

            require(
                disk.readPage(0)[0] == 'X',
                "Modified data not persisted"
            );

            require(
                pool.getStats().diskWrites == 1,
                "Incorrect disk write count"
            );

            std::cout << "[PASS] Explicit flush\n";

            // Test 7: Dirty page eviction

            modified[0] = 'Y';

            pool.writePage(0, modified);

            pool.unpinPage(0);

            // Page 1 is pinned, so page 0
            // must be selected for eviction

            pool.pinPage(2);

            require(
                !pool.contains(0),
                "Dirty page was not evicted"
            );

            require(
                pool.contains(1),
                "Pinned page was evicted"
            );

            require(
                disk.readPage(0)[0] == 'Y',
                "Dirty eviction lost data"
            );

            require(
                pool.getStats().dirtyEvictions == 1,
                "Incorrect dirty eviction count"
            );

            std::cout << "[PASS] Dirty page eviction\n";

            // Test 8: Flush all pages

            modified[0] = 'M';

            pool.writePage(1, modified);

            modified[0] = 'N';

            pool.writePage(2, modified);

            pool.flushAllPages();

            require(
                disk.readPage(1)[0] == 'M',
                "Page 1 not persisted"
            );

            require(
                disk.readPage(2)[0] == 'N',
                "Page 2 not persisted"
            );

            require(
                !pool.isDirty(1) &&
                !pool.isDirty(2),
                "Dirty flags not cleared"
            );

            std::cout << "[PASS] Flush all pages\n";

            // Test 9: Invalid unpin

            pool.unpinPage(1);

            pool.unpinPage(2);

            require(
                !pool.unpinPage(1),
                "Extra unpin was accepted"
            );

            require(
                !pool.unpinPage(999),
                "Unknown page unpin accepted"
            );

            std::cout << "[PASS] Invalid unpin\n";

            // Test 10: Reject unpinned writes

            rejected = false;

            try {

                pool.writePage(1, modified);

            } catch (const std::runtime_error&) {

                rejected = true;
            }

            require(
                rejected,
                "Unpinned page write accepted"
            );

            std::cout
                << "[PASS] Reject unpinned writes\n";

            // Test 11: Clean pages not rewritten

            auto writesBefore =
                pool.getStats().diskWrites;

            pool.flushAllPages();

            require(
                pool.getStats().diskWrites
                    == writesBefore,
                "Clean pages unnecessarily written"
            );

            std::cout
                << "[PASS] Clean page optimization\n";

            // Test 12: Repeated updates

            pool.resetStats();

            pool.pinPage(3);

            for (std::size_t i = 0;
                 i < 10000; ++i) {

                modified[0] = 'Z';

                pool.writePage(3, modified);
            }

            pool.unpinPage(3);

            pool.flushAllPages();

            require(
                pool.getStats().diskWrites == 1,
                "Repeated writes not consolidated"
            );

            require(
                disk.readPage(3)[0] == 'Z',
                "Final modification lost"
            );

            std::cout
                << "[PASS] 10,000 buffered writes\n";

            std::cout << "\nWrite performance:\n";

            std::cout
                << "Logical writes: 10000\n";

            std::cout
                << "Disk writes: "
                << pool.getStats().diskWrites
                << '\n';
        }

        // Test 13: Reopen database

        {

            minidb::DiskManager disk(path);

            minidb::BufferPoolManager pool(2, disk);

            require(
                pool.fetchPage(0)[0] == 'Y',
                "Page 0 persistence failed"
            );

            require(
                pool.fetchPage(1)[0] == 'M',
                "Page 1 persistence failed"
            );

            require(
                pool.fetchPage(2)[0] == 'N',
                "Page 2 persistence failed"
            );

            require(
                pool.fetchPage(3)[0] == 'Z',
                "Page 3 persistence failed"
            );

            std::cout
                << "[PASS] Persistence after restart\n";
        }

        std::filesystem::remove(path);

        std::cout
            << "\nAll buffer pool write tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr << "[FAIL] "
                  << e.what() << '\n';

        return 1;
    }
}