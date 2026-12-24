#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <memory>
#include <optional>
#include <utility>

#include "storage/disk_manager.h"

namespace minidb {

using Key = std::uint64_t;

struct BPlusTreeNode {

    bool isLeaf;

    std::vector<Key> keys;

    std::vector<PageId> values;

    std::vector<std::unique_ptr<BPlusTreeNode>> children;

    BPlusTreeNode* next = nullptr;

    explicit BPlusTreeNode(bool leaf);

    std::size_t getKeyCount() const;

    bool isFull(std::size_t maxKeys) const;
};

class BPlusTree {
public:
    explicit BPlusTree(std::size_t maxKeys = 3);

    bool empty() const;

    std::size_t size() const;

    std::size_t getHeight() const;

    void insert(Key key, PageId pageId);
    bool remove(Key key);
    std::optional<PageId> search(Key key) const;

    bool contains(Key key) const;

    std::vector<std::pair<Key, PageId>> rangeSearch(
        Key start,
        Key end
    ) const;

    void printTree() const;

private:

    struct SplitResult {
        Key promotedKey;
        std::unique_ptr<BPlusTreeNode> rightNode;
    };

    std::unique_ptr<BPlusTreeNode> root_;

    std::size_t maxKeys_;

    std::size_t size_ = 0;

    std::optional<SplitResult> insertRecursive(
        BPlusTreeNode* node,
        Key key,
        PageId pageId
    );

    SplitResult splitLeaf(BPlusTreeNode* node);

    SplitResult splitInternal(BPlusTreeNode* node);

    const BPlusTreeNode* findLeaf(Key key) const;
    bool removeRecursive(
    BPlusTreeNode* node,
    Key key
);

std::size_t minKeys(
    const BPlusTreeNode* node
) const;

Key firstKey(
    const BPlusTreeNode* node
) const;

void refreshKeys(BPlusTreeNode* node);

void rebalance(
    BPlusTreeNode* parent,
    std::size_t childIndex
);

void mergeNodes(
    BPlusTreeNode* left,
    BPlusTreeNode* right
);
    void printNode(
        const BPlusTreeNode* node,
        std::size_t level
    ) const;
};

}