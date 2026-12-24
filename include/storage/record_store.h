#pragma once
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <cstdint>

#include "storage/disk_manager.h"
#include "storage/record.h"
#include "index/bplus_tree.h"
#include "buffer/buffer_pool_manager.h"

namespace minidb {

class RecordStore {
public:

    explicit RecordStore(
        const std::string& filePath,
        std::size_t bufferPoolSize = 64
    );

    void put(
        std::uint64_t key,
        const std::string& value
    );

    std::optional<std::string> get(
        std::uint64_t key
    );

    bool remove(std::uint64_t key);

    std::vector<Record> list();

    std::vector<Record> range(
        std::uint64_t start,
        std::uint64_t end
    );

    PageId getPageCount() const;

    std::size_t getRecordCount() const;

    std::size_t getFreePageCount() const;

    std::size_t getIndexHeight() const;

    void printIndex() const;

    // Buffer pool operations

    void flush();
    void sync();
    BufferPoolStats getCacheStats() const;

    std::size_t getBufferPoolSize() const;

    std::size_t getCachedPageCount() const;

    double getCacheHitRatio() const;

    void resetCacheStats();

private:
mutable std::mutex cacheMutex_;
    DiskManager disk_;

    BufferPoolManager bufferPool_;

    BPlusTree index_;

    std::vector<PageId> freePages_;

    void rebuildIndex();

    bool isDeleted(
        const PageData& data
    ) const;

    void savePage(
        PageId pageId,
        const PageData& data
    );
    PageData fetchPageSafely(PageId pageId);
};

}