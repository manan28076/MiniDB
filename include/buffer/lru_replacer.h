#pragma once

#include <cstddef>
#include <list>
#include <unordered_map>
#include <optional>

namespace minidb {

using FrameId = std::size_t;

class LRUReplacer {
public:

    explicit LRUReplacer(std::size_t capacity);

    std::optional<FrameId> victim();

    void pin(FrameId frameId);

    void unpin(FrameId frameId);

    std::size_t size() const;

    bool contains(FrameId frameId) const;

private:

    std::size_t capacity_;

    std::list<FrameId> lruList_;

    std::unordered_map<
        FrameId,
        std::list<FrameId>::iterator
    > frameMap_;

    void validateFrame(FrameId frameId) const;
};

}