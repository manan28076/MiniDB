#include <iostream>
#include <stdexcept>
#include <limits>
#include <string>

#include "wal/log_record.h"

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

    try {

        // Test 1: PUT serialization

        LogRecord put{
            1,
            LogType::PUT,
            101,
            "Manan"
        };

        auto data =
            LogRecordSerializer::serialize(put);

        require(
            data.size() == 34,
            "Incorrect serialized size"
        );

        auto decoded =
            LogRecordSerializer::deserialize(data);

        require(
            decoded.lsn == 1 &&
            decoded.type == LogType::PUT &&
            decoded.key == 101 &&
            decoded.value == "Manan",
            "PUT round trip failed"
        );

        std::cout << "[PASS] PUT serialization\n";

        // Test 2: DELETE serialization

        LogRecord deletion{
            2,
            LogType::DELETE,
            101,
            ""
        };

        auto deleteData =
            LogRecordSerializer::serialize(deletion);

        auto deleteRecord =
            LogRecordSerializer::deserialize(
                deleteData
            );

        require(
            deleteRecord.type == LogType::DELETE &&
            deleteRecord.key == 101 &&
            deleteRecord.value.empty(),
            "DELETE round trip failed"
        );

        require(
            deleteData.size() == 29,
            "Incorrect DELETE size"
        );

        std::cout << "[PASS] DELETE serialization\n";

        // Test 3: Maximum payload

        LogRecord large{
            3,
            LogType::PUT,
            200,
            std::string(
                LogRecordSerializer::MAX_PAYLOAD_SIZE,
                'X'
            )
        };

        auto largeData =
            LogRecordSerializer::serialize(large);

        require(
            LogRecordSerializer::deserialize(
                largeData
            ).value == large.value,
            "Maximum payload failed"
        );

        std::cout << "[PASS] Maximum payload\n";

        // Test 4: Oversized payload

        large.value.push_back('Y');

        requireThrows(
            [&]() {

                LogRecordSerializer::serialize(large);
            },
            "Oversized payload accepted"
        );

        std::cout << "[PASS] Oversized payload\n";

        // Test 5: Invalid magic

        auto corrupted = data;

        corrupted[0] = 'X';

        requireThrows(
            [&]() {

                LogRecordSerializer::deserialize(
                    corrupted
                );
            },
            "Invalid magic accepted"
        );

        std::cout << "[PASS] Invalid magic\n";

        // Test 6: Corrupted payload

        corrupted = data;

        corrupted[
            LogRecordSerializer::HEADER_SIZE
        ] ^= 1;

        requireThrows(
            [&]() {

                LogRecordSerializer::deserialize(
                    corrupted
                );
            },
            "Corrupted payload accepted"
        );

        std::cout << "[PASS] Corruption detection\n";

        // Test 7: Truncated WAL records

        for (std::size_t i = 0;
             i < data.size(); ++i) {

            auto truncated = data;

            truncated.resize(i);

            requireThrows(
                [&]() {

                    LogRecordSerializer::deserialize(
                        truncated
                    );
                },
                "Truncated record accepted"
            );
        }

        std::cout << "[PASS] Truncated records\n";

        // Test 8: Invalid operation type

        LogRecord invalid{
            4,
            static_cast<LogType>(99),
            100,
            ""
        };

        requireThrows(
            [&]() {

                LogRecordSerializer::serialize(
                    invalid
                );
            },
            "Invalid operation accepted"
        );

        std::cout << "[PASS] Invalid operation type\n";

        // Test 9: Invalid DELETE payload

        deletion.value = "Invalid";

        requireThrows(
            [&]() {

                LogRecordSerializer::serialize(
                    deletion
                );
            },
            "DELETE payload accepted"
        );

        std::cout << "[PASS] Invalid DELETE payload\n";

        // Test 10: Maximum integer values

        auto maxValue =
            std::numeric_limits<std::uint64_t>::max();

        LogRecord boundary{
            maxValue,
            LogType::PUT,
            maxValue,
            "Boundary"
        };

        auto boundaryRecord =
            LogRecordSerializer::deserialize(
                LogRecordSerializer::serialize(
                    boundary
                )
            );

        require(
            boundaryRecord.lsn == maxValue &&
            boundaryRecord.key == maxValue,
            "Maximum integer round trip failed"
        );

        std::cout << "[PASS] Integer boundaries\n";

        // Test 11: Binary payload

        LogRecord binary{
            5,
            LogType::PUT,
            300,
            std::string("A\0B", 3)
        };

        require(
            LogRecordSerializer::deserialize(
                LogRecordSerializer::serialize(binary)
            ).value == binary.value,
            "Binary payload failed"
        );

        std::cout << "[PASS] Binary payload\n";

        // Test 12: Known CRC32 test vector

        std::string sample = "123456789";

        auto crc =
            LogRecordSerializer::calculateChecksum(
                reinterpret_cast<const std::uint8_t*>(
                    sample.data()
                ),
                sample.size()
            );

        require(
            crc == 0xCBF43926u,
            "Incorrect CRC32 implementation"
        );

        std::cout << "[PASS] CRC32 verification\n";

        // Test 13: Invalid LSN

        LogRecord zeroLSN{
            0,
            LogType::PUT,
            100,
            "Invalid"
        };

        requireThrows(
            [&]() {

                LogRecordSerializer::serialize(
                    zeroLSN
                );
            },
            "Zero LSN accepted"
        );

        std::cout << "[PASS] Invalid LSN\n";

        // Test 14: Record size from header

        std::vector<std::uint8_t> header(
            data.begin(),
            data.begin()
                + LogRecordSerializer::HEADER_SIZE
        );

        require(
            LogRecordSerializer::getRecordSize(
                header
            ) == data.size(),
            "Incorrect record size from header"
        );

        std::cout << "[PASS] Header size detection\n";

        // Test 15: Large-scale serialization

        for (std::uint64_t i = 1;
             i <= 10000; ++i) {

            LogRecord original{
                i,
                LogType::PUT,
                i * 10,
                "Value " + std::to_string(i)
            };

            auto restored =
                LogRecordSerializer::deserialize(
                    LogRecordSerializer::serialize(
                        original
                    )
                );

            require(
                restored.lsn == original.lsn &&
                restored.type == original.type &&
                restored.key == original.key &&
                restored.value == original.value,
                "Large-scale round trip failed"
            );
        }

        std::cout
            << "[PASS] 10,000 WAL record round trips\n";

        std::cout
            << "\nAll WAL record tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}