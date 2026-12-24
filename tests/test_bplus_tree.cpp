#include <iostream>
#include <map>
#include <utility>
#include <stdexcept>
#include <vector>
#include <algorithm>
#include <random>
#include <numeric>
#include <limits>

#include "index/bplus_tree.h"

void require(bool condition, const char* message) {

    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {

    try {

        // Test 1: Node structure

        minidb::BPlusTreeNode leaf(true);

        require(leaf.isLeaf, "Leaf creation failed");
        require(leaf.getKeyCount() == 0,
                "New node must be empty");

        leaf.keys = {10, 20, 30};
        leaf.values = {0, 1, 2};

        require(leaf.getKeyCount() == 3,
                "Incorrect key count");

        require(leaf.isFull(3),
                "Capacity check failed");

        require(!leaf.isFull(4),
                "Capacity check failed");

        minidb::BPlusTreeNode internal(false);

        require(!internal.isLeaf,
                "Internal node creation failed");

        std::cout << "[PASS] Node structure\n";

        // Test 2: Empty tree

        minidb::BPlusTree tree(3);

        require(tree.empty(), "Tree must be empty");
        require(tree.size() == 0, "Incorrect size");
        require(tree.getHeight() == 0,
                "Incorrect height");

        require(!tree.search(10).has_value(),
                "Empty tree search failed");

        require(tree.rangeSearch(0, 100).empty(),
                "Empty range search failed");

        std::cout << "[PASS] Empty tree\n";

        // Test 3: Invalid capacity

        bool rejected = false;

        try {
            minidb::BPlusTree invalidTree(2);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }

        require(rejected, "Invalid capacity accepted");

        std::cout << "[PASS] Invalid capacity\n";

        // Test 4: Insertion and splitting

        tree.insert(10, 0);
        tree.insert(20, 1);
        tree.insert(30, 2);

        require(tree.getHeight() == 1,
                "Initial height incorrect");

        tree.insert(40, 3);

        require(tree.getHeight() == 2,
                "Root splitting failed");

        for (std::uint64_t i = 5; i <= 10; ++i) {
            tree.insert(i * 10, i - 1);
        }

        require(tree.size() == 10,
                "Incorrect tree size");

        require(tree.getHeight() == 3,
                "Internal splitting failed");

        std::cout << "[PASS] Insertion and splitting\n";

        // Test 5: Search every inserted key

        for (std::uint64_t i = 1; i <= 10; ++i) {

            auto result = tree.search(i * 10);

            require(result.has_value(),
                    "Existing key not found");

            require(result.value() == i - 1,
                    "Incorrect page ID");
        }

        std::cout << "[PASS] Search all existing keys\n";

        // Test 6: Missing keys

        require(!tree.search(5).has_value(),
                "Unexpected key found");

        require(!tree.search(55).has_value(),
                "Unexpected key found");

        require(!tree.search(999).has_value(),
                "Unexpected key found");

        std::cout << "[PASS] Missing key search\n";

        // Test 7: Duplicate key update

        tree.insert(50, 999);

        require(tree.size() == 10,
                "Duplicate increased size");

        require(tree.search(50).value() == 999,
                "Duplicate update failed");

        std::cout << "[PASS] Duplicate key update\n";

        // Test 8: Contains

        require(tree.contains(30),
                "Contains failed");

        require(!tree.contains(35),
                "Contains returned incorrect result");

        std::cout << "[PASS] Contains operation\n";

        // Test 9: Range search

        auto range = tree.rangeSearch(30, 70);

        require(range.size() == 5,
                "Incorrect range size");

        std::vector<minidb::Key> expected = {
            30, 40, 50, 60, 70
        };

        for (std::size_t i = 0;
             i < expected.size(); ++i) {

            require(range[i].first == expected[i],
                    "Incorrect range key");

            auto expectedPage =
                expected[i] == 50
                    ? 999
                    : expected[i] / 10 - 1;

            require(range[i].second == expectedPage,
                    "Incorrect range page ID");
        }

        std::cout << "[PASS] Range search\n";

        // Test 10: Range edge cases

        require(tree.rangeSearch(35, 65).size() == 3,
                "Non-existing boundary failed");

        require(tree.rangeSearch(50, 50).size() == 1,
                "Single key range failed");

        require(tree.rangeSearch(100, 10).empty(),
                "Invalid range failed");

        require(tree.rangeSearch(200, 300).empty(),
                "Empty range failed");

        require(tree.rangeSearch(0, 1000).size() == 10,
                "Full range failed");

        std::cout << "[PASS] Range edge cases\n";

        // Test 11: Maximum and minimum keys

        minidb::BPlusTree boundaryTree(3);

        auto maxKey =
            std::numeric_limits<minidb::Key>::max();

        boundaryTree.insert(0, 10);
        boundaryTree.insert(maxKey, 20);

        require(boundaryTree.search(0).value() == 10,
                "Minimum key failed");

        require(boundaryTree.search(maxKey).value() == 20,
                "Maximum key failed");

        require(
            boundaryTree.rangeSearch(0, maxKey).size() == 2,
            "Boundary range failed"
        );

        std::cout << "[PASS] Key boundaries\n";

        // Test 12: Randomized insertion

        minidb::BPlusTree largeTree(32);

        std::vector<std::uint64_t> keys(10000);

        std::iota(keys.begin(), keys.end(), 0);

        std::mt19937 generator(42);

        std::shuffle(
            keys.begin(),
            keys.end(),
            generator
        );

        for (auto key : keys) {
            largeTree.insert(key, key * 2);
        }

        require(largeTree.size() == 10000,
                "Large insertion failed");

        std::cout << "[PASS] 10,000 random insertions\n";

        // Test 13: Verify all inserted keys

        for (std::uint64_t i = 0; i < 10000; ++i) {

            auto result = largeTree.search(i);

            require(result.has_value(),
                    "Large tree key missing");

            require(result.value() == i * 2,
                    "Large tree page ID incorrect");
        }

        std::cout << "[PASS] 10,000 search operations\n";

        // Test 14: Large range search

        auto largeRange =
            largeTree.rangeSearch(1000, 2000);

        require(largeRange.size() == 1001,
                "Large range size incorrect");

        for (std::size_t i = 0;
             i < largeRange.size(); ++i) {

            require(
                largeRange[i].first == 1000 + i,
                "Large range ordering incorrect"
            );

            require(
                largeRange[i].second == (1000 + i) * 2,
                "Large range page ID incorrect"
            );
        }

        std::cout << "[PASS] Large range search\n";
        // Test 15: Basic deletion

minidb::BPlusTree deleteTree(3);

deleteTree.insert(10, 100);
deleteTree.insert(20, 200);
deleteTree.insert(30, 300);

require(
    deleteTree.remove(20),
    "Deletion failed"
);

require(
    !deleteTree.contains(20),
    "Deleted key still exists"
);

require(
    deleteTree.size() == 2,
    "Incorrect size after deletion"
);

require(
    deleteTree.search(10).value() == 100,
    "Existing key corrupted"
);

require(
    deleteTree.search(30).value() == 300,
    "Existing key corrupted"
);

std::cout << "[PASS] Basic deletion\n";

// Test 16: Missing key deletion

require(
    !deleteTree.remove(999),
    "Missing key deletion failed"
);

require(
    deleteTree.size() == 2,
    "Missing deletion changed size"
);

std::cout << "[PASS] Missing key deletion\n";

// Test 17: Node merging and root shrinking

minidb::BPlusTree mergeTree(3);

for (std::uint64_t i = 1; i <= 4; ++i) {
    mergeTree.insert(i * 10, i);
}

require(
    mergeTree.getHeight() == 2,
    "Initial tree height incorrect"
);

require(
    mergeTree.remove(10),
    "Merge deletion failed"
);

require(
    mergeTree.getHeight() == 1,
    "Root shrinking failed"
);

require(
    mergeTree.rangeSearch(0, 100).size() == 3,
    "Range search after merge failed"
);

std::cout << "[PASS] Node merging and root shrinking\n";

// Test 18: Borrow from right sibling

minidb::BPlusTree rightBorrowTree(3);

for (std::uint64_t i = 1; i <= 5; ++i) {
    rightBorrowTree.insert(i * 10, i);
}

require(
    rightBorrowTree.remove(10),
    "Right borrowing deletion failed"
);

require(
    rightBorrowTree.getHeight() == 2,
    "Unexpected root shrinking"
);

for (std::uint64_t i = 2; i <= 5; ++i) {

    require(
        rightBorrowTree.search(i * 10).value() == i,
        "Right borrowing corrupted a key"
    );
}

std::cout << "[PASS] Borrow from right sibling\n";

// Test 19: Borrow from left sibling

minidb::BPlusTree leftBorrowTree(3);

for (auto key : {10, 20, 30, 40, 5}) {
    leftBorrowTree.insert(key, key);
}

require(
    leftBorrowTree.remove(40),
    "Left borrowing deletion failed"
);

require(
    leftBorrowTree.getHeight() == 2,
    "Unexpected root shrinking"
);

for (auto key : {5, 10, 20, 30}) {

    require(
        leftBorrowTree.search(key).value() ==
            static_cast<minidb::PageId>(key),
        "Left borrowing corrupted a key"
    );
}

std::cout << "[PASS] Borrow from left sibling\n";

// Test 20: Delete every key

minidb::BPlusTree emptyTree(3);

for (std::uint64_t i = 0; i < 1000; ++i) {
    emptyTree.insert(i, i * 2);
}

for (std::uint64_t i = 0; i < 1000; ++i) {

    require(
        emptyTree.remove(i),
        "Sequential deletion failed"
    );

    require(
        !emptyTree.contains(i),
        "Deleted key still exists"
    );
}

require(emptyTree.empty(), "Tree is not empty");

require(emptyTree.size() == 0, "Size is not zero");

require(
    emptyTree.getHeight() == 0,
    "Empty tree height incorrect"
);

require(
    !emptyTree.remove(0),
    "Empty tree deletion failed"
);

std::cout << "[PASS] Delete all 1,000 keys\n";

// Test 21: Reinsert after complete deletion

emptyTree.insert(500, 999);

require(
    emptyTree.search(500).value() == 999,
    "Reinsertion failed"
);

require(
    emptyTree.getHeight() == 1,
    "Reinsertion height incorrect"
);

std::cout << "[PASS] Reinsertion after deletion\n";

// Test 22: Randomized mixed operations
// Compare against std::map as a reference

for (std::size_t capacity : {3, 4, 5, 16, 32}) {

    minidb::BPlusTree mixedTree(capacity);

    std::map<minidb::Key, minidb::PageId> reference;

    std::mt19937 rng(42);

    for (std::uint64_t i = 0; i < 10000; ++i) {

        minidb::Key key = rng() % 1000;

        int operation = rng() % 3;

        if (operation == 0) {

            mixedTree.insert(key, i);
            reference[key] = i;

        } else if (operation == 1) {

            bool actual = mixedTree.remove(key);

            bool expected =
                reference.erase(key) > 0;

            require(
                actual == expected,
                "Random deletion mismatch"
            );

        } else {

            auto actual = mixedTree.search(key);

            auto expected = reference.find(key);

            require(
                actual.has_value() ==
                    (expected != reference.end()),
                "Random search mismatch"
            );

            if (actual.has_value()) {

                require(
                    actual.value() == expected->second,
                    "Random value mismatch"
                );
            }
        }

        require(
            mixedTree.size() == reference.size(),
            "Random tree size mismatch"
        );

        // Validate complete leaf chain periodically

        if (i % 100 == 0 || i == 9999) {

            auto actual =
                mixedTree.rangeSearch(0, 1000);

            require(
                actual.size() == reference.size(),
                "Random range size mismatch"
            );

            std::size_t index = 0;

            for (const auto& [k, v] : reference) {

                require(
                    actual[index].first == k &&
                    actual[index].second == v,
                    "Random range mismatch"
                );

                ++index;
            }
        }
    }

    std::cout << "[PASS] 10,000 mixed operations"
              << " | Capacity: "
              << capacity << '\n';
}

std::cout << "[PASS] All deletion stress tests\n";
        std::cout << "\nTree structure:\n";

        tree.printTree();

        std::cout << "\nRange search [30, 70]:\n";

        for (const auto& [key, pageId] : range) {

            std::cout << "Key: " << key
                      << " | Page ID: "
                      << pageId << '\n';
        }

        std::cout << "\nAll B+ Tree tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr << "[FAIL] "
                  << e.what() << '\n';

        return 1;
    }
}