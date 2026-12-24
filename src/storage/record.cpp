#include "storage/record.h"

#include <algorithm>
#include <stdexcept>

namespace minidb {

PageData RecordSerializer::serialize(
    const Record& record
) {
    if (record.value.size() > MAX_VALUE_SIZE) {
        throw std::length_error("Record value too large");
    }

    PageData data{};

    // Record identifier
    data[0] = 'M';
    data[1] = 'D';
    data[2] = 'B';
    data[3] = '1';

    // Store the 8-byte key
    for (std::size_t i = 0; i < 8; ++i) {
        data[4 + i] = static_cast<char>(
            (record.key >> (8 * i)) & 0xFF
        );
    }

    // Store the 4-byte value length
    auto length = static_cast<std::uint32_t>(
        record.value.size()
    );

    for (std::size_t i = 0; i < 4; ++i) {
        data[12 + i] = static_cast<char>(
            (length >> (8 * i)) & 0xFF
        );
    }

    // Store the actual value
    std::copy(
        record.value.begin(),
        record.value.end(),
        data.begin() + HEADER_SIZE
    );

    return data;
}

Record RecordSerializer::deserialize(
    const PageData& data
) {
    if (data[0] != 'M' ||
        data[1] != 'D' ||
        data[2] != 'B' ||
        data[3] != '1') {

        throw std::runtime_error(
            "Invalid record format"
        );
    }

    Record record{};

    // Recover the key
    for (std::size_t i = 0; i < 8; ++i) {
        record.key |=
            static_cast<std::uint64_t>(
                static_cast<unsigned char>(data[4 + i])
            ) << (8 * i);
    }

    // Recover the value length
    std::uint32_t length = 0;

    for (std::size_t i = 0; i < 4; ++i) {
        length |=
            static_cast<std::uint32_t>(
                static_cast<unsigned char>(data[12 + i])
            ) << (8 * i);
    }

    if (length > MAX_VALUE_SIZE) {
        throw std::runtime_error(
            "Invalid record length"
        );
    }

    record.value.assign(
        data.data() + HEADER_SIZE,
        length
    );

    return record;
}

}