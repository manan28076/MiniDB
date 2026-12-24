#include <iostream>
#include <stdexcept>

#include "buffer/lru_replacer.h"

void require(bool condition, const char* message) {

    if (!condition) {

        throw std::runtime_error(message);
    }
}

int main() {

    try {

        // Test 1: Empty replacer

        minidb::LRUReplacer replacer(5);

        require(
            replacer.size() == 0,
            "Replacer must be empty"
        );

        require(
            !replacer.victim().has_value(),
            "Empty replacer returned a victim"
        );

        std::cout << "[PASS] Empty replacer\n";

        // Test 2: Invalid capacity

        bool rejected = false;

        try {

            minidb::LRUReplacer invalid(0);

        } catch (const std::invalid_argument&) {

            rejected = true;
        }

        require(
            rejected,
            "Invalid capacity accepted"
        );

        std::cout << "[PASS] Invalid capacity\n";

        // Test 3: Unpin frames

        replacer.unpin(0);
        replacer.unpin(1);
        replacer.unpin(2);

        require(
            replacer.size() == 3,
            "Incorrect replacer size"
        );

        require(
            replacer.contains(1),
            "Frame not found"
        );

        std::cout << "[PASS] Unpin frames\n";

        // Test 4: LRU victim selection

        require(
            replacer.victim().value() == 0,
            "Incorrect LRU victim"
        );

        require(
            replacer.size() == 2,
            "Victim was not removed"
        );

        std::cout << "[PASS] LRU victim selection\n";

        // Test 5: Pin frame

        replacer.pin(1);

        require(
            !replacer.contains(1),
            "Pinned frame is still evictable"
        );

        require(
            replacer.size() == 1,
            "Pin operation failed"
        );

        std::cout << "[PASS] Pin frame\n";

        // Test 6: Duplicate unpin

        replacer.unpin(2);

        require(
            replacer.size() == 1,
            "Duplicate frame inserted"
        );

        std::cout << "[PASS] Duplicate unpin\n";

        // Test 7: Recently accessed frame

        minidb::LRUReplacer recent(4);

        recent.unpin(0);
        recent.unpin(1);
        recent.unpin(2);
        recent.unpin(3);

        recent.pin(0);
        recent.unpin(0);

        require(
            recent.victim().value() == 1,
            "Recently accessed frame ordering failed"
        );

        require(
            recent.victim().value() == 2,
            "LRU ordering failed"
        );

        require(
            recent.victim().value() == 3,
            "LRU ordering failed"
        );

        require(
            recent.victim().value() == 0,
            "Recently accessed frame evicted too early"
        );

        std::cout << "[PASS] Recent access ordering\n";

        // Test 8: All frames pinned

        minidb::LRUReplacer pinned(3);

        pinned.unpin(0);
        pinned.unpin(1);
        pinned.unpin(2);

        pinned.pin(0);
        pinned.pin(1);
        pinned.pin(2);

        require(
            pinned.size() == 0,
            "Pinned frames remain in replacer"
        );

        require(
            !pinned.victim().has_value(),
            "Pinned frame selected for eviction"
        );

        std::cout << "[PASS] All frames pinned\n";

        // Test 9: Invalid frame ID

        bool invalidFrameRejected = false;

        try {

            pinned.unpin(3);

        } catch (const std::out_of_range&) {

            invalidFrameRejected = true;
        }

        require(
            invalidFrameRejected,
            "Invalid frame accepted"
        );

        std::cout << "[PASS] Invalid frame ID\n";

        // Test 10: Reuse evicted frame

        minidb::LRUReplacer reuse(2);

        reuse.unpin(0);
        reuse.unpin(1);

        require(
            reuse.victim().value() == 0,
            "Initial eviction failed"
        );

        reuse.unpin(0);

        require(
            reuse.victim().value() == 1,
            "Frame reuse ordering failed"
        );

        require(
            reuse.victim().value() == 0,
            "Reused frame missing"
        );

        std::cout << "[PASS] Evicted frame reuse\n";

        // Test 11: Large-scale LRU operations

        minidb::LRUReplacer large(10000);

        for (std::size_t i = 0; i < 10000; ++i) {

            large.unpin(i);
        }

        require(
            large.size() == 10000,
            "Large replacer size incorrect"
        );

        for (std::size_t i = 0; i < 10000; ++i) {

            auto victim = large.victim();

            require(
                victim.has_value(),
                "Missing victim"
            );

            require(
                victim.value() == i,
                "Large-scale LRU ordering failed"
            );
        }

        require(
            large.size() == 0,
            "Replacer must be empty"
        );

        std::cout << "[PASS] 10,000 frame evictions\n";

        std::cout
            << "\nAll LRU replacer tests passed!\n";

        return 0;

    } catch (const std::exception& e) {

        std::cerr << "[FAIL] "
                  << e.what() << '\n';

        return 1;
    }
}