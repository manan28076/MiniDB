#include "storage/record_store.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <mutex>

namespace minidb {

void RecordStore::sync() {

    bufferPool_.flushAllPages();

    disk_.sync();
}

// Initialize storage, buffer pool and index

RecordStore::RecordStore(
    const std::string& filePath,
    std::size_t bufferPoolSize
)
    : disk_(filePath),
      bufferPool_(bufferPoolSize, disk_),
      index_(32) {

    rebuildIndex();
}

// Check whether a page is deleted

bool RecordStore::isDeleted(
    const PageData& data
) const {

    return std::all_of(
        data.begin(),
        data.end(),
        [](char byte) {
            return byte == 0;
        }
    );
}

// Rebuild the B+ Tree during startup

void RecordStore::rebuildIndex() {

    for (PageId pageId = 0;
         pageId < disk_.getPageCount();
         ++pageId) {

        // Bypass cache during startup scan

        PageData data = disk_.readPage(pageId);

        if (isDeleted(data)) {

            freePages_.push_back(pageId);

            continue;
        }

        Record record =
            RecordSerializer::deserialize(data);

        if (index_.contains(record.key)) {

            throw std::runtime_error(
                "Duplicate key found during recovery"
            );
        }

        index_.insert(
            record.key,
            pageId
        );
    }
}

// Save a page through the buffer pool

void RecordStore::savePage(
    PageId pageId,
    const PageData& data
) {

    bufferPool_.pinPage(pageId);

    try {

        bufferPool_.writePage(
            pageId,
            data
        );

        // Preserve immediate persistence
        // until WAL is implemented

        bufferPool_.flushPage(pageId);

    } catch (...) {

        bufferPool_.unpinPage(pageId);

        throw;
    }

    bufferPool_.unpinPage(pageId);
}

// Insert or update a record

void RecordStore::put(
    std::uint64_t key,
    const std::string& value
) {

    Record record{key, value};

    PageData data =
        RecordSerializer::serialize(record);

    auto existing = index_.search(key);

    // Update existing record

    if (existing.has_value()) {

        savePage(existing.value(), data);

        return;
    }

    // Insert new record

    PageId pageId;

    bool reusedPage = !freePages_.empty();

    if (reusedPage) {

        pageId = freePages_.back();

    } else {

        pageId = disk_.allocatePage();
    }

    savePage(pageId, data);

    index_.insert(key, pageId);

    if (reusedPage) {

        freePages_.pop_back();
    }
}

// Retrieve a record through the buffer pool

std::optional<std::string> RecordStore::get(
    std::uint64_t key
) {

    auto pageId = index_.search(key);

    if (!pageId.has_value()) {

        return std::nullopt;
    }

    PageData data =
        fetchPageSafely(pageId.value());

    Record record =
        RecordSerializer::deserialize(data);

    return record.value;
}

// Delete a record

bool RecordStore::remove(
    std::uint64_t key
) {

    auto pageId = index_.search(key);

    if (!pageId.has_value()) {

        return false;
    }

    // Zeroed page represents deleted record

    PageData emptyPage{};

    savePage(pageId.value(), emptyPage);

    index_.remove(key);

    freePages_.push_back(pageId.value());

    return true;
}

// Retrieve records within a key range

std::vector<Record> RecordStore::range(
    std::uint64_t start,
    std::uint64_t end
) {

    std::vector<Record> records;

    auto entries =
        index_.rangeSearch(start, end);

    records.reserve(entries.size());

    for (const auto& entry : entries) {

        PageData data =
            fetchPageSafely(entry.second);

        records.push_back(
            RecordSerializer::deserialize(data)
        );
    }

    return records;
}

// Retrieve all records in sorted order

std::vector<Record> RecordStore::list() {

    return range(
        0,
        std::numeric_limits<
            std::uint64_t
        >::max()
    );
}

// Database statistics

PageId RecordStore::getPageCount() const {

    return disk_.getPageCount();
}

std::size_t RecordStore::getRecordCount() const {

    return index_.size();
}

std::size_t RecordStore::getFreePageCount() const {

    return freePages_.size();
}

std::size_t RecordStore::getIndexHeight() const {

    return index_.getHeight();
}

void RecordStore::printIndex() const {

    index_.printTree();
}

// Flush all modified pages

void RecordStore::flush() {

    bufferPool_.flushAllPages();

    disk_.flush();
}

// Get cache statistics

BufferPoolStats
RecordStore::getCacheStats() const {

    std::lock_guard<std::mutex> lock(
        cacheMutex_
    );

    return bufferPool_.getStats();
}

// Get total buffer pool capacity

std::size_t
RecordStore::getBufferPoolSize() const {

    std::lock_guard<std::mutex> lock(
        cacheMutex_
    );

    return bufferPool_.getPoolSize();
}

// Get cached page count

std::size_t
RecordStore::getCachedPageCount() const {

    std::lock_guard<std::mutex> lock(
        cacheMutex_
    );

    return bufferPool_.getCachedPageCount();
}

// Get cache hit ratio

double
RecordStore::getCacheHitRatio() const {

    std::lock_guard<std::mutex> lock(
        cacheMutex_
    );

    return bufferPool_.getHitRatio();
}

// Reset cache statistics

void RecordStore::resetCacheStats() {

    std::lock_guard<std::mutex> lock(
        cacheMutex_
    );

    bufferPool_.resetStats();
}

// Thread-safe page fetch

PageData RecordStore::fetchPageSafely(
    PageId pageId
) {

    std::lock_guard<std::mutex> lock(
        cacheMutex_
    );

    return bufferPool_.fetchPage(pageId);
}

} // namespace minidb