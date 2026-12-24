#pragma once

#include <cstdio>
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

#include "wal/log_record.h"

namespace minidb {

class WALManager {
public:

    explicit WALManager(
        const std::string& filePath
    );

    ~WALManager();

    WALManager(const WALManager&) = delete;

    WALManager& operator=(
        const WALManager&
    ) = delete;

    LSN appendPut(
        std::uint64_t key,
        const std::string& value
    );

    LSN appendDelete(
        std::uint64_t key
    );

    std::vector<LogRecord> readAll();

    void sync();
    void resetAfterCheckpoint();
    LSN getNextLSN() const;

    std::size_t getRecordCount() const;

    std::uintmax_t getFileSize() const;

    bool hasRecoveredTail() const;

private:

    std::string filePath_;

    std::FILE* file_ = nullptr;

    LSN nextLSN_ = 1;

    std::size_t recordCount_ = 0;

    bool recoveredTail_ = false;

    bool failed_ = false;

    LSN append(
        LogType type,
        std::uint64_t key,
        const std::string& value
    );

    void initialize();

    std::vector<LogRecord> scan(
        bool repairTail
    );

    void truncateTail(
        std::uintmax_t validSize
    );

    void ensureUsable() const;
};

}