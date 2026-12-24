#pragma once

#include <cstdint>
#include <string>

#include "storage/disk_manager.h"

namespace minidb {

struct Record {
    std::uint64_t key;
    std::string value;
};

class RecordSerializer {
public:
    static constexpr std::size_t HEADER_SIZE = 16;

    static constexpr std::size_t MAX_VALUE_SIZE =
        PAGE_SIZE - HEADER_SIZE;

    static PageData serialize(const Record& record);

    static Record deserialize(const PageData& data);
};

}