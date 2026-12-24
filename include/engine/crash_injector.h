#pragma once

#include <cstdlib>

namespace minidb {

enum class CrashPoint {

    NONE,

    BEFORE_WAL_APPEND,

    AFTER_WAL_SYNC,

    AFTER_DATA_WRITE,

    BEFORE_WAL_RESET,

    AFTER_WAL_RESET
};

class CrashInjector {
public:

    static constexpr int CRASH_EXIT_CODE = 86;

    static void enable(CrashPoint point) {

        activePoint_ = point;
    }

    static void disable() {

        activePoint_ = CrashPoint::NONE;
    }

    static void check(CrashPoint point) {

        if (activePoint_ != CrashPoint::NONE &&
            activePoint_ == point) {

            std::_Exit(CRASH_EXIT_CODE);
        }
    }

private:

    inline static thread_local CrashPoint activePoint_ =
    CrashPoint::NONE;
};

}