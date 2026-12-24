#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <string>

#include "engine/database_engine.h"

using namespace minidb;

void require(
    bool condition,
    const char* message
) {

    if (!condition) {

        throw std::runtime_error(message);
    }
}

int main() {

    const std::string dbPath =
        "test_database_engine.db";

    const std::string walPath =
        dbPath + ".wal";

    try {

        std::filesystem::remove(dbPath);

        std::filesystem::remove(walPath);

        {

            DatabaseEngine db(dbPath, 4);

            // Test 1: Initialization

            require(
                db.isHealthy(),
                "Database not healthy"
            );

            require(
                db.getWALStats().recordCount == 0,
                "New WAL not empty"
            );

            std::cout
                << "[PASS] Engine initialization\n";

            // Test 2: Automatic PUT logging

            db.put(101, "Alice");

            db.put(102, "Bob");

            db.put(103, "Charlie");

            require(
                db.getWALStats().recordCount == 3,
                "PUT operations not logged"
            );

            require(
                db.get(101).value() == "Alice",
                "PUT operation failed"
            );

            std::cout
                << "[PASS] Automatic PUT logging\n";

            // Test 3: Automatic update logging

            db.put(101, "Alice Updated");

            require(
                db.getWALStats().recordCount == 4,
                "Update not logged"
            );

            require(
                db.get(101).value()
                    == "Alice Updated",
                "Update failed"
            );

            std::cout
                << "[PASS] Automatic update logging\n";

            // Test 4: Automatic DELETE logging

            require(
                db.remove(102),
                "DELETE failed"
            );

            require(
                db.getWALStats().recordCount == 5,
                "DELETE not logged"
            );

            require(
                !db.get(102).has_value(),
                "Deleted record still exists"
            );

            std::cout
                << "[PASS] Automatic DELETE logging\n";

            // Test 5: Missing DELETE

            require(
                !db.remove(999),
                "Missing DELETE unexpectedly succeeded"
            );

            require(
                db.getWALStats().recordCount == 5,
                "Unnecessary DELETE logged"
            );

            std::cout
                << "[PASS] Missing DELETE handling\n";

            // Test 6: Read operations do not log

            db.get(101);

            db.list();

            db.range(101, 103);

            require(
                db.getWALStats().recordCount == 5,
                "Read operations modified WAL"
            );

            std::cout
                << "[PASS] Read-only operations\n";

            // Test 7: Invalid payload handling

            bool rejected = false;

            try {

                db.put(
                    500,
                    std::string(
                        RecordSerializer::
                            MAX_VALUE_SIZE + 1,
                        'X'
                    )
                );

            } catch (const std::invalid_argument&) {

                rejected = true;
            }

            require(
                rejected,
                "Oversized payload accepted"
            );

            require(
                db.isHealthy(),
                "Validation failure damaged engine"
            );

            require(
                db.getWALStats().recordCount == 5,
                "Invalid payload logged"
            );

            std::cout
                << "[PASS] Invalid payload handling\n";

            db.flush();
        }

        // Test 8: Simulate an unapplied WAL operation

        {

            WALManager wal(walPath);

            wal.appendPut(104, "David");
        }

        {

            DatabaseEngine db(dbPath, 4);

            require(
                db.get(104).value() == "David",
                "Automatic recovery failed"
            );

            require(
                db.get(101).value()
                    == "Alice Updated",
                "Existing record damaged"
            );

            require(
                !db.get(102).has_value(),
                "Deleted record restored"
            );

            require(
                db.getRecoveryStats()
                    .recordsProcessed == 6,
                "Incorrect recovery count"
            );

            std::cout
                << "[PASS] Automatic startup recovery\n";

            // Test 9: Recovery does not append WAL

            require(
                db.getWALStats().recordCount == 6,
                "Recovery duplicated WAL entries"
            );

            std::cout
                << "[PASS] Recovery without duplicate logging\n";

            // Test 10: Checkpoint

            db.checkpoint();

            auto stats = db.getWALStats();

            require(
                stats.recordCount == 0,
                "Checkpoint did not clear WAL"
            );

            require(
                stats.fileSize == 0,
                "Checkpoint did not truncate WAL"
            );

            require(
                stats.nextLSN == 1,
                "New WAL generation not initialized"
            );

            require(
                stats.checkpoints == 1,
                "Checkpoint count incorrect"
            );

            require(
                db.getRecordCount() == 3,
                "Checkpoint lost records"
            );

            std::cout
                << "[PASS] Durable checkpoint\n";

            // Test 11: Operations after checkpoint

            db.put(105, "Emma");

            require(
                db.getWALStats().recordCount == 1,
                "Logging after checkpoint failed"
            );

            require(
                db.getWALStats().nextLSN == 2,
                "New generation LSN incorrect"
            );

            std::cout
                << "[PASS] Operations after checkpoint\n";

            db.flush();
        }

        // Test 12: Restart after checkpoint

        {

            DatabaseEngine db(dbPath, 4);

            require(
                db.getRecordCount() == 4,
                "Records lost after checkpoint restart"
            );

            require(
                db.get(101).value()
                    == "Alice Updated",
                "Checkpointed record lost"
            );

            require(
                db.get(104).value() == "David",
                "Recovered record lost"
            );

            require(
                db.get(105).value() == "Emma",
                "Post-checkpoint record lost"
            );

            require(
                db.getRecoveryStats()
                    .recordsProcessed == 1,
                "Old WAL records unexpectedly replayed"
            );

            std::cout
                << "[PASS] Restart after checkpoint\n";

            // Test 13: Repeated checkpoints

            for (int i = 0; i < 3; ++i) {

                db.checkpoint();

                require(
                    db.getWALStats().fileSize == 0,
                    "Repeated checkpoint failed"
                );

                require(
                    db.getRecordCount() == 4,
                    "Repeated checkpoint lost records"
                );
            }

            std::cout
                << "[PASS] Repeated checkpoints\n";
        }

        // Test 14: Restart with empty WAL

        {

            DatabaseEngine db(dbPath, 4);

            require(
                db.getRecoveryStats()
                    .recordsProcessed == 0,
                "Empty WAL unexpectedly replayed"
            );

            require(
                db.getRecordCount() == 4,
                "Checkpointed database not persisted"
            );

            std::cout
                << "[PASS] Restart with empty WAL\n";
        }

        // Test 15: Recover deletion after checkpoint

        {

            WALManager wal(walPath);

            wal.appendDelete(101);
        }

        {

            DatabaseEngine db(dbPath, 4);

            require(
                !db.get(101).has_value(),
                "Pending DELETE not recovered"
            );

            require(
                db.getRecordCount() == 3,
                "Incorrect recovered record count"
            );

            db.checkpoint();

            std::cout
                << "[PASS] DELETE recovery after checkpoint\n";
        }

        std::filesystem::remove(dbPath);

        std::filesystem::remove(walPath);

        std::cout
            << "\nAll DatabaseEngine tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}