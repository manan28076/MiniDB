#include "index/bplus_tree.h"

#include <stdexcept>
#include <algorithm>
#include <iostream>
#include <utility>
#include <string>

namespace minidb {

BPlusTreeNode::BPlusTreeNode(bool leaf)
    : isLeaf(leaf) {}

std::size_t BPlusTreeNode::getKeyCount() const {
    return keys.size();
}

bool BPlusTreeNode::isFull(
    std::size_t maxKeys
) const {
    return keys.size() >= maxKeys;
}

BPlusTree::BPlusTree(std::size_t maxKeys)
    : maxKeys_(maxKeys) {

    if (maxKeys_ < 3) {
        throw std::invalid_argument(
            "B+ Tree requires at least 3 keys per node"
        );
    }

    root_ = std::make_unique<BPlusTreeNode>(true);
}

bool BPlusTree::empty() const {
    return size_ == 0;
}

std::size_t BPlusTree::size() const {
    return size_;
}

std::size_t BPlusTree::getHeight() const {

    if (empty()) {
        return 0;
    }

    std::size_t height = 0;

    const BPlusTreeNode* current = root_.get();

    while (current != nullptr) {

        ++height;

        if (current->isLeaf) {
            break;
        }

        current = current->children.front().get();
    }

    return height;
}

// Insert a key and its corresponding page ID

void BPlusTree::insert(Key key, PageId pageId) {

    auto result = insertRecursive(
        root_.get(),
        key,
        pageId
    );

    // Create a new root if the old root splits

    if (result.has_value()) {

        auto newRoot =
            std::make_unique<BPlusTreeNode>(false);

        newRoot->keys.push_back(
            result->promotedKey
        );

        newRoot->children.push_back(
            std::move(root_)
        );

        newRoot->children.push_back(
            std::move(result->rightNode)
        );

        root_ = std::move(newRoot);
    }
}

// Recursive insertion

std::optional<BPlusTree::SplitResult>
BPlusTree::insertRecursive(
    BPlusTreeNode* node,
    Key key,
    PageId pageId
) {

    if (node->isLeaf) {

        auto position = std::lower_bound(
            node->keys.begin(),
            node->keys.end(),
            key
        );

        std::size_t index =
            position - node->keys.begin();

        // Update existing key

        if (position != node->keys.end() &&
            *position == key) {

            node->values[index] = pageId;

            return std::nullopt;
        }

        // Insert new key

        node->keys.insert(position, key);

        node->values.insert(
            node->values.begin() + index,
            pageId
        );

        ++size_;

        // Split overflowing leaf

        if (node->keys.size() > maxKeys_) {
            return splitLeaf(node);
        }

        return std::nullopt;
    }

    // Find the appropriate child

    auto position = std::upper_bound(
        node->keys.begin(),
        node->keys.end(),
        key
    );

    std::size_t childIndex =
        position - node->keys.begin();

    auto result = insertRecursive(
        node->children[childIndex].get(),
        key,
        pageId
    );

    if (!result.has_value()) {
        return std::nullopt;
    }

    // Insert promoted key into parent

    node->keys.insert(
        node->keys.begin() + childIndex,
        result->promotedKey
    );

    node->children.insert(
        node->children.begin() + childIndex + 1,
        std::move(result->rightNode)
    );

    // Split overflowing internal node

    if (node->keys.size() > maxKeys_) {
        return splitInternal(node);
    }

    return std::nullopt;
}

// Split a leaf node

BPlusTree::SplitResult BPlusTree::splitLeaf(
    BPlusTreeNode* node
) {

    auto rightNode =
        std::make_unique<BPlusTreeNode>(true);

    std::size_t middle =
        node->keys.size() / 2;

    rightNode->keys.assign(
        node->keys.begin() + middle,
        node->keys.end()
    );

    rightNode->values.assign(
        node->values.begin() + middle,
        node->values.end()
    );

    node->keys.resize(middle);

    node->values.resize(middle);

    // Maintain linked leaf nodes

    rightNode->next = node->next;

    node->next = rightNode.get();

    Key promotedKey = rightNode->keys.front();

    return {
        promotedKey,
        std::move(rightNode)
    };
}

// Split an internal node

BPlusTree::SplitResult BPlusTree::splitInternal(
    BPlusTreeNode* node
) {

    auto rightNode =
        std::make_unique<BPlusTreeNode>(false);

    std::size_t middle =
        node->keys.size() / 2;

    Key promotedKey = node->keys[middle];

    rightNode->keys.assign(
        node->keys.begin() + middle + 1,
        node->keys.end()
    );

    for (std::size_t i = middle + 1;
         i < node->children.size(); ++i) {

        rightNode->children.push_back(
            std::move(node->children[i])
        );
    }

    node->keys.resize(middle);

    node->children.resize(middle + 1);

    return {
        promotedKey,
        std::move(rightNode)
    };
}

// Print the complete tree

void BPlusTree::printTree() const {

    if (empty()) {
        std::cout << "Tree is empty\n";
        return;
    }

    printNode(root_.get(), 0);
}

void BPlusTree::printNode(
    const BPlusTreeNode* node,
    std::size_t level
) const {

    std::cout << std::string(level * 4, ' ');

    std::cout << (
        node->isLeaf ? "Leaf: [" : "Internal: ["
    );

    for (std::size_t i = 0;
         i < node->keys.size(); ++i) {

        std::cout << node->keys[i];

        if (i + 1 < node->keys.size()) {
            std::cout << ", ";
        }
    }

    std::cout << "]\n";

    if (!node->isLeaf) {

        for (const auto& child : node->children) {

            printNode(
                child.get(),
                level + 1
            );
        }
    }
}
// Locate the leaf containing the requested key

const BPlusTreeNode* BPlusTree::findLeaf(
    Key key
) const {

    const BPlusTreeNode* current = root_.get();

    while (!current->isLeaf) {

        auto position = std::upper_bound(
            current->keys.begin(),
            current->keys.end(),
            key
        );

        std::size_t childIndex =
            position - current->keys.begin();

        current =
            current->children[childIndex].get();
    }

    return current;
}

// Search for a specific key

std::optional<PageId> BPlusTree::search(
    Key key
) const {

    if (empty()) {
        return std::nullopt;
    }

    const BPlusTreeNode* leaf = findLeaf(key);

    auto position = std::lower_bound(
        leaf->keys.begin(),
        leaf->keys.end(),
        key
    );

    if (position == leaf->keys.end() ||
        *position != key) {

        return std::nullopt;
    }

    std::size_t index =
        position - leaf->keys.begin();

    return leaf->values[index];
}

// Check whether a key exists

bool BPlusTree::contains(Key key) const {

    return search(key).has_value();
}

// Retrieve all records within an inclusive range

std::vector<std::pair<Key, PageId>>
BPlusTree::rangeSearch(
    Key start,
    Key end
) const {

    std::vector<std::pair<Key, PageId>> results;

    if (empty() || start > end) {
        return results;
    }

    const BPlusTreeNode* leaf = findLeaf(start);

    while (leaf != nullptr) {

        for (std::size_t i = 0;
             i < leaf->keys.size(); ++i) {

            Key key = leaf->keys[i];

            if (key > end) {
                return results;
            }

            if (key >= start) {

                results.emplace_back(
                    key,
                    leaf->values[i]
                );
            }
        }

        leaf = leaf->next;
    }

    return results;
}
// Minimum number of keys required in a non-root node

std::size_t BPlusTree::minKeys(
    const BPlusTreeNode* node
) const {

    if (node->isLeaf) {
        return (maxKeys_ + 1) / 2;
    }

    return maxKeys_ / 2;
}

// Find the smallest key in a subtree

Key BPlusTree::firstKey(
    const BPlusTreeNode* node
) const {

    while (!node->isLeaf) {
        node = node->children.front().get();
    }

    return node->keys.front();
}

// Update separator keys of an internal node

void BPlusTree::refreshKeys(
    BPlusTreeNode* node
) {

    if (node->isLeaf) {
        return;
    }

    node->keys.clear();

    for (std::size_t i = 1;
         i < node->children.size(); ++i) {

        node->keys.push_back(
            firstKey(node->children[i].get())
        );
    }
}

// Merge two adjacent nodes

void BPlusTree::mergeNodes(
    BPlusTreeNode* left,
    BPlusTreeNode* right
) {

    if (left->isLeaf) {

        left->keys.insert(
            left->keys.end(),
            right->keys.begin(),
            right->keys.end()
        );

        left->values.insert(
            left->values.end(),
            right->values.begin(),
            right->values.end()
        );

        left->next = right->next;

    } else {

        for (auto& child : right->children) {

            left->children.push_back(
                std::move(child)
            );
        }

        refreshKeys(left);
    }
}

// Restore minimum node occupancy

void BPlusTree::rebalance(
    BPlusTreeNode* parent,
    std::size_t childIndex
) {

    auto* child =
        parent->children[childIndex].get();

    if (child->keys.size() >= minKeys(child)) {
        return;
    }

    BPlusTreeNode* left = nullptr;
    BPlusTreeNode* right = nullptr;

    if (childIndex > 0) {

        left =
            parent->children[childIndex - 1].get();
    }

    if (childIndex + 1 < parent->children.size()) {

        right =
            parent->children[childIndex + 1].get();
    }

    // Borrow from left sibling

    if (left != nullptr &&
        left->keys.size() > minKeys(left)) {

        if (child->isLeaf) {

            child->keys.insert(
                child->keys.begin(),
                left->keys.back()
            );

            child->values.insert(
                child->values.begin(),
                left->values.back()
            );

            left->keys.pop_back();
            left->values.pop_back();

        } else {

            child->children.insert(
                child->children.begin(),
                std::move(left->children.back())
            );

            left->children.pop_back();

            refreshKeys(left);
            refreshKeys(child);
        }

        refreshKeys(parent);

        return;
    }

    // Borrow from right sibling

    if (right != nullptr &&
        right->keys.size() > minKeys(right)) {

        if (child->isLeaf) {

            child->keys.push_back(
                right->keys.front()
            );

            child->values.push_back(
                right->values.front()
            );

            right->keys.erase(
                right->keys.begin()
            );

            right->values.erase(
                right->values.begin()
            );

        } else {

            child->children.push_back(
                std::move(right->children.front())
            );

            right->children.erase(
                right->children.begin()
            );

            refreshKeys(right);
            refreshKeys(child);
        }

        refreshKeys(parent);

        return;
    }

    // Merge with left sibling

    if (left != nullptr) {

        mergeNodes(left, child);

        parent->children.erase(
            parent->children.begin() + childIndex
        );

    } else if (right != nullptr) {

        // Merge with right sibling

        mergeNodes(child, right);

        parent->children.erase(
            parent->children.begin()
                + childIndex + 1
        );
    }

    refreshKeys(parent);
}

// Recursively delete a key

bool BPlusTree::removeRecursive(
    BPlusTreeNode* node,
    Key key
) {

    if (node->isLeaf) {

        auto position = std::lower_bound(
            node->keys.begin(),
            node->keys.end(),
            key
        );

        if (position == node->keys.end() ||
            *position != key) {

            return false;
        }

        std::size_t index =
            position - node->keys.begin();

        node->keys.erase(position);

        node->values.erase(
            node->values.begin() + index
        );

        return true;
    }

    auto position = std::upper_bound(
        node->keys.begin(),
        node->keys.end(),
        key
    );

    std::size_t childIndex =
        position - node->keys.begin();

    bool removed = removeRecursive(
        node->children[childIndex].get(),
        key
    );

    if (!removed) {
        return false;
    }

    rebalance(node, childIndex);

    refreshKeys(node);

    return true;
}

// Public deletion operation

bool BPlusTree::remove(Key key) {

    if (empty()) {
        return false;
    }

    bool removed = removeRecursive(
        root_.get(),
        key
    );

    if (!removed) {
        return false;
    }

    --size_;

    // Shrink the tree when the root
    // has only one remaining child

    while (!root_->isLeaf &&
           root_->children.size() == 1) {

        auto newRoot =
            std::move(root_->children.front());

        root_ = std::move(newRoot);
    }

    return true;
}
}