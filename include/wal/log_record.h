#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

#include "storage/record.h"

namespace minidb {

using LSN = std::uint64_t;

enum class LogType : std::uint8_t {

    PUT = 1,

    DELETE = 2
};

struct LogRecord {

    LSN lsn;

    LogType type;

    std::uint64_t key;

    std::string value;
};

class LogRecordSerializer {
public:

    static constexpr std::size_t HEADER_SIZE = 25;

    static constexpr std::size_t CHECKSUM_SIZE = 4;

    static constexpr std::size_t MIN_RECORD_SIZE =
        HEADER_SIZE + CHECKSUM_SIZE;

    static constexpr std::size_t MAX_PAYLOAD_SIZE =
        RecordSerializer::MAX_VALUE_SIZE;

    static constexpr std::size_t MAX_RECORD_SIZE =
        MIN_RECORD_SIZE + MAX_PAYLOAD_SIZE;

    static std::vector<std::uint8_t> serialize(
        const LogRecord& record
    );

    static LogRecord deserialize(
        const std::vector<std::uint8_t>& data
    );

    static std::size_t getRecordSize(
        const std::vector<std::uint8_t>& header
    );

    static std::uint32_t calculateChecksum(
        const std::uint8_t* data,
        std::size_t size
    );
};

}