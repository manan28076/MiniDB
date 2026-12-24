#include "buffer/lru_replacer.h"

#include <stdexcept>

namespace minidb {

LRUReplacer::LRUReplacer(std::size_t capacity)
    : capacity_(capacity) {

    if (capacity_ == 0) {

        throw std::invalid_argument(
            "LRU capacity must be greater than zero"
        );
    }
}

// Validate frame ID

void LRUReplacer::validateFrame(
    FrameId frameId
) const {

    if (frameId >= capacity_) {

        throw std::out_of_range(
            "Invalid frame ID"
        );
    }
}

// Select and remove the least recently used frame

std::optional<FrameId> LRUReplacer::victim() {

    if (lruList_.empty()) {

        return std::nullopt;
    }

    FrameId frameId = lruList_.back();

    lruList_.pop_back();

    frameMap_.erase(frameId);

    return frameId;
}

// Remove a pinned frame from eviction candidates

void LRUReplacer::pin(FrameId frameId) {

    validateFrame(frameId);

    auto it = frameMap_.find(frameId);

    if (it == frameMap_.end()) {

        return;
    }

    lruList_.erase(it->second);

    frameMap_.erase(it);
}

// Make a frame eligible for eviction

void LRUReplacer::unpin(FrameId frameId) {

    validateFrame(frameId);

    if (frameMap_.contains(frameId)) {

        return;
    }

    lruList_.push_front(frameId);

    try {

        frameMap_.emplace(
            frameId,
            lruList_.begin()
        );

    } catch (...) {

        lruList_.pop_front();

        throw;
    }
}

// Number of evictable frames

std::size_t LRUReplacer::size() const {

    return lruList_.size();
}

// Check whether a frame is eligible for eviction

bool LRUReplacer::contains(
    FrameId frameId
) const {

    validateFrame(frameId);

    return frameMap_.contains(frameId);
}

}