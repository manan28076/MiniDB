#include "wal/wal_manager.h"

#include <filesystem>
#include <stdexcept>
#include <limits>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace minidb {
void WALManager::resetAfterCheckpoint() {

    ensureUsable();

    // Ensure all WAL records are synchronized

    sync();

    // Truncate the WAL only after the caller
    // has durably synchronized the database

#ifdef _WIN32

    if (_chsize_s(_fileno(file_), 0) != 0) {

#else

    if (::ftruncate(fileno(file_), 0) != 0) {

#endif

        failed_ = true;

        throw std::runtime_error(
            "WAL checkpoint truncation failed"
        );
    }

    std::clearerr(file_);

    if (std::fseek(file_, 0, SEEK_SET) != 0) {

        failed_ = true;

        throw std::runtime_error(
            "WAL reposition after checkpoint failed"
        );
    }

    // Synchronize the truncated WAL

    sync();

    // Start a new log generation

    nextLSN_ = 1;

    recordCount_ = 0;

    recoveredTail_ = false;
}
// Open or create WAL file

WALManager::WALManager(
    const std::string& filePath
)
    : filePath_(filePath) {

    auto parent =
        std::filesystem::path(filePath_).parent_path();

    if (!parent.empty()) {

        std::filesystem::create_directories(parent);
    }

    file_ = std::fopen(
        filePath_.c_str(),
        "a+b"
    );

    if (!file_) {

        throw std::runtime_error(
            "Unable to open WAL file"
        );
    }

    try {

        initialize();

    } catch (...) {

        std::fclose(file_);

        file_ = nullptr;

        throw;
    }
}

// Close WAL file

WALManager::~WALManager() {

    if (file_) {

        std::fclose(file_);
    }
}

// Reject operations after an I/O failure

void WALManager::ensureUsable() const {

    if (!file_ || failed_) {

        throw std::runtime_error(
            "WAL unavailable after I/O failure"
        );
    }
}

// Restore WAL state during startup

void WALManager::initialize() {

    auto records = scan(true);

    recordCount_ = records.size();

    if (!records.empty()) {

        LSN lastLSN = records.back().lsn;

        if (lastLSN ==
            std::numeric_limits<LSN>::max()) {

            throw std::overflow_error(
                "WAL sequence number exhausted"
            );
        }

        nextLSN_ = lastLSN + 1;
    }
}

// Synchronize WAL to persistent storage

void WALManager::sync() {

    ensureUsable();

    // Flush C library buffers

    if (std::fflush(file_) != 0) {

        failed_ = true;

        throw std::runtime_error(
            "WAL flush failed"
        );
    }

    // Request operating system synchronization

#ifdef _WIN32

    if (_commit(_fileno(file_)) != 0) {

#else

    if (::fsync(fileno(file_)) != 0) {

#endif

        failed_ = true;

        throw std::runtime_error(
            "WAL durable synchronization failed"
        );
    }
}

// Append an operation

LSN WALManager::append(
    LogType type,
    std::uint64_t key,
    const std::string& value
) {

    ensureUsable();

    if (nextLSN_ ==
        std::numeric_limits<LSN>::max()) {

        throw std::overflow_error(
            "WAL sequence number exhausted"
        );
    }

    LogRecord record{
        nextLSN_,
        type,
        key,
        value
    };

    auto data =
        LogRecordSerializer::serialize(record);

    if (std::fseek(file_, 0, SEEK_END) != 0) {

        failed_ = true;

        throw std::runtime_error(
            "Unable to seek WAL file"
        );
    }

    auto written = std::fwrite(
        data.data(),
        1,
        data.size(),
        file_
    );

    if (written != data.size()) {

        failed_ = true;

        throw std::runtime_error(
            "Incomplete WAL write"
        );
    }

    // Synchronize before acknowledging append

    sync();

    LSN assignedLSN = nextLSN_;

    ++nextLSN_;

    ++recordCount_;

    return assignedLSN;
}

// Append PUT operation

LSN WALManager::appendPut(
    std::uint64_t key,
    const std::string& value
) {

    return append(
        LogType::PUT,
        key,
        value
    );
}

// Append DELETE operation

LSN WALManager::appendDelete(
    std::uint64_t key
) {

    return append(
        LogType::DELETE,
        key,
        ""
    );
}

// Remove an incomplete final record

void WALManager::truncateTail(
    std::uintmax_t validSize
) {

    ensureUsable();

    if (std::fflush(file_) != 0) {

        failed_ = true;

        throw std::runtime_error(
            "WAL flush before truncation failed"
        );
    }

#ifdef _WIN32

    if (_chsize_s(
            _fileno(file_),
            validSize
        ) != 0) {

#else

    if (::ftruncate(
            fileno(file_),
            static_cast<off_t>(validSize)
        ) != 0) {

#endif

        failed_ = true;

        throw std::runtime_error(
            "Unable to truncate WAL tail"
        );
    }

    std::clearerr(file_);

    if (std::fseek(file_, 0, SEEK_END) != 0) {

        failed_ = true;

        throw std::runtime_error(
            "Unable to reposition WAL file"
        );
    }

    sync();

    recoveredTail_ = true;
}

// Scan and validate WAL records

std::vector<LogRecord> WALManager::scan(
    bool repairTail
) {

    ensureUsable();

    std::vector<LogRecord> records;

    std::uintmax_t validSize = 0;

    LSN previousLSN = 0;

    if (std::fseek(file_, 0, SEEK_SET) != 0) {

        failed_ = true;

        throw std::runtime_error(
            "Unable to read WAL file"
        );
    }

    auto handleIncompleteTail = [&]() {

        if (!repairTail) {

            throw std::runtime_error(
                "Incomplete WAL tail"
            );
        }

        truncateTail(validSize);
    };

    while (true) {

        // Read fixed-size header

        std::vector<std::uint8_t> data(
            LogRecordSerializer::HEADER_SIZE
        );

        auto bytesRead = std::fread(
            data.data(),
            1,
            data.size(),
            file_
        );

        if (std::ferror(file_)) {

            failed_ = true;

            throw std::runtime_error(
                "WAL header read failed"
            );
        }

        // Normal end of file

        if (bytesRead == 0) {

            break;
        }

        // Interrupted header write

        if (bytesRead != data.size()) {

            handleIncompleteTail();

            break;
        }

        // Validate header and obtain record size

        auto totalSize =
            LogRecordSerializer::getRecordSize(data);

        auto headerSize = data.size();

        data.resize(totalSize);

        auto remaining = totalSize - headerSize;

        bytesRead = std::fread(
            data.data() + headerSize,
            1,
            remaining,
            file_
        );

        if (std::ferror(file_)) {

            failed_ = true;

            throw std::runtime_error(
                "WAL payload read failed"
            );
        }

        // Interrupted payload or checksum write

        if (bytesRead != remaining) {

            handleIncompleteTail();

            break;
        }

        // Validate checksum and decode record

        auto record =
            LogRecordSerializer::deserialize(data);

        // Verify sequence numbers

        if (previousLSN ==
                std::numeric_limits<LSN>::max() ||
            record.lsn != previousLSN + 1) {

            throw std::runtime_error(
                "Invalid WAL sequence ordering"
            );
        }

        previousLSN = record.lsn;

        records.push_back(record);

        validSize += totalSize;
    }

    std::clearerr(file_);

    if (std::fseek(file_, 0, SEEK_END) != 0) {

        failed_ = true;

        throw std::runtime_error(
            "Unable to reposition WAL file"
        );
    }

    return records;
}

// Retrieve all valid records

std::vector<LogRecord> WALManager::readAll() {

    return scan(false);
}

// Return next sequence number

LSN WALManager::getNextLSN() const {

    return nextLSN_;
}

// Return total record count

std::size_t WALManager::getRecordCount() const {

    return recordCount_;
}

// Return WAL file size

std::uintmax_t WALManager::getFileSize() const {

    return std::filesystem::file_size(filePath_);
}

// Check whether startup repaired a partial tail

bool WALManager::hasRecoveredTail() const {

    return recoveredTail_;
}

}