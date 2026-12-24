#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

#include "wal/recovery_manager.h"

using namespace minidb;

void require(
    bool condition,
    const char* message
) {

    if (!condition) {

        throw std::runtime_error(message);
    }
}

std::map<std::uint64_t, std::string>
snapshot(RecordStore& store) {

    std::map<std::uint64_t, std::string> result;

    for (const auto& record : store.list()) {

        result[record.key] = record.value;
    }

    return result;
}

int main() {

    const std::string dbPath =
        "test_recovery.db";

    const std::string walPath =
        "test_recovery.wal";

    try {

        std::filesystem::remove(dbPath);

        std::filesystem::remove(walPath);

        // Test 1: Empty WAL recovery

        {

            RecordStore store(dbPath, 4);

            WALManager wal(walPath);

            auto stats =
                RecoveryManager::recover(
                    wal,
                    store
                );

            require(
                stats.recordsProcessed == 0,
                "Empty WAL processed records"
            );

            require(
                store.getRecordCount() == 0,
                "Empty recovery created records"
            );

            std::cout
                << "[PASS] Empty WAL recovery\n";
        }

        // Test 2: Recover unapplied PUT

        {

            WALManager wal(walPath);

            wal.appendPut(101, "Manan");

            // Operation exists only in WAL
        }

        {

            RecordStore store(dbPath, 4);

            WALManager wal(walPath);

            require(
                !store.get(101).has_value(),
                "Record unexpectedly exists"
            );

            auto stats =
                RecoveryManager::recover(
                    wal,
                    store
                );

            require(
                store.get(101).value() == "Manan",
                "Unapplied PUT not recovered"
            );

            require(
                stats.recordsProcessed == 1,
                "Incorrect replay count"
            );

            require(
                stats.lastReplayedLSN == 1,
                "Incorrect replay LSN"
            );

            std::cout
                << "[PASS] Recover unapplied PUT\n";
        }

        // Test 3: Recover unapplied update

        {

            WALManager wal(walPath);

            wal.appendPut(
                101,
                "Manan Updated"
            );
        }

        {

            RecordStore store(dbPath, 4);

            WALManager wal(walPath);

            RecoveryManager::recover(
                wal,
                store
            );

            require(
                store.get(101).value()
                    == "Manan Updated",
                "Update recovery failed"
            );

            require(
                store.getRecordCount() == 1,
                "Update created duplicate record"
            );

            std::cout
                << "[PASS] Recover unapplied update\n";
        }

        // Test 4: Recover unapplied DELETE

        {

            WALManager wal(walPath);

            wal.appendDelete(101);
        }

        {

            RecordStore store(dbPath, 4);

            WALManager wal(walPath);

            RecoveryManager::recover(
                wal,
                store
            );

            require(
                !store.get(101).has_value(),
                "DELETE recovery failed"
            );

            std::cout
                << "[PASS] Recover unapplied DELETE\n";
        }

        // Test 5: Mixed operations

        {

            WALManager wal(walPath);

            wal.appendPut(201, "Alice");

            wal.appendPut(202, "Bob");

            wal.appendPut(203, "Charlie");

            wal.appendPut(202, "Bob Updated");

            wal.appendDelete(201);

            wal.appendDelete(999);
        }

        {

            RecordStore store(dbPath, 4);

            WALManager wal(walPath);

            auto stats =
                RecoveryManager::recover(
                    wal,
                    store
                );

            require(
                store.getRecordCount() == 2,
                "Incorrect recovered record count"
            );

            require(
                store.get(202).value()
                    == "Bob Updated",
                "Mixed update recovery failed"
            );

            require(
                store.get(203).value()
                    == "Charlie",
                "Mixed PUT recovery failed"
            );

            require(
                !store.get(201).has_value(),
                "Mixed DELETE recovery failed"
            );

            require(
                stats.recordsProcessed == 9,
                "Incorrect mixed replay count"
            );

            require(
                stats.putOperations == 6,
                "Incorrect PUT operation count"
            );

            require(
                stats.deleteOperations == 3,
                "Incorrect DELETE operation count"
            );

            require(
                stats.lastReplayedLSN == 9,
                "Incorrect final LSN"
            );

            std::cout
                << "[PASS] Mixed operation recovery\n";

            // Test 6: Idempotent replay

            auto before = snapshot(store);

            for (int i = 0; i < 5; ++i) {

                RecoveryManager::recover(
                    wal,
                    store
                );

                require(
                    snapshot(store) == before,
                    "Repeated replay changed state"
                );
            }

            std::cout
                << "[PASS] Idempotent replay\n";

            // Test 7: WAL not modified by recovery

            require(
                wal.getRecordCount() == 9 &&
                wal.getNextLSN() == 10,
                "Recovery modified WAL state"
            );

            std::cout
                << "[PASS] WAL unchanged by recovery\n";
        }

        // Test 8: Persistence after recovery

        {

            RecordStore store(dbPath, 4);

            require(
                store.getRecordCount() == 2,
                "Recovered records not persisted"
            );

            require(
                store.get(202).value()
                    == "Bob Updated",
                "Recovered value not persisted"
            );

            require(
                !store.get(201).has_value(),
                "Deleted record reappeared"
            );

            std::cout
                << "[PASS] Recovery persistence\n";
        }

        // Test 9: Recovery with incomplete WAL tail

        {

            LogRecord incomplete{
                10,
                LogType::PUT,
                204,
                "Incomplete record"
            };

            auto data =
                LogRecordSerializer::serialize(
                    incomplete
                );

            std::ofstream file(
                walPath,
                std::ios::binary |
                std::ios::app
            );

            file.write(
                reinterpret_cast<const char*>(
                    data.data()
                ),
                LogRecordSerializer::HEADER_SIZE + 2
            );

            require(
                static_cast<bool>(file),
                "Unable to write incomplete tail"
            );
        }

        {

            WALManager wal(walPath);

            RecordStore store(dbPath, 4);

            auto stats =
                RecoveryManager::recover(
                    wal,
                    store
                );

            require(
                stats.recoveredIncompleteTail,
                "Incomplete tail not reported"
            );

            require(
                !store.get(204).has_value(),
                "Incomplete record was replayed"
            );

            require(
                stats.recordsProcessed == 9,
                "Valid records lost during repair"
            );

            std::cout
                << "[PASS] Incomplete tail recovery\n";
        }

        // Test 10: Reconstruct from WAL only

        std::filesystem::remove(dbPath);

        {

            RecordStore store(dbPath, 4);

            WALManager wal(walPath);

            RecoveryManager::recover(
                wal,
                store
            );

            require(
                store.getRecordCount() == 2,
                "Database reconstruction failed"
            );

            require(
                store.get(202).value()
                    == "Bob Updated",
                "Reconstructed value incorrect"
            );

            require(
                store.get(203).value()
                    == "Charlie",
                "Reconstructed record missing"
            );

            std::cout
                << "[PASS] WAL-only reconstruction\n";
        }

        // Test 11: Large-scale recovery

        std::filesystem::remove(dbPath);

        std::filesystem::remove(walPath);

        std::map<std::uint64_t, std::string> expected;

        {

            WALManager wal(walPath);

            // Insert 200 records

            for (std::uint64_t i = 1;
                 i <= 200; ++i) {

                std::string value =
                    "Value " + std::to_string(i);

                wal.appendPut(i, value);

                expected[i] = value;
            }

            // Update 50 records

            for (std::uint64_t i = 1;
                 i <= 50; ++i) {

                std::string value =
                    "Updated " + std::to_string(i);

                wal.appendPut(i, value);

                expected[i] = value;
            }

            // Delete 50 records

            for (std::uint64_t i = 151;
                 i <= 200; ++i) {

                wal.appendDelete(i);

                expected.erase(i);
            }
        }

        {

            RecordStore store(dbPath, 16);

            WALManager wal(walPath);

            auto stats =
                RecoveryManager::recover(
                    wal,
                    store
                );

            require(
                stats.recordsProcessed == 300,
                "Incorrect large replay count"
            );

            require(
                store.getRecordCount() == 150,
                "Incorrect final database size"
            );

            require(
                snapshot(store) == expected,
                "Recovered database differs from expected"
            );

            std::cout
                << "[PASS] Large-scale recovery\n";

            // Test 12: Repeated large-scale recovery

            RecoveryManager::recover(
                wal,
                store
            );

            require(
                snapshot(store) == expected,
                "Repeated large replay failed"
            );

            std::cout
                << "[PASS] Large-scale idempotency\n";

            std::cout
                << "\nRecovery statistics:\n";

            std::cout
                << "Records processed: "
                << stats.recordsProcessed << '\n';

            std::cout
                << "PUT operations: "
                << stats.putOperations << '\n';

            std::cout
                << "DELETE operations: "
                << stats.deleteOperations << '\n';

            std::cout
                << "Skipped operations: "
                << stats.skippedOperations << '\n';

            std::cout
                << "Last replayed LSN: "
                << stats.lastReplayedLSN << '\n';

            std::cout
                << "Final active records: "
                << store.getRecordCount() << '\n';

            std::cout
                << "Recovery time: "
                << stats.recoveryTimeMs
                << " ms\n";
        }

        std::filesystem::remove(dbPath);

        std::filesystem::remove(walPath);

        std::cout
            << "\nAll Recovery Manager tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}