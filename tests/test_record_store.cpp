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
        "test_record_store.db";

    try {

        std::filesystem::remove(path);

        {

            minidb::RecordStore store(path);

            require(
                store.getRecordCount() == 0,
                "Database must be empty"
            );

            std::cout << "[PASS] Empty database\n";

            // Insert 100 records

            for (std::uint64_t i = 1;
                 i <= 100; ++i) {

                store.put(
                    i,
                    "Value " + std::to_string(i)
                );
            }

            require(
                store.getRecordCount() == 100,
                "Incorrect record count"
            );

            require(
                store.getPageCount() == 100,
                "Incorrect page count"
            );

            require(
                store.getIndexHeight() > 1,
                "Index did not grow"
            );

            std::cout << "[PASS] Indexed insertion\n";

            // Verify all records

            for (std::uint64_t i = 1;
                 i <= 100; ++i) {

                auto value = store.get(i);

                require(
                    value.has_value(),
                    "Record missing"
                );

                require(
                    value.value() ==
                        "Value " + std::to_string(i),
                    "Incorrect value"
                );
            }

            std::cout << "[PASS] Indexed retrieval\n";

            // Update existing record

            store.put(50, "Updated value");

            require(
                store.get(50).value() ==
                    "Updated value",
                "Update failed"
            );

            require(
                store.getPageCount() == 100,
                "Update allocated unnecessary page"
            );

            std::cout << "[PASS] Indexed update\n";

            // Range search

            auto records = store.range(20, 40);

            require(
                records.size() == 21,
                "Incorrect range size"
            );

            for (std::size_t i = 0;
                 i < records.size(); ++i) {

                require(
                    records[i].key == 20 + i,
                    "Incorrect range order"
                );
            }

            std::cout << "[PASS] Indexed range search\n";

            // Delete record

            require(
                store.remove(25),
                "Deletion failed"
            );

            require(
                !store.get(25).has_value(),
                "Deleted record still exists"
            );

            require(
                store.getFreePageCount() == 1,
                "Free page not tracked"
            );

            require(
                store.getRecordCount() == 99,
                "Incorrect count after deletion"
            );

            std::cout << "[PASS] Indexed deletion\n";

            // Reuse deleted page

            store.put(101, "Reused page");

            require(
                store.getPageCount() == 100,
                "Deleted page was not reused"
            );

            require(
                store.getFreePageCount() == 0,
                "Incorrect free page count"
            );

            require(
                store.get(101).value() ==
                    "Reused page",
                "Reused page value incorrect"
            );

            std::cout << "[PASS] Free page reuse\n";

            // Leave a deleted page for restart test

            require(
                store.remove(30),
                "Deletion before restart failed"
            );
        }

        // Reopen database and rebuild index

        {

            minidb::RecordStore store(path);

            require(
                store.getRecordCount() == 99,
                "Incorrect count after restart"
            );

            require(
                store.get(50).value() ==
                    "Updated value",
                "Updated value not persisted"
            );

            require(
                !store.get(25).has_value(),
                "Deleted key restored"
            );

            require(
                !store.get(30).has_value(),
                "Deleted key restored"
            );

            require(
                store.get(101).value() ==
                    "Reused page",
                "Inserted value not persisted"
            );

            require(
                store.getFreePageCount() == 1,
                "Free pages not reconstructed"
            );

            std::cout << "[PASS] Persistent index reconstruction\n";

            store.put(102, "After restart");

            require(
                store.getPageCount() == 100,
                "Free page reuse after restart failed"
            );

            require(
                store.get(102).value() ==
                    "After restart",
                "Insertion after restart failed"
            );

            std::cout << "[PASS] Free page reuse after restart\n";

            auto records = store.list();

            require(
                records.size() == 100,
                "Incorrect list size"
            );

            for (std::size_t i = 1;
                 i < records.size(); ++i) {

                require(
                    records[i - 1].key < records[i].key,
                    "Records are not sorted"
                );
            }

            std::cout << "[PASS] Sorted record listing\n";
        }

        std::filesystem::remove(path);

        std::cout
            << "\nAll RecordStore integration tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr << "[FAIL] "
                  << e.what() << '\n';

        return 1;
    }
}