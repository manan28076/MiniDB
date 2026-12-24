#include <iostream>
#include <sstream>
#include <string>
#include <exception>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <iomanip>

#include "engine/database_engine.h"

bool readKey(
    std::istringstream& input,
    std::uint64_t& key
) {

    std::string token;

    if (!(input >> token)) {

        return false;
    }

    auto result = std::from_chars(
        token.data(),
        token.data() + token.size(),
        key
    );

    return result.ec == std::errc{} &&
           result.ptr == token.data() + token.size();
}

void printHelp() {

    std::cout << "\nAvailable commands:\n";
    std::cout << "PUT <key> <value>\n";
    std::cout << "GET <key>\n";
    std::cout << "DELETE <key>\n";
    std::cout << "LIST\n";
    std::cout << "RANGE <start> <end>\n";
    std::cout << "TREE\n";
    std::cout << "STATS\n";
    std::cout << "CACHE\n";
    std::cout << "FLUSH\n";
    std::cout << "RESETCACHE\n";
    std::cout << "HELP\n";
    std::cout << "WAL\n";
std::cout << "CHECKPOINT\n";
std::cout << "RECOVERY\n";
    std::cout << "EXIT\n\n";
}

void printCacheStats(
    const minidb::DatabaseEngine& store
) {

    auto stats = store.getCacheStats();

    std::cout << "\nBuffer Pool Statistics\n";
    std::cout << "----------------------\n";

    std::cout << "Buffer pool capacity: "
              << store.getBufferPoolSize()
              << " pages\n";

    std::cout << "Cached pages: "
              << store.getCachedPageCount()
              << '\n';

    std::cout << "Cache hits: "
              << stats.hits << '\n';

    std::cout << "Cache misses: "
              << stats.misses << '\n';

    std::cout << "Hit ratio: "
              << std::fixed
              << std::setprecision(2)
              << store.getCacheHitRatio() * 100
              << "%\n";

    std::cout << "Page evictions: "
              << stats.evictions << '\n';

    std::cout << "Disk reads: "
              << stats.diskReads << '\n';

    std::cout << "Disk writes: "
              << stats.diskWrites << '\n';

    std::cout << "Dirty evictions: "
              << stats.dirtyEvictions << "\n\n";
}
void printWALStats(
    const minidb::DatabaseEngine& store
) {

    auto stats = store.getWALStats();

    std::cout << "\nWAL Statistics\n";
    std::cout << "--------------\n";

    std::cout << "Log records: "
              << stats.recordCount << '\n';

    std::cout << "WAL size: "
              << stats.fileSize
              << " bytes\n";

    std::cout << "Next LSN: "
              << stats.nextLSN << '\n';

    std::cout << "Session checkpoints: "
              << stats.checkpoints << '\n';

    std::cout << "Database health: "
              << (store.isHealthy()
                    ? "Healthy"
                    : "Failed")
              << "\n\n";
}

void printRecoveryStats(
    const minidb::DatabaseEngine& store
) {

    auto stats = store.getRecoveryStats();

    std::cout << "\nRecovery Statistics\n";
    std::cout << "-------------------\n";

    std::cout << "Records processed: "
              << stats.recordsProcessed << '\n';

    std::cout << "PUT operations: "
              << stats.putOperations << '\n';

    std::cout << "DELETE operations: "
              << stats.deleteOperations << '\n';

    std::cout << "Skipped operations: "
              << stats.skippedOperations << '\n';

    std::cout << "Last replayed LSN: "
              << stats.lastReplayedLSN << '\n';

    std::cout << "Incomplete tail repaired: "
              << (stats.recoveredIncompleteTail
                    ? "Yes"
                    : "No")
              << '\n';

    std::cout << "Recovery time: "
              << stats.recoveryTimeMs
              << " ms\n\n";
}
int main() {

    try {

        minidb::DatabaseEngine store(
    "data/records.db",
    64
);

        std::cout << "============================\n";
        std::cout << "       MiniDB v0.1\n";
        std::cout << "   Custom Database Engine\n";
        std::cout << "============================\n";
        printRecoveryStats(store);
        printHelp();

        std::string line;

        while (true) {

            std::cout << "minidb> ";

            if (!std::getline(std::cin, line)) {

                break;
            }

            std::istringstream input(line);

            std::string command;

            input >> command;

            std::transform(
                command.begin(),
                command.end(),
                command.begin(),
                [](unsigned char c) {
                    return std::toupper(c);
                }
            );

            try {

                if (command == "PUT") {

                    std::uint64_t key;

                    if (!readKey(input, key)) {

                        std::cout << "Invalid key\n";

                        continue;
                    }

                    std::string value;

                    std::getline(
                        input >> std::ws,
                        value
                    );

                    if (value.empty()) {

                        std::cout << "Value required\n";

                        continue;
                    }

                    store.put(key, value);

                    std::cout << "OK - Record saved\n";

                } else if (command == "GET") {

                    std::uint64_t key;

                    if (!readKey(input, key)) {

                        std::cout << "Invalid key\n";

                        continue;
                    }

                    auto value = store.get(key);

                    if (value.has_value()) {

                        std::cout
                            << value.value() << '\n';

                    } else {

                        std::cout
                            << "Record not found\n";
                    }

                } else if (command == "DELETE") {

                    std::uint64_t key;

                    if (!readKey(input, key)) {

                        std::cout << "Invalid key\n";

                        continue;
                    }

                    if (store.remove(key)) {

                        std::cout
                            << "OK - Record deleted\n";

                    } else {

                        std::cout
                            << "Record not found\n";
                    }

                } else if (command == "LIST") {

                    auto records = store.list();

                    if (records.empty()) {

                        std::cout
                            << "Database is empty\n";
                    }

                    for (const auto& record : records) {

                        std::cout
                            << "Key: " << record.key
                            << " | Value: "
                            << record.value << '\n';
                    }

                } else if (command == "RANGE") {

                    std::uint64_t start;
                    std::uint64_t end;

                    if (!readKey(input, start) ||
                        !readKey(input, end)) {

                        std::cout << "Invalid range\n";

                        continue;
                    }

                    if (start > end) {

                        std::cout
                            << "Start must not exceed end\n";

                        continue;
                    }

                    auto records =
                        store.range(start, end);

                    if (records.empty()) {

                        std::cout
                            << "No records found\n";
                    }

                    for (const auto& record : records) {

                        std::cout
                            << "Key: " << record.key
                            << " | Value: "
                            << record.value << '\n';
                    }

                    std::cout
                        << "Total results: "
                        << records.size() << '\n';

                } else if (command == "TREE") {

                    store.printIndex();

                } else if (command == "STATS") {

                    std::cout << "Total records: "
                              << store.getRecordCount()
                              << '\n';

                    std::cout << "Total pages: "
                              << store.getPageCount()
                              << '\n';

                    std::cout << "Database size: "
                              << store.getPageCount()
                                 * minidb::PAGE_SIZE
                              << " bytes\n";

                    std::cout << "Free pages: "
                              << store.getFreePageCount()
                              << '\n';

                    std::cout << "B+ Tree height: "
                              << store.getIndexHeight()
                              << '\n';

                    std::cout
                        << "Index type: B+ Tree\n";

                    std::cout
                        << "Buffer pool capacity: "
                        << store.getBufferPoolSize()
                        << " pages\n";

                } else if (command == "CACHE") {

                    printCacheStats(store);

                } else if (command == "FLUSH") {

                    store.flush();

                    std::cout
                        << "OK - All dirty pages flushed\n";

                } else if (command == "RESETCACHE") {

                    store.resetCacheStats();

                    std::cout
                        << "OK - Cache statistics reset\n";

                } else if (command == "WAL") {

    printWALStats(store);

} else if (command == "CHECKPOINT") {

    store.checkpoint();

    std::cout
        << "OK - Checkpoint completed\n";

} else if (command == "RECOVERY") {

    printRecoveryStats(store);

} else if (command == "HELP") {

                    printHelp();

                } else if (command == "EXIT") {

                    break;

                } else if (!command.empty()) {

                    std::cout
                        << "Unknown command\n";
                }

            } catch (const std::exception& e) {

                std::cerr
                    << "Error: "
                    << e.what() << '\n';
            }
        }

        // Flush on normal shutdown

        store.flush();

        std::cout << "Database closed safely\n";

    } catch (const std::exception& e) {

        std::cerr
            << "Fatal error: "
            << e.what() << '\n';

        return 1;
    }

    return 0;
}