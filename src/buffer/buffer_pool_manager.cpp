#include "buffer/buffer_pool_manager.h"

#include <stdexcept>

namespace minidb {

// Initialize buffer pool

BufferPoolManager::BufferPoolManager(
    std::size_t poolSize,
    DiskManager& disk
)
    : poolSize_(poolSize),
      disk_(disk),
      frames_(poolSize),
      replacer_(poolSize) {

    pageTable_.reserve(poolSize_);

    freeFrames_.reserve(poolSize_);

    for (std::size_t i = poolSize_;
         i > 0; --i) {

        freeFrames_.push_back(i - 1);
    }
}

// Flush a modified frame to disk

void BufferPoolManager::flushFrame(
    FrameId frameId
) {

    Frame& frame = frames_[frameId];

    if (!frame.occupied || !frame.dirty) {

        return;
    }

    disk_.writePage(
        frame.pageId,
        frame.data
    );

    disk_.flush();

    frame.dirty = false;

    ++stats_.diskWrites;
}

// Acquire a free or evictable frame

FrameId BufferPoolManager::acquireFrame() {

    if (!freeFrames_.empty()) {

        FrameId frameId = freeFrames_.back();

        freeFrames_.pop_back();

        return frameId;
    }

    auto victim = replacer_.victim();

    if (!victim.has_value()) {

        throw std::runtime_error(
            "Buffer pool full: all frames are pinned"
        );
    }

    FrameId frameId = victim.value();

    Frame& frame = frames_[frameId];

    bool wasDirty = frame.dirty;

    // Save modified pages before eviction

    try {

        flushFrame(frameId);

    } catch (...) {

        replacer_.unpin(frameId);

        throw;
    }

    if (wasDirty) {

        ++stats_.dirtyEvictions;
    }

    pageTable_.erase(frame.pageId);

    frame = Frame{};

    ++stats_.evictions;

    return frameId;
}

// Pin and retrieve a page

PageData BufferPoolManager::pinPage(
    PageId pageId
) {

    if (pageId >= disk_.getPageCount()) {

        throw std::out_of_range(
            "Invalid page ID"
        );
    }

    auto it = pageTable_.find(pageId);

    // CACHE HIT

    if (it != pageTable_.end()) {

        FrameId frameId = it->second;

        Frame& frame = frames_[frameId];

        replacer_.pin(frameId);

        ++frame.pinCount;

        ++stats_.hits;

        return frame.data;
    }

    // CACHE MISS

    ++stats_.misses;

    if (freeFrames_.empty() &&
        replacer_.size() == 0) {

        throw std::runtime_error(
            "Buffer pool full: all frames are pinned"
        );
    }

    PageData data = disk_.readPage(pageId);

    ++stats_.diskReads;

    FrameId frameId = acquireFrame();

    Frame& frame = frames_[frameId];

    frame.pageId = pageId;

    frame.data = data;

    frame.occupied = true;

    frame.dirty = false;

    frame.pinCount = 1;

    try {

        pageTable_.emplace(pageId, frameId);

    } catch (...) {

        frame = Frame{};

        freeFrames_.push_back(frameId);

        throw;
    }

    return frame.data;
}

// Release a pinned page

bool BufferPoolManager::unpinPage(
    PageId pageId
) {

    auto it = pageTable_.find(pageId);

    if (it == pageTable_.end()) {

        return false;
    }

    FrameId frameId = it->second;

    Frame& frame = frames_[frameId];

    if (frame.pinCount == 0) {

        return false;
    }

    // Make the frame evictable only when
    // the final pin is released

    if (frame.pinCount == 1) {

        replacer_.unpin(frameId);
    }

    --frame.pinCount;

    return true;
}

// Retrieve a copy without keeping the page pinned

PageData BufferPoolManager::fetchPage(
    PageId pageId
) {

    PageData data = pinPage(pageId);

    unpinPage(pageId);

    return data;
}

// Modify a pinned page

void BufferPoolManager::writePage(
    PageId pageId,
    const PageData& data
) {

    auto it = pageTable_.find(pageId);

    if (it == pageTable_.end()) {

        throw std::runtime_error(
            "Page is not cached"
        );
    }

    Frame& frame = frames_[it->second];

    if (frame.pinCount == 0) {

        throw std::runtime_error(
            "Page must be pinned before writing"
        );
    }

    frame.data = data;

    frame.dirty = true;
}

// Flush one cached page

bool BufferPoolManager::flushPage(
    PageId pageId
) {

    auto it = pageTable_.find(pageId);

    if (it == pageTable_.end()) {

        return false;
    }

    flushFrame(it->second);

    return true;
}

// Flush all modified pages

void BufferPoolManager::flushAllPages() {

    for (FrameId i = 0;
         i < frames_.size(); ++i) {

        flushFrame(i);
    }
}

// Get current pin count

std::size_t BufferPoolManager::getPinCount(
    PageId pageId
) const {

    auto it = pageTable_.find(pageId);

    if (it == pageTable_.end()) {

        return 0;
    }

    return frames_[it->second].pinCount;
}

// Check dirty status

bool BufferPoolManager::isDirty(
    PageId pageId
) const {

    auto it = pageTable_.find(pageId);

    if (it == pageTable_.end()) {

        return false;
    }

    return frames_[it->second].dirty;
}

// Check whether a page is cached

bool BufferPoolManager::contains(
    PageId pageId
) const {

    return pageTable_.contains(pageId);
}

// Get total buffer pool capacity

std::size_t BufferPoolManager::getPoolSize() const {

    return poolSize_;
}

// Get number of cached pages

std::size_t
BufferPoolManager::getCachedPageCount() const {

    return pageTable_.size();
}

// Get statistics

BufferPoolStats BufferPoolManager::getStats() const {

    return stats_;
}

// Calculate cache hit ratio

double BufferPoolManager::getHitRatio() const {

    std::size_t total =
        stats_.hits + stats_.misses;

    if (total == 0) {

        return 0.0;
    }

    return static_cast<double>(stats_.hits)
           / static_cast<double>(total);
}

// Reset statistics

void BufferPoolManager::resetStats() {

    stats_ = BufferPoolStats{};
}

}