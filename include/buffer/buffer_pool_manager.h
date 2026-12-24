#pragma once

#include <cstddef>
#include <vector>
#include <unordered_map>

#include "storage/disk_manager.h"
#include "buffer/lru_replacer.h"

namespace minidb {

struct BufferPoolStats {

    std::size_t hits = 0;
    std::size_t misses = 0;
    std::size_t evictions = 0;
    std::size_t diskReads = 0;
    std::size_t diskWrites = 0;
    std::size_t dirtyEvictions = 0;
};

class BufferPoolManager {
public:

    BufferPoolManager(
        std::size_t poolSize,
        DiskManager& disk
    );

    BufferPoolManager(
        const BufferPoolManager&
    ) = delete;

    BufferPoolManager& operator=(
        const BufferPoolManager&
    ) = delete;

    PageData fetchPage(PageId pageId);

    PageData pinPage(PageId pageId);

    bool unpinPage(PageId pageId);

    void writePage(
        PageId pageId,
        const PageData& data
    );

    bool flushPage(PageId pageId);

    void flushAllPages();

    std::size_t getPinCount(PageId pageId) const;

    bool isDirty(PageId pageId) const;

    bool contains(PageId pageId) const;

    std::size_t getPoolSize() const;

    std::size_t getCachedPageCount() const;

    BufferPoolStats getStats() const;

    double getHitRatio() const;

    void resetStats();

private:

    struct Frame {

        PageId pageId = 0;

        PageData data{};

        bool occupied = false;

        bool dirty = false;

        std::size_t pinCount = 0;
    };

    std::size_t poolSize_;

    DiskManager& disk_;

    std::vector<Frame> frames_;

    std::unordered_map<PageId, FrameId> pageTable_;

    std::vector<FrameId> freeFrames_;

    LRUReplacer replacer_;

    BufferPoolStats stats_;

    FrameId acquireFrame();

    void flushFrame(FrameId frameId);
};

}