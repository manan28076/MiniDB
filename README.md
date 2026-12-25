
# MiniDB — Persistent Key-Value Database Engine

![C++](https://img.shields.io/badge/C++-20-blue)
![CMake](https://img.shields.io/badge/CMake-3.20+-064F8C)
![Tests](https://img.shields.io/badge/Test_Suites-15-success)
![Storage](https://img.shields.io/badge/Storage-Page_Based-orange)
![Concurrency](https://img.shields.io/badge/Concurrency-Multithreaded-purple)
![Recovery](https://img.shields.io/badge/Recovery-WAL-red)
![License](https://img.shields.io/badge/License-MIT-yellow.svg)
MiniDB is a persistent, multithreaded key-value database
engine built from scratch in C++20.

It implements fundamental database internals, including
page-based disk storage, B+ Tree indexing, buffer pool
management, LRU cache replacement, Write-Ahead Logging,
crash recovery, and concurrency control.

The project explores how database systems manage data,
memory, persistence, recovery, and concurrent operations
without relying on an external database engine.

---

## Key Features

### Persistent Storage Engine

- Fixed-size 4 KB disk pages.
- Binary record serialization and deserialization.
- Persistent key-value storage.
- Deleted-page reuse.
- Automatic index reconstruction during startup.
- Explicit disk synchronization.

### B+ Tree Indexing

- Custom B+ Tree implementation.
- Point lookups and sorted range queries.
- Dynamic node splitting.
- Node borrowing and merging during deletion.
- Root expansion and contraction.
- Linked leaf nodes for efficient sequential traversal.

### Buffer Pool Management

- Configurable in-memory buffer pool.
- LRU page replacement policy.
- Page pinning and unpinning.
- Dirty-page tracking.
- Page flushing and eviction.
- Cache hit and miss statistics.
- Disk read and write counters.

### Write-Ahead Logging and Recovery

- Persistent Write-Ahead Log (WAL).
- Sequential Log Sequence Numbers (LSNs).
- CRC32 log record integrity verification.
- WAL synchronization before data modifications.
- Automatic recovery during database startup.
- Logical replay of PUT and DELETE operations.
- Incomplete WAL tail detection and repair.
- Checkpoint-based WAL truncation.
- Controlled crash injection for recovery testing.

### Concurrency Control

- Thread-safe database engine API.
- Shared locks for read operations.
- Exclusive locks for write operations.
- Synchronized buffer pool access.
- Atomic Compare-And-Swap (CAS).
- Concurrent checkpoint synchronization.
- Multithreaded workload verification.

---

## System Architecture

```mermaid
flowchart TD
    A[CLI / C++ API] --> B[Database Engine]
    B --> C[Concurrency Control]
    C --> D[Write-Ahead Log]
    C --> E[Record Store]

    D --> F[WAL File]
    F --> G[Recovery Manager]
    G --> E

    E --> H[B+ Tree Index]
    E --> I[Buffer Pool Manager]

    I --> J[LRU Replacer]
    I --> K[Disk Manager]
    K --> L[(Database File)]
```

### Architecture Overview

| Component | Responsibility |
|---|---|
| Database Engine | Coordinates database operations |
| Record Store | Manages persistent key-value records |
| B+ Tree | Maps keys to disk page identifiers |
| Buffer Pool | Caches frequently accessed disk pages |
| LRU Replacer | Selects unpinned pages for eviction |
| Disk Manager | Handles page allocation and disk I/O |
| WAL Manager | Maintains durable operation logs |
| Recovery Manager | Replays logged operations during startup |
| Concurrency Layer | Synchronizes readers, writers and checkpoints |

---

## Write Operation Lifecycle

```mermaid
flowchart TD
    A[PUT Request] --> B[Acquire Exclusive Lock]
    B --> C[Validate Record]
    C --> D[Append WAL Record]
    D --> E[Synchronize WAL to Disk]
    E --> F[Update Record Store]
    F --> G[Update Page and Index as Needed]
    G --> H[Release Lock]
    H --> I[Return Success]
```

The WAL record is synchronized before the corresponding
data modification. This allows logged operations to be
replayed during recovery.

---

## Read Operation Lifecycle

```mermaid
flowchart TD
    A[GET Request] --> B[Acquire Shared Lock]
    B --> C[Search B+ Tree]
    C --> D{Key Exists?}
    D -->|No| E[Return Not Found]
    D -->|Yes| F[Fetch Page from Buffer Pool]
    F --> G{Cache Hit?}
    G -->|Yes| H[Read Cached Page]
    G -->|No| I[Load Page from Disk]
    I --> J[Update Buffer Pool]
    J --> H
    H --> K[Deserialize Record]
    K --> L[Return Value]
```

---

## Crash Recovery

MiniDB uses logical Write-Ahead Logging to recover
operations after an unexpected process termination.

```mermaid
flowchart TD
    A[Database Startup] --> B[Open WAL File]
    B --> C[Validate WAL Records]
    C --> D[Repair Incomplete Tail if Present]
    D --> E[Rebuild Index from Database Pages]
    E --> F[Replay WAL Operations]
    F --> G[Synchronize Database]
    G --> H[Database Ready]
```

Recovery processes logged operations in LSN order.

Already-applied operations can be skipped when their
current state matches the logged operation.

Checkpoints synchronize database pages before truncating
the WAL.

---

## Concurrency Model

MiniDB uses a shared mutex at the database engine level.

| Operation | Lock Type |
|---|---|
| GET | Shared |
| LIST | Shared |
| RANGE | Shared |
| PUT | Exclusive |
| DELETE | Exclusive |
| Compare-And-Swap | Exclusive |
| CHECKPOINT | Exclusive |
| FLUSH | Exclusive |

Multiple readers can hold shared engine locks
simultaneously, while writers acquire exclusive access.

Buffer pool operations that modify cache metadata are
protected by additional synchronization.

Atomic Compare-And-Swap supports conditional updates
without exposing an intermediate read-modify-write race.

---

## Technology Stack

| Technology | Purpose |
|---|---|
| C++20 | Core database implementation |
| CMake | Build configuration |
| Ninja | Build execution |
| CTest | Automated testing |
| STL | Containers, algorithms and utilities |
| std::shared_mutex | Read/write synchronization |
| std::jthread | Multithreaded testing |
| CRC32 | WAL integrity verification |
| Binary File I/O | Persistent page storage |

---

## Project Structure

```text
MiniDB/
├── include/
│   ├── storage/
│   │   ├── disk_manager.h
│   │   ├── page.h
│   │   ├── record.h
│   │   └── record_store.h
│   ├── index/
│   │   └── bplus_tree.h
│   ├── buffer/
│   │   ├── lru_replacer.h
│   │   └── buffer_pool_manager.h
│   ├── wal/
│   │   ├── log_record.h
│   │   ├── wal_manager.h
│   │   └── recovery_manager.h
│   └── engine/
│       ├── database_engine.h
│       └── crash_injector.h
├── src/
│   ├── storage/
│   ├── index/
│   ├── buffer/
│   ├── wal/
│   ├── engine/
│   └── main.cpp
├── tests/
├── benchmarks/
├── docs/
├── CMakeLists.txt
└── README.md
```

## Performance Benchmarks

MiniDB includes reproducible Release-mode benchmarks
for indexing, database throughput, latency and caching.

| Benchmark | Measured Result |
|---|---:|
| B+ Tree vs linear search (100K records) | 77.26x faster |
| GET throughput (64-page buffer pool) | 212K ops/sec |
| GET throughput (2,048-page buffer pool) | 1.54M ops/sec |
| Buffer pool throughput improvement | 6.98x |
| Logical disk-manager read reduction | ~99.1% |
| Best measured P99 GET latency | 2 us |
| WAL-synchronized INSERT throughput | 1,266 ops/sec |

The buffer pool comparison uses a 1-page baseline
and a 2,000-record uniform random workload.

All completed benchmarks passed correctness checks.

These are local, workload-specific measurements,
not production performance guarantees.

See the [Performance Benchmark Report](docs/BENCHMARKS.md)
for methodology, complete results, limitations and
reproduction instructions.

---
## Technical Documentation

- [System Architecture](docs/ARCHITECTURE.md)
- [Engineering Design Decisions](docs/DESIGN_DECISIONS.md)
- [Testing and Correctness Verification](docs/TESTING.md)
- [Performance Benchmarks](docs/BENCHMARKS.md)
---

Additional testing documentation will be available
in the `docs/` directory.

---
---
## Getting Started

### Prerequisites

- A compiler supporting C++20.
- CMake 3.20 or later.
- Ninja build system.
- Git.

### Build

From the project root:

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

### Windows with MSYS2 UCRT64

If the compiler is not detected automatically:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe

cmake --build build
```

### Run MiniDB

Windows:

```powershell
.\build\minidb.exe
```

Linux/macOS:

```bash
./build/minidb
```

Development and testing have primarily been performed
on Windows using the MSYS2 UCRT64 toolchain.

Linux and macOS compatibility have not yet been
independently verified.

---

## Command-Line Interface

MiniDB provides an interactive command-line interface
for database operations.

| Command | Description |
|---|---|
| PUT key value | Insert or update a record |
| GET key | Retrieve a record |
| DELETE key | Delete a record |
| LIST | Display all records |
| RANGE start end | Retrieve records within a key range |
| TREE | Display the B+ Tree structure |
| STATS | Display database statistics |
| CACHE | Display buffer pool statistics |
| RESETCACHE | Reset cache statistics |
| WAL | Display WAL statistics |
| CHECKPOINT | Synchronize data and truncate the WAL |
| RECOVERY | Display startup recovery statistics |
| FLUSH | Synchronize database data |
| HELP | Display available commands |
| EXIT | Close the database |

### Example Session

```text
PUT 101 Alice
PUT 102 Bob
PUT 103 Charlie

GET 101

PUT 101 Alice Updated

RANGE 101 103

DELETE 102

CACHE

WAL

CHECKPOINT

EXIT
```

The database persists records across application
restarts.

---

## C++ Database Engine API

MiniDB can also be accessed programmatically through
the DatabaseEngine class.

```cpp
#include "engine/database_engine.h"

int main() {
    minidb::DatabaseEngine db("data/example.db", 64);

    db.put(101, "Alice");

    auto value = db.get(101);

    bool updated = db.compareAndSwap(
        101,
        "Alice",
        "Alice Updated"
    );

    auto records = db.range(100, 200);

    db.remove(101);

    db.checkpoint();

    return 0;
}
```

The buffer pool capacity is configurable when
constructing the database engine.

This example is intended to be linked with the
MiniDB implementation sources.

---

## Automated Testing

MiniDB includes 15 automated test suites covering
individual components and integrated database behavior.

| Test Suite | Coverage |
|---|---|
| BPlusTreeTests | Index insertion, search and deletion |
| RecordStoreTests | Persistent record operations |
| LRUReplacerTests | Cache replacement policy |
| BufferPoolTests | Page caching and eviction |
| BufferPoolWriteTests | Dirty-page handling |
| RecordStoreCacheTests | Storage and cache integration |
| WALRecordTests | Log serialization and checksums |
| WALManagerTests | Durable logging and tail repair |
| RecoveryManagerTests | Logical WAL replay |
| DatabaseEngineTests | Integrated database operations |
| CrashRecoveryTests | Controlled process termination |
| ThreadSafetyTests | Concurrent database access |
| ReadWriteSyncTests | Shared and exclusive locking |
| ConcurrentOperationsTests | Atomic CAS and mixed workloads |
| StressTests | Randomized multithreaded workloads |

### Run All Tests

```bash
ctest --test-dir build --output-on-failure
```

### Run Stress Tests

```bash
ctest --test-dir build -R "^StressTests$" --output-on-failure -V
```

### Repeat Stress Tests

```bash
ctest --test-dir build -R "^StressTests$" --repeat until-fail:3 --output-on-failure
```

### Testing Results

The following results were observed during local
development testing:

| Metric | Result |
|---|---|
| Automated test suites | 15 passing |
| B+ Tree randomized operations | 50,000 |
| Controlled process terminations | 29 |
| Maximum tested worker threads | 16 |
| Randomized operations per stress suite | 15,500 |
| Atomic increments per stress suite | 1,600 |
| Counted operations across three repeated stress suites | 51,300 |
| Lost counter increments observed | 0 |

Randomized workloads are verified against independent
std::map reference models.

The same-key contention test additionally verifies
the ordering of on-disk WAL records.

These results demonstrate correctness under the
tested workloads rather than a formal guarantee
against all possible concurrency failures.

---

## Performance Benchmarking

Controlled performance benchmarking is planned.

The benchmark suite will measure:

- Point lookup throughput.
- Write throughput.
- Average, P50, P95 and P99 latency.
- B+ Tree lookup performance.
- Buffer pool hit ratio.
- Disk access reduction.
- Throughput across different thread counts.
- Recovery latency.
- Performance before and after optimization.

Measured benchmark results will be added after
implementation and verification.

---

## Current Limitations

MiniDB is an educational database engine rather than
a production-ready database management system.

Current limitations include:

- Key-value operations instead of a SQL query engine.
- Unsigned 64-bit integer keys.
- Maximum value size of 4,080 bytes.
- One record per disk page.
- In-memory B+ Tree reconstructed during startup.
- Serialized write operations.
- Serialized cache metadata access.
- No multi-record transactions.
- No multi-process access coordination.
- No MVCC implementation.
- No distributed replication.
- No full torn-page or arbitrary power-loss recovery.
- No persistent on-disk B+ Tree structure.

Crash recovery has been tested through controlled
process termination at selected operation boundaries.

---

## Roadmap

### Completed

- [x] Project foundation
- [x] Page-based persistent storage
- [x] Binary record serialization
- [x] B+ Tree indexing
- [x] Buffer pool management
- [x] LRU cache replacement
- [x] Write-Ahead Logging
- [x] Automatic recovery
- [x] Checkpointing
- [x] Read/write synchronization
- [x] Atomic Compare-And-Swap
- [x] Multithreaded stress testing

### Planned

- [ ] Controlled performance benchmarking
- [ ] Performance profiling and optimization
- [ ] Continuous integration
- [ ] Cross-platform verification
- [ ] Optional database monitoring dashboard

---
## License

MiniDB is released under the MIT License.

See the [LICENSE](LICENSE) file for details.

---
## Author

**Manan Shah**

B.Tech — Mathematics and Computing  
Delhi Technological University

Built as a systems engineering project to explore
database internals, storage management, data
structures, concurrency and fault recovery.
