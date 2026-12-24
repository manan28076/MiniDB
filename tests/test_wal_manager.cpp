#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <string>

#include "wal/wal_manager.h"

using namespace minidb;

void require(bool condition, const char* message) {

    if (!condition) {

        throw std::runtime_error(message);
    }
}

template <typename Function>
void requireThrows(
    Function function,
    const char* message
) {

    bool rejected = false;

    try {

        function();

    } catch (const std::exception&) {

        rejected = true;
    }

    require(rejected, message);
}

int main() {

    const std::string path =
        "test_wal_manager.wal";

    try {

        std::filesystem::remove(path);

        {

            WALManager wal(path);

            // Test 1: Initialization

            require(
                wal.getNextLSN() == 1,
                "Incorrect initial LSN"
            );

            require(
                wal.getRecordCount() == 0,
                "WAL must initially be empty"
            );

            require(
                wal.getFileSize() == 0,
                "New WAL file not empty"
            );

            std::cout
                << "[PASS] WAL initialization\n";

            // Test 2: Append PUT

            auto lsn = wal.appendPut(
                101,
                "Manan"
            );

            require(
                lsn == 1,
                "Incorrect PUT LSN"
            );

            require(
                wal.getRecordCount() == 1,
                "Incorrect record count"
            );

            std::cout
                << "[PASS] Append PUT\n";

            // Test 3: Append DELETE

            lsn = wal.appendDelete(101);

            require(
                lsn == 2,
                "Incorrect DELETE LSN"
            );

            std::cout
                << "[PASS] Append DELETE\n";

            // Test 4: Sequential LSNs

            require(
                wal.appendPut(102, "Alice") == 3,
                "Incorrect sequence number"
            );

            require(
                wal.appendPut(103, "Bob") == 4,
                "Incorrect sequence number"
            );

            require(
                wal.getNextLSN() == 5,
                "Incorrect next LSN"
            );

            std::cout
                << "[PASS] Sequential LSNs\n";

            // Test 5: Read all records

            auto records = wal.readAll();

            require(
                records.size() == 4,
                "Incorrect WAL record count"
            );

            require(
                records[0].key == 101 &&
                records[0].value == "Manan",
                "Incorrect PUT record"
            );

            require(
                records[1].type == LogType::DELETE &&
                records[1].key == 101,
                "Incorrect DELETE record"
            );

            require(
                records[3].value == "Bob",
                "Incorrect final record"
            );

            std::cout
                << "[PASS] Read all records\n";

            // Test 6: Invalid payload rejection

            requireThrows(
                [&]() {

                    wal.appendPut(
                        200,
                        std::string(
                            LogRecordSerializer::
                                MAX_PAYLOAD_SIZE + 1,
                            'X'
                        )
                    );
                },
                "Oversized WAL payload accepted"
            );

            require(
                wal.getNextLSN() == 5 &&
                wal.getRecordCount() == 4,
                "Invalid append changed WAL state"
            );

            std::cout
                << "[PASS] Invalid payload rejection\n";

            // Test 7: Explicit synchronization

            wal.sync();

            require(
                wal.getFileSize() > 0,
                "WAL file is empty"
            );

            std::cout
                << "[PASS] Durable synchronization\n";
        }

        // Test 8: Persistence after restart

        {

            WALManager wal(path);

            require(
                wal.getRecordCount() == 4,
                "Records lost after restart"
            );

            require(
                wal.getNextLSN() == 5,
                "Next LSN not restored"
            );

            require(
                wal.readAll()[0].value == "Manan",
                "WAL data not persisted"
            );

            std::cout
                << "[PASS] Persistence after restart\n";

            // Test 9: Append after restart

            require(
                wal.appendPut(104, "Charlie") == 5,
                "LSN not continued after restart"
            );

            std::cout
                << "[PASS] Append after restart\n";
        }

        auto validSize =
            std::filesystem::file_size(path);

        // Test 10: Incomplete header

        {

            std::ofstream file(
                path,
                std::ios::binary | std::ios::app
            );

            file.write("WAL", 3);

            require(
                static_cast<bool>(file),
                "Unable to create incomplete header"
            );
        }

        {

            WALManager wal(path);

            require(
                wal.hasRecoveredTail(),
                "Incomplete header not detected"
            );

            require(
                wal.getFileSize() == validSize,
                "Incomplete header not removed"
            );

            require(
                wal.getRecordCount() == 5,
                "Valid records lost"
            );

            std::cout
                << "[PASS] Incomplete header recovery\n";
        }

        // Test 11: Incomplete payload

        {

            LogRecord partial{
                6,
                LogType::PUT,
                105,
                "Incomplete value"
            };

            auto data =
                LogRecordSerializer::serialize(partial);

            std::ofstream file(
                path,
                std::ios::binary | std::ios::app
            );

            file.write(
                reinterpret_cast<const char*>(
                    data.data()
                ),
                LogRecordSerializer::HEADER_SIZE + 2
            );

            require(
                static_cast<bool>(file),
                "Unable to create incomplete payload"
            );
        }

        {

            WALManager wal(path);

            require(
                wal.hasRecoveredTail(),
                "Incomplete payload not detected"
            );

            require(
                wal.getFileSize() == validSize,
                "Incomplete payload not removed"
            );

            require(
                wal.getNextLSN() == 6,
                "Incorrect LSN after tail repair"
            );

            std::cout
                << "[PASS] Incomplete payload recovery\n";

            // Test 12: Append after tail repair

            require(
                wal.appendPut(105, "David") == 6,
                "Append after tail repair failed"
            );

            require(
                wal.getRecordCount() == 6,
                "Incorrect record count after repair"
            );

            std::cout
                << "[PASS] Append after tail repair\n";

            // Test 13: Multiple durable appends

            for (std::uint64_t i = 0;
                 i < 100; ++i) {

                wal.appendPut(
                    1000 + i,
                    "Value " + std::to_string(i)
                );
            }

            require(
                wal.getRecordCount() == 106,
                "Incorrect bulk append count"
            );

            auto records = wal.readAll();

            for (std::size_t i = 0;
                 i < records.size(); ++i) {

                require(
                    records[i].lsn == i + 1,
                    "Incorrect WAL ordering"
                );
            }

            std::cout
                << "[PASS] 100 durable appends\n";
        }

        // Test 14: Checksum corruption detection

        {

            std::fstream file(
                path,
                std::ios::binary |
                std::ios::in |
                std::ios::out
            );

            require(
                static_cast<bool>(file),
                "Unable to open WAL for corruption test"
            );

            file.seekg(
                LogRecordSerializer::HEADER_SIZE
            );

            char byte = 0;

            file.read(&byte, 1);

            byte ^= 1;

            file.seekp(
                LogRecordSerializer::HEADER_SIZE
            );

            file.write(&byte, 1);

            require(
                static_cast<bool>(file),
                "Unable to corrupt test record"
            );
        }

        auto corruptedSize =
            std::filesystem::file_size(path);

        requireThrows(
            [&]() {

                WALManager wal(path);
            },
            "Corrupted WAL record accepted"
        );

        require(
            std::filesystem::file_size(path)
                == corruptedSize,
            "Corrupted WAL silently truncated"
        );

        std::cout
            << "[PASS] Checksum corruption detection\n";

        std::filesystem::remove(path);

        // Test 15: Invalid sequence ordering

        {

            LogRecord invalid{
                5,
                LogType::PUT,
                100,
                "Invalid sequence"
            };

            auto data =
                LogRecordSerializer::serialize(invalid);

            std::ofstream file(
                path,
                std::ios::binary
            );

            file.write(
                reinterpret_cast<const char*>(
                    data.data()
                ),
                data.size()
            );

            require(
                static_cast<bool>(file),
                "Unable to create sequence test"
            );
        }

        requireThrows(
            [&]() {

                WALManager wal(path);
            },
            "Invalid LSN ordering accepted"
        );

        std::cout
            << "[PASS] Invalid LSN ordering\n";

        std::filesystem::remove(path);

        std::cout
            << "\nAll WAL Manager tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}