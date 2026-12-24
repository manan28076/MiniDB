#include "wal/log_record.h"

#include <stdexcept>

namespace minidb {

namespace {

// Write an integer in little-endian format

void appendInteger(
    std::vector<std::uint8_t>& data,
    std::uint64_t value,
    std::size_t bytes
) {

    for (std::size_t i = 0; i < bytes; ++i) {

        data.push_back(
            static_cast<std::uint8_t>(
                (value >> (i * 8)) & 0xFF
            )
        );
    }
}

// Read a little-endian integer

std::uint64_t readInteger(
    const std::vector<std::uint8_t>& data,
    std::size_t offset,
    std::size_t bytes
) {

    if (offset > data.size() ||
        bytes > data.size() - offset ||
        bytes > 8) {

        throw std::runtime_error(
            "Invalid WAL integer"
        );
    }

    std::uint64_t value = 0;

    for (std::size_t i = 0; i < bytes; ++i) {

        value |=
            static_cast<std::uint64_t>(
                data[offset + i]
            ) << (i * 8);
    }

    return value;
}

void validateType(LogType type) {

    if (type != LogType::PUT &&
        type != LogType::DELETE) {

        throw std::runtime_error(
            "Invalid WAL operation type"
        );
    }
}

}

// Calculate CRC32 checksum

std::uint32_t
LogRecordSerializer::calculateChecksum(
    const std::uint8_t* data,
    std::size_t size
) {

    std::uint32_t crc = 0xFFFFFFFFu;

    for (std::size_t i = 0; i < size; ++i) {

        crc ^= data[i];

        for (int bit = 0; bit < 8; ++bit) {

            if (crc & 1u) {

                crc =
                    (crc >> 1)
                    ^ 0xEDB88320u;

            } else {

                crc >>= 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFFu;
}

// Serialize a WAL record

std::vector<std::uint8_t>
LogRecordSerializer::serialize(
    const LogRecord& record
) {

    validateType(record.type);

    if (record.lsn == 0) {

        throw std::invalid_argument(
            "LSN must be greater than zero"
        );
    }

    if (record.value.size() > MAX_PAYLOAD_SIZE) {

        throw std::invalid_argument(
            "WAL payload exceeds maximum size"
        );
    }

    if (record.type == LogType::DELETE &&
        !record.value.empty()) {

        throw std::invalid_argument(
            "DELETE record cannot contain a value"
        );
    }

    std::vector<std::uint8_t> data;

    data.reserve(
        MIN_RECORD_SIZE + record.value.size()
    );

    // Magic identifier: WAL1

    data.push_back('W');
    data.push_back('A');
    data.push_back('L');
    data.push_back('1');

    // Log sequence number

    appendInteger(data, record.lsn, 8);

    // Operation type

    data.push_back(
        static_cast<std::uint8_t>(record.type)
    );

    // Record key

    appendInteger(data, record.key, 8);

    // Payload length

    appendInteger(
        data,
        record.value.size(),
        4
    );

    // Payload

    for (unsigned char byte : record.value) {

        data.push_back(byte);
    }

    // Checksum covers header and payload

    auto checksum = calculateChecksum(
        data.data(),
        data.size()
    );

    appendInteger(data, checksum, 4);

    return data;
}

// Determine complete record size from header

std::size_t
LogRecordSerializer::getRecordSize(
    const std::vector<std::uint8_t>& header
) {

    if (header.size() < HEADER_SIZE) {

        throw std::runtime_error(
            "Incomplete WAL header"
        );
    }

    if (header[0] != 'W' ||
        header[1] != 'A' ||
        header[2] != 'L' ||
        header[3] != '1') {

        throw std::runtime_error(
            "Invalid WAL magic"
        );
    }

    auto lsn = readInteger(header, 4, 8);

    if (lsn == 0) {

        throw std::runtime_error(
            "Invalid WAL sequence number"
        );
    }

    auto type =
        static_cast<LogType>(header[12]);

    validateType(type);

    auto length = readInteger(header, 21, 4);

    if (length > MAX_PAYLOAD_SIZE) {

        throw std::runtime_error(
            "Invalid WAL payload length"
        );
    }

    if (type == LogType::DELETE && length != 0) {

        throw std::runtime_error(
            "Invalid DELETE payload"
        );
    }

    return MIN_RECORD_SIZE
           + static_cast<std::size_t>(length);
}

// Deserialize and validate a WAL record

LogRecord LogRecordSerializer::deserialize(
    const std::vector<std::uint8_t>& data
) {

    auto expectedSize = getRecordSize(data);

    if (data.size() != expectedSize) {

        throw std::runtime_error(
            "Incomplete or oversized WAL record"
        );
    }

    std::size_t checksumOffset =
        data.size() - CHECKSUM_SIZE;

    auto storedChecksum =
        static_cast<std::uint32_t>(
            readInteger(data, checksumOffset, 4)
        );

    auto actualChecksum = calculateChecksum(
        data.data(),
        checksumOffset
    );

    if (storedChecksum != actualChecksum) {

        throw std::runtime_error(
            "WAL checksum mismatch"
        );
    }

    LogRecord record{};

    record.lsn = readInteger(data, 4, 8);

    record.type =
        static_cast<LogType>(data[12]);

    record.key = readInteger(data, 13, 8);

    auto length = readInteger(data, 21, 4);

    record.value.assign(
        reinterpret_cast<const char*>(
            data.data() + HEADER_SIZE
        ),
        static_cast<std::size_t>(length)
    );

    return record;
}

}