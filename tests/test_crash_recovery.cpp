#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <string>
#include <cstdlib>
#include <map>
#include <chrono>

#ifndef _WIN32
#include <sys/wait.h>
#endif

#include "engine/database_engine.h"
#include "engine/crash_injector.h"

using namespace minidb;

void require(
    bool condition,
    const char* message
) {

    if (!condition) {

        throw std::runtime_error(message);
    }
}

// Convert database contents into reference map

std::map<std::uint64_t, std::string>
snapshot(DatabaseEngine& db) {

    std::map<std::uint64_t, std::string> result;

    for (const auto& record : db.list()) {

        result[record.key] = record.value;
    }

    return result;
}

// Convert string to crash point

CrashPoint parseCrashPoint(
    const std::string& point
) {

    if (point == "before_wal") {

        return CrashPoint::BEFORE_WAL_APPEND;
    }

    if (point == "after_wal") {

        return CrashPoint::AFTER_WAL_SYNC;
    }

    if (point == "after_data") {

        return CrashPoint::AFTER_DATA_WRITE;
    }

    if (point == "before_reset") {

        return CrashPoint::BEFORE_WAL_RESET;
    }

    if (point == "after_reset") {

        return CrashPoint::AFTER_WAL_RESET;
    }

    throw std::invalid_argument(
        "Unknown crash point"
    );
}

// Child process implementation

int runChild(
    const std::string& dbPath,
    const std::string& operation,
    const std::string& point
) {

    DatabaseEngine db(dbPath, 4);

    CrashInjector::enable(
        parseCrashPoint(point)
    );

    if (operation == "insert") {

        db.put(200, "New Record");

    } else if (operation == "update") {

        db.put(100, "Updated Value");

    } else if (operation == "delete") {

        db.remove(100);

    } else if (operation == "checkpoint") {

        db.checkpoint();

    } else {

        throw std::invalid_argument(
            "Unknown child operation"
        );
    }

    // Reaching here means crash injection failed

    CrashInjector::disable();

    return 2;
}

// Launch a child process and verify crash exit

void runCrash(
    const std::string& executable,
    const std::string& dbPath,
    const std::string& operation,
    const std::string& point
) {

    std::string command =
        "\"" + executable + "\"" +
        " --child \"" + dbPath + "\" " +
        operation + " " + point;

#ifdef _WIN32

    // Required quoting for Windows cmd.exe

    command = "\"" + command + "\"";

#endif

    int status = std::system(command.c_str());

#ifdef _WIN32

    require(
        status == CrashInjector::CRASH_EXIT_CODE,
        "Child did not terminate at expected crash point"
    );

#else

    require(
        status != -1 &&
        WIFEXITED(status) &&
        WEXITSTATUS(status) ==
            CrashInjector::CRASH_EXIT_CODE,
        "Child did not terminate at expected crash point"
    );

#endif
}

// Create an isolated baseline database

void prepareDatabase(
    const std::string& dbPath
) {

    std::filesystem::remove(dbPath);

    std::filesystem::remove(dbPath + ".wal");

    DatabaseEngine db(dbPath, 4);

    db.put(100, "Original Value");

    db.put(101, "Permanent Record");

    db.checkpoint();
}

// Verify baseline records

void verifyBaseline(DatabaseEngine& db) {

    require(
        db.get(100).value() == "Original Value",
        "Original record changed"
    );

    require(
        db.get(101).value() == "Permanent Record",
        "Permanent record lost"
    );
}

// Parent test implementation

int runTests(const std::string& executable) {

    auto uniqueId =
        std::chrono::steady_clock::now()
            .time_since_epoch().count();

    auto testDirectory =
        std::filesystem::current_path() /
        ("minidb_crash_test_" +
         std::to_string(uniqueId));

    std::filesystem::create_directory(
        testDirectory
    );

    const std::string dbPath =
        (testDirectory / "crash.db").string();

    // Test 1: Crash before WAL append

    prepareDatabase(dbPath);

    runCrash(
        executable,
        dbPath,
        "insert",
        "before_wal"
    );

    {

        DatabaseEngine db(dbPath, 4);

        verifyBaseline(db);

        require(
            !db.get(200).has_value(),
            "Unlogged operation recovered"
        );

        require(
            db.getRecoveryStats()
                .recordsProcessed == 0,
            "Unexpected WAL operation"
        );

        std::cout
            << "[PASS] Crash before WAL append\n";
    }

    // Test 2: Crash after durable WAL append

    prepareDatabase(dbPath);

    runCrash(
        executable,
        dbPath,
        "insert",
        "after_wal"
    );

    {

        DatabaseEngine db(dbPath, 4);

        verifyBaseline(db);

        require(
            db.get(200).value() == "New Record",
            "Logged insert not recovered"
        );

        require(
            db.getRecoveryStats()
                .recordsProcessed == 1,
            "Incorrect recovery count"
        );

        std::cout
            << "[PASS] Insert recovery after WAL sync\n";
    }

    // Test 3: Crash after database write

    prepareDatabase(dbPath);

    runCrash(
        executable,
        dbPath,
        "insert",
        "after_data"
    );

    {

        DatabaseEngine db(dbPath, 4);

        verifyBaseline(db);

        require(
            db.get(200).value() == "New Record",
            "Inserted record lost"
        );

        require(
            db.getRecordCount() == 3,
            "Duplicate record after recovery"
        );

        std::cout
            << "[PASS] Crash after database write\n";
    }

    // Test 4: Update recovery

    prepareDatabase(dbPath);

    runCrash(
        executable,
        dbPath,
        "update",
        "after_wal"
    );

    {

        DatabaseEngine db(dbPath, 4);

        require(
            db.get(100).value() == "Updated Value",
            "Logged update not recovered"
        );

        require(
            db.getRecordCount() == 2,
            "Update created duplicate record"
        );

        std::cout
            << "[PASS] Update recovery after WAL sync\n";
    }

    // Test 5: DELETE recovery

    prepareDatabase(dbPath);

    runCrash(
        executable,
        dbPath,
        "delete",
        "after_wal"
    );

    {

        DatabaseEngine db(dbPath, 4);

        require(
            !db.get(100).has_value(),
            "Logged DELETE not recovered"
        );

        require(
            db.get(101).value() == "Permanent Record",
            "Unrelated record lost"
        );

        std::cout
            << "[PASS] DELETE recovery after WAL sync\n";
    }

    // Test 6: DELETE already applied

    prepareDatabase(dbPath);

    runCrash(
        executable,
        dbPath,
        "delete",
        "after_data"
    );

    {

        DatabaseEngine db(dbPath, 4);

        require(
            !db.get(100).has_value(),
            "Deleted record reappeared"
        );

        require(
            db.getRecordCount() == 1,
            "Incorrect record count"
        );

        std::cout
            << "[PASS] Crash after DELETE applied\n";
    }

    // Test 7: Crash before checkpoint truncation

    prepareDatabase(dbPath);

    {

        DatabaseEngine db(dbPath, 4);

        db.put(200, "Checkpoint Record");
    }

    runCrash(
        executable,
        dbPath,
        "checkpoint",
        "before_reset"
    );

    {

        DatabaseEngine db(dbPath, 4);

        verifyBaseline(db);

        require(
            db.get(200).value() == "Checkpoint Record",
            "Checkpoint record lost"
        );

        require(
            db.getWALStats().recordCount == 1,
            "WAL removed before checkpoint reset"
        );

        std::cout
            << "[PASS] Crash before WAL truncation\n";
    }

    // Test 8: Crash after checkpoint truncation

    prepareDatabase(dbPath);

    {

        DatabaseEngine db(dbPath, 4);

        db.put(200, "Checkpoint Record");
    }

    runCrash(
        executable,
        dbPath,
        "checkpoint",
        "after_reset"
    );

    {

        DatabaseEngine db(dbPath, 4);

        verifyBaseline(db);

        require(
            db.get(200).value() == "Checkpoint Record",
            "Checkpointed record lost"
        );

        require(
            db.getWALStats().fileSize == 0,
            "Checkpoint WAL not empty"
        );

        require(
            db.getRecoveryStats()
                .recordsProcessed == 0,
            "Unexpected recovery after checkpoint"
        );

        std::cout
            << "[PASS] Crash after WAL truncation\n";
    }

    // Test 9: Repeated crash and restart

    prepareDatabase(dbPath);

    for (int i = 0; i < 10; ++i) {

        runCrash(
            executable,
            dbPath,
            "update",
            "after_wal"
        );

        DatabaseEngine db(dbPath, 4);

        require(
            db.get(100).value() == "Updated Value",
            "Repeated recovery failed"
        );

        require(
            db.get(101).value() == "Permanent Record",
            "Unrelated record changed"
        );

        require(
            db.getRecordCount() == 2,
            "Duplicate record after repeated recovery"
        );

        require(
            db.getWALStats().recordCount ==
                static_cast<std::size_t>(i + 1),
            "Unexpected WAL record count"
        );
    }

    std::cout
        << "[PASS] Ten repeated crash-restart cycles\n";

    // Test 10: Mixed crash workload

    prepareDatabase(dbPath);

    std::map<std::uint64_t, std::string> expected{

        {100, "Original Value"},

        {101, "Permanent Record"}
    };

    for (int i = 0; i < 5; ++i) {

        runCrash(
            executable,
            dbPath,
            "insert",
            "after_wal"
        );

        expected[200] = "New Record";

        {

            DatabaseEngine db(dbPath, 4);

            require(
                snapshot(db) == expected,
                "Mixed workload insert mismatch"
            );
        }

        runCrash(
            executable,
            dbPath,
            "update",
            "after_data"
        );

        expected[100] = "Updated Value";

        {

            DatabaseEngine db(dbPath, 4);

            require(
                snapshot(db) == expected,
                "Mixed workload update mismatch"
            );

            db.checkpoint();
        }
    }

    runCrash(
        executable,
        dbPath,
        "delete",
        "after_wal"
    );

    expected.erase(100);

    {

        DatabaseEngine db(dbPath, 4);

        require(
            snapshot(db) == expected,
            "Final recovered database mismatch"
        );

        db.checkpoint();
    }

    std::cout
        << "[PASS] Mixed crash workload\n";

    // Test 11: Normal operations after recovery

    {

        DatabaseEngine db(dbPath, 4);

        db.put(300, "Recovery Complete");

        expected[300] = "Recovery Complete";

        require(
            snapshot(db) == expected,
            "Database unusable after recovery"
        );

        require(
            db.isHealthy(),
            "Database unhealthy after recovery"
        );

        db.checkpoint();
    }

    {

        DatabaseEngine db(dbPath, 4);

        require(
            snapshot(db) == expected,
            "Final persistence verification failed"
        );
    }

    std::cout
        << "[PASS] Normal operations after recovery\n";

    // Remove only the isolated test files

    std::filesystem::remove(dbPath);

    std::filesystem::remove(dbPath + ".wal");

    std::filesystem::remove(testDirectory);

    std::cout
        << "\nAll Crash Recovery tests passed!\n";

    std::cout
        << "Crash scenarios verified: 29\n";

    return 0;
}

int main(int argc, char* argv[]) {

    try {

        if (argc == 5 &&
            std::string(argv[1]) == "--child") {

            return runChild(
                argv[2],
                argv[3],
                argv[4]
            );
        }

        if (argc != 1) {

            throw std::invalid_argument(
                "Invalid test arguments"
            );
        }

        std::string executable =
            std::filesystem::absolute(
                argv[0]
            ).string();

        return runTests(executable);

    } catch (const std::exception& e) {

        std::cerr
            << "[FAIL] "
            << e.what() << '\n';

        return 1;
    }
}