
# MiniDB — Testing and Correctness Verification

[Back to README](../README.md) |
[System Architecture](ARCHITECTURE.md) |
[Engineering Design Decisions](DESIGN_DECISIONS.md)

## 1. Introduction

MiniDB uses automated testing to verify the correctness
of its storage engine, indexing structures, buffer pool,
Write-Ahead Logging, recovery mechanisms and
concurrency control.

The testing strategy prioritizes correctness before
performance optimization.

Tests are implemented in C++ and integrated with CTest
through the CMake build system.

---

## 2. Testing Objectives

The primary testing objectives are:

- Verify persistent record storage.
- Validate B+ Tree structural correctness.
- Verify ordered point and range queries.
- Validate buffer pool replacement behavior.
- Verify dirty-page management.
- Validate WAL serialization and integrity checks.
- Verify recovery after interrupted operations.
- Detect incorrect concurrent operation results.
- Verify atomic conditional updates.
- Validate persistence across database restarts.
- Compare randomized workloads against reference models.

Passing these tests provides evidence of correctness
under the tested conditions.

It does not constitute a formal proof of correctness
under every possible workload or failure scenario.

---

## 3. Testing Architecture

```mermaid
flowchart TD
    A[MiniDB Testing Framework] --> B[Component Testing]
    A --> C[Integration Testing]
    A --> D[Recovery Testing]
    A --> E[Concurrency Testing]

    B --> F[B+ Tree]
    B --> G[LRU Replacer]
    B --> H[WAL Serialization]

    C --> I[Record Store]
    C --> J[Buffer Pool]
    C --> K[Database Engine]

    D --> L[WAL Replay]
    D --> M[Crash Injection]

    E --> N[Read Write Synchronization]
    E --> O[Atomic CAS]
    E --> P[Randomized Stress Testing]
```

### Testing Technologies

| Technology | Purpose |
|---|---|
| C++20 | Test implementation |
| CMake | Test executable configuration |
| CTest | Automated test execution |
| std::map | Independent reference model |
| std::jthread | Concurrent worker execution |
| std::atomic | Thread coordination |
| std::mt19937 | Reproducible randomized workloads |
| std::chrono | Diagnostic timing |
| std::filesystem | Test file management |
| Separate processes | Controlled crash testing |

---

## 4. Automated Test Suite Overview

MiniDB currently includes 15 automated test suites.

| Test Suite | Primary Responsibility |
|---|---|
| BPlusTreeTests | B+ Tree correctness |
| RecordStoreTests | Persistent record operations |
| LRUReplacerTests | LRU replacement behavior |
| BufferPoolTests | Page caching and pinning |
| BufferPoolWriteTests | Dirty-page management |
| RecordStoreCacheTests | Storage and cache integration |
| WALRecordTests | WAL record encoding and validation |
| WALManagerTests | Persistent WAL management |
| RecoveryManagerTests | Logical operation replay |
| DatabaseEngineTests | Integrated database behavior |
| CrashRecoveryTests | Controlled process termination |
| ThreadSafetyTests | Concurrent database operations |
| ReadWriteSyncTests | Reader and writer synchronization |
| ConcurrentOperationsTests | Atomic CAS and mixed workloads |
| StressTests | Randomized multithreaded workloads |

---

## 5. B+ Tree Testing

### Test Suite

BPlusTreeTests

### Source File

`tests/test_bplus_tree.cpp`

### Testing Objectives

Verify that the B+ Tree maintains correct ordering,
search behavior and structural invariants during
insertions and deletions.

### Tested Scenarios

- Empty tree behavior.
- Single-key insertion.
- Multiple-key insertion.
- Existing-key updates.
- Successful point searches.
- Missing-key searches.
- Sorted range queries.
- Leaf node splitting.
- Internal node splitting.
- Root expansion.
- Key deletion.
- Sibling borrowing.
- Node merging.
- Root contraction.
- Repeated insertion and deletion.
- Randomized mixed operations.

### Node Capacity Verification

The B+ Tree is tested with multiple maximum
node capacities:

- 3 keys.
- 4 keys.
- 5 keys.
- 16 keys.
- 32 keys.

Different capacities exercise different node
occupancy, splitting and merging conditions.

### Reference Model

Randomized operations are compared against
an independent `std::map`.

The reference model provides expected values,
ordered keys and range-query results.

The randomized test workload includes
50,000 mixed operations.

---

## 6. Record Store Testing

### Test Suite

RecordStoreTests

### Source File

`tests/test_record_store.cpp`

### Testing Objectives

Verify the logical and persistent behavior
of the record storage layer.

### Tested Scenarios

- Database file creation.
- Record insertion.
- Existing-record updates.
- Record retrieval.
- Missing-record handling.
- Record deletion.
- Ordered record listing.
- Range queries.
- Deleted-page reuse.
- Record persistence after reopening.
- In-memory index reconstruction.

### Persistence Verification

```mermaid
flowchart TD
    A[Create Record Store] --> B[Insert Records]
    B --> C[Update and Delete Records]
    C --> D[Close Record Store]
    D --> E[Reopen Database File]
    E --> F[Reconstruct Index]
    F --> G[Verify Expected Records]
```

The reopened record store must reconstruct
the expected logical state from persistent pages.

---

## 7. LRU Replacement Testing

### Test Suite

LRUReplacerTests

### Source File

`tests/test_lru_replacer.cpp`

### Testing Objectives

Verify that the replacement policy selects
the least recently used eligible frame.

### Tested Scenarios

- Empty replacement structure.
- Adding eligible frames.
- Victim selection order.
- Removing pinned frames.
- Repeated unpin operations.
- Frame membership tracking.
- Capacity constraints.
- Invalid frame identifiers.

### Expected Behavior

```text
Initial replacement order:

MRU                     LRU

[P3] <--> [P2] <--> [P1]

Expected victim: P1
```

Pinned frames must not participate in
victim selection.

---

## 8. Buffer Pool Testing

### Test Suite

BufferPoolTests

### Source File

`tests/test_buffer_pool.cpp`

### Testing Objectives

Verify page caching, frame allocation,
replacement and pin management.

### Tested Scenarios

- Initial buffer pool state.
- Page loading from disk.
- Cache hits.
- Cache misses.
- Frame reuse.
- LRU eviction.
- Page pinning.
- Page unpinning.
- Rejection when all frames are pinned.
- Cache statistics.
- Invalid page access.

### Cache Verification

A repeated-access workload requests the
same page 10,000 times.

The expected behavior is:

| Metric | Expected Result |
|---|---:|
| Total accesses | 10,000 |
| Cache misses | 1 |
| Cache hits | 9,999 |
| Buffer-pool disk read calls | 1 |

The corresponding cache hit ratio is:

```text
Hit Ratio = Hits / Total Accesses

Hit Ratio = 9999 / 10000

Hit Ratio = 99.99%
```

This is a controlled cache correctness test
using a single repeatedly accessed page.

It is not a general-purpose performance benchmark
or a representative production workload.

Disk read counters represent calls made through
the buffer pool, not measured physical-device I/O.

---

## 9. Dirty-Page and Write Testing

### Test Suite

BufferPoolWriteTests

### Source File

`tests/test_buffer_pool_write.cpp`

### Testing Objectives

Verify that modified cached pages are correctly
tracked and written to persistent storage.

### Tested Scenarios

- Writing to pinned pages.
- Dirty-page state transitions.
- Explicit page flushing.
- Flushing all cached pages.
- Dirty-page eviction.
- Persistence of flushed page contents.
- Repeated modifications to cached pages.

### Write Coalescing Verification

The lower-level buffer pool is tested with
10,000 repeated modifications to a cached page
followed by flushing.

The controlled workload verifies that repeated
cached modifications can be combined into
one buffer-pool disk write call.

This demonstrates the dirty-page mechanism
of the buffer pool.

The normal RecordStore write path currently
flushes modified pages immediately.

Therefore, this result must not be interpreted
as a measured write reduction for the complete
DatabaseEngine write workload.

---

## 10. Record Store and Cache Integration

### Test Suite

RecordStoreCacheTests

### Source File

`tests/test_record_store_cache.cpp`

### Testing Objectives

Verify that the RecordStore correctly integrates
with the buffer pool and B+ Tree index.

### Tested Scenarios

- Indexed record retrieval through the cache.
- Repeated record access.
- Cache hits and misses.
- Record updates.
- Record deletion.
- Cache consistency.
- Persistent record contents.
- Configurable buffer pool capacity.

### Integration Path

```mermaid
flowchart LR
    A[Record Store] --> B[B+ Tree Lookup]
    B --> C[Page ID]
    C --> D[Buffer Pool]
    D --> E[Disk Manager]
    D --> F[Record Deserialization]
```

The integration tests verify that caching does
not change the expected logical record contents.

---

## 11. WAL Record Testing

### Test Suite

WALRecordTests

### Source File

`tests/test_log_record.cpp`

### Testing Objectives

Verify binary WAL encoding, decoding and
record integrity validation.

### Tested Scenarios

- PUT record serialization.
- DELETE record serialization.
- Serialization and deserialization round trips.
- Invalid magic identifiers.
- Invalid operation types.
- Invalid Log Sequence Numbers.
- Invalid payload lengths.
- Oversized values.
- Invalid DELETE payloads.
- Checksum mismatches.
- Truncated records.
- Known CRC32 reference values.

### Randomized Verification

The serializer is tested using 10,000
record round trips.

A valid record must preserve its logical
contents after serialization and deserialization.

```mermaid
flowchart LR
    A[Original Log Record] --> B[Serialize]
    B --> C[Binary Record]
    C --> D[Deserialize]
    D --> E[Compare with Original]
```

Truncated record prefixes are also tested
to verify invalid record rejection.

---

## 12. WAL Manager Testing

### Test Suite

WALManagerTests

### Source File

`tests/test_wal_manager.cpp`

### Testing Objectives

Verify persistent logging, sequence management,
synchronization and incomplete-tail handling.

### Tested Scenarios

- WAL file creation.
- Appending PUT records.
- Appending DELETE records.
- Sequential LSN assignment.
- Reopening an existing WAL.
- Reading logged operations.
- Explicit synchronization.
- Incomplete header detection.
- Incomplete payload detection.
- Incomplete-tail repair.
- Corrupted record rejection.
- Invalid LSN sequence rejection.
- WAL truncation after checkpoint.
- Repeated durable append operations.

### WAL Sequence Verification

```text
LSN 1 -> PUT
LSN 2 -> PUT
LSN 3 -> DELETE
LSN 4 -> PUT
```

Records must be returned in their
expected sequence order.

After checkpoint-based WAL truncation,
the current implementation restarts
the sequence from LSN 1.

---

## 13. Recovery Manager Testing

### Test Suite

RecoveryManagerTests

### Source File

`tests/test_recovery_manager.cpp`

### Testing Objectives

Verify that valid WAL operations are correctly
replayed into the RecordStore.

### Tested Scenarios

- Recovery with an empty WAL.
- Recovery of unapplied PUT operations.
- Recovery of record updates.
- Recovery of DELETE operations.
- Mixed PUT and DELETE sequences.
- Repeated recovery.
- Skipping already-matching PUT values.
- Skipping already-absent DELETE records.
- Incomplete WAL tail repair.
- Recovery after reopening.
- Logical state reconstruction from full WAL history.

### Replay Verification

```text
Initial State:

Key 101 = Alice

WAL:

PUT 101 Alice Updated
PUT 102 Bob
DELETE 101

Expected Final State:

Key 102 = Bob
```

The recovered logical state is compared
against the expected result.

Repeated replay of a complete valid WAL
sequence must preserve its final logical effects
under the supported recovery assumptions.

---

## 14. Database Engine Integration Testing

### Test Suite

DatabaseEngineTests

### Source File

`tests/test_database_engine.cpp`

### Testing Objectives

Verify the complete DatabaseEngine API
and its interaction with storage, logging
and recovery components.

### Tested Scenarios

- Engine initialization.
- Record insertion.
- Record retrieval.
- Record updates.
- Record deletion.
- Missing-key deletion.
- WAL record generation.
- Read operations without WAL modifications.
- Oversized value rejection.
- Engine health after validation errors.
- Explicit database synchronization.
- Automatic startup recovery.
- Checkpoint execution.
- WAL truncation.
- Repeated checkpoint operations.
- Persistence across multiple restarts.

### Write-Ahead Logging Verification

Successful logged modifications must generate
the expected WAL records.

Read-only operations must not generate
additional WAL records.

Deleting a missing key must not generate
an unnecessary DELETE record.

---

## 15. Controlled Crash Recovery Testing

### Test Suite

CrashRecoveryTests

### Source File

`tests/test_crash_recovery.cpp`

### Testing Objectives

Verify database recovery after unexpected
process termination at selected operation
boundaries.

### Crash Injection Mechanism

The CrashInjector supports controlled
process termination without normal stack
unwinding or application shutdown.

Crash injection is disabled during
normal database execution.

The crash tests run database operations
inside separate child processes.

### Crash Injection Points

| Crash Point | Expected Recovery Behavior |
|---|---|
| Before WAL append | New modification is not recovered |
| After WAL synchronization | Logged modification is recovered |
| After data modification | Final logical state is preserved |
| Before WAL reset | Existing WAL can be replayed |
| After WAL reset | Synchronized database state remains available |

### Crash Testing Lifecycle

```mermaid
flowchart TD
    A[Create Isolated Database] --> B[Prepare Initial State]
    B --> C[Launch Child Process]
    C --> D[Execute Database Operation]
    D --> E[Trigger Controlled Termination]
    E --> F[Verify Child Exit Status]
    F --> G[Reopen Database]
    G --> H[Execute Automatic Recovery]
    H --> I[Verify Expected Logical State]
```

### Tested Scenarios

- Interrupted record insertion.
- Interrupted record update.
- Interrupted record deletion.
- Termination before WAL synchronization.
- Termination after WAL synchronization.
- Termination after data modification.
- Interrupted checkpoint execution.
- Repeated crash and recovery cycles.
- Mixed operations across recovery cycles.
- Normal database operations after recovery.

The pre-WAL test terminates before the append
begins, rather than during an active WAL write.

### Observed Testing Results

| Metric | Result |
|---|---:|
| Controlled process terminations | 29 |
| Recovery scenario groups | 11 |

These tests exercise selected logical operation
boundaries.

They do not simulate arbitrary mid-page writes,
physical disk failure or sudden hardware power loss.

---

## 16. Thread Safety Testing

### Test Suite

ThreadSafetyTests

### Source File

`tests/test_thread_safety.cpp`

### Testing Objectives

Verify that multiple threads can access
the DatabaseEngine without producing incorrect
results in the tested workloads.

### Test Configuration

- 4 concurrent worker threads.
- 100 initial records per worker.
- 400 initial records in total.

### Tested Scenarios

- Concurrent record insertion.
- Concurrent record retrieval.
- Concurrent record updates.
- Concurrent record deletion.
- Concurrent statistics access.
- Multiple writes to the same key.
- Invalid input handling.
- Checkpoint execution.
- Persistence after reopening.

### Verification

After concurrent operations complete,
the resulting database contents are checked
against the expected logical state.

The tests also verify that the engine
remains healthy during valid workloads.

---

## 17. Read and Write Synchronization Testing

### Test Suite

ReadWriteSyncTests

### Source File

`tests/test_read_write_sync.cpp`

### Testing Objectives

Verify the shared and exclusive locking model
used by the DatabaseEngine.

### Test Configuration

- 200 initial records.
- 6 concurrent reader threads.
- Configurable buffer pool.
- Repeated read workloads.

### Tested Scenarios

- Concurrent point lookups.
- Concurrent range queries.
- Concurrent full-record listing.
- Concurrent cache statistics access.
- Readers operating alongside a writer.
- Readers operating alongside checkpoints.
- Persistence after reopening.

### Concurrent Point Read Workload

```text
Reader Threads = 6

Read Rounds = 5

Records per Round = 200

Total Point Reads = 6 * 5 * 200

Total Point Reads = 6000
```

### Reader and Writer Verification

When a writer updates a record concurrently,
a reader must observe a valid old or new value.

After all operations complete, the final
record contents must match the expected
updated values.

The test also verifies cache statistics
and buffer pool capacity constraints.

These tests verify observed operation correctness.
They do not independently prove that every pair
of reader operations executes in parallel.

---

## 18. Atomic Compare-And-Swap Testing

### Test Suite

ConcurrentOperationsTests

### Source File

`tests/test_concurrent_operations.cpp`

### Testing Objectives

Verify atomic conditional updates and
mixed concurrent database operations.

### Tested Scenarios

- Successful Compare-And-Swap.
- Failed expected-value comparison.
- Compare-And-Swap on a missing key.
- Failed CAS without WAL modification.
- Concurrent atomic counter increments.
- Mixed PUT, GET, CAS and DELETE operations.
- Multiple threads competing for one record.
- Concurrent checkpoint execution.
- WAL sequence consistency.
- Persistence after reopening.

### Atomic Counter Verification

```text
Worker Threads = 4

Successful Increments per Thread = 100

Expected Final Counter = 4 * 100

Expected Final Counter = 400
```

Each worker retries its conditional update
when another worker modifies the counter first.

### Single-Winner Verification

Multiple threads attempt to replace the
same expected record value.

Exactly one conditional update must succeed
when every thread uses the same initial
expected value and distinct replacement values.

This verifies that the comparison and update
execute as one atomic engine operation.

---

## 19. Randomized Multithreaded Stress Testing

### Test Suite

StressTests

### Source File

`tests/test_stress.cpp`

### Testing Objectives

Exercise database components together under
larger, reproducible concurrent workloads.

### Thread and Buffer Pool Configurations

| Worker Threads | Buffer Pool Pages | Randomized Operations |
|---:|---:|---:|
| 1 | 4 | 500 |
| 2 | 8 | 1,000 |
| 4 | 16 | 2,000 |
| 8 | 32 | 4,000 |
| 16 | 64 | 8,000 |
| Total | — | 15,500 |

Each worker executes 500 randomized
database operations.

A separate checkpoint worker executes
checkpoints while the workload is active.

### Operation Selection Probabilities

| Operation | Selection Probability |
|---|---:|
| PUT | 30% |
| GET | 35% |
| DELETE | 15% |
| Compare-And-Swap | 15% |
| RANGE | 5% |

These percentages describe the configured
random selection probabilities.

Actual operation counts may vary according
to the generated random sequence.

### Reproducible Workloads

The randomized workloads use deterministic
seeds through `std::mt19937`.

Each worker receives an independent
key range and reference model.

This allows failures to be investigated
using reproducible operation sequences.

### Reference Model Verification

```mermaid
flowchart TD
    A[Generate Random Operation] --> B[Execute on MiniDB]
    A --> C[Execute on Reference Model]

    B --> D[Actual Result]
    C --> E[Expected Result]

    D --> F{Results Match?}
    E --> F

    F -->|Yes| G[Continue Workload]
    F -->|No| H[Report Test Failure]
```

The tests verify operation return values,
record contents and ordered range results.

After the workers finish, their reference
models are combined and compared against
the complete database state.

### Additional Verification

- Engine health.
- Cache capacity constraints.
- Cache eviction behavior.
- Concurrent checkpoint execution.
- WAL recovery after reopening.
- Database state after checkpointing.
- Persistence across multiple restarts.

---

## 20. High-Contention CAS Testing

The stress suite also contains a separate
same-key contention workload.

Unlike the randomized workers, all workers
in this test modify one shared counter.

### Test Configuration

```text
Worker Threads = 16

Successful Increments per Thread = 100

Expected Final Counter = 16 * 100

Expected Final Counter = 1600
```

### Contention Lifecycle

```mermaid
flowchart TD
    A[Read Shared Counter] --> B[Calculate New Value]
    B --> C[Attempt Atomic CAS]
    C --> D{CAS Successful?}

    D -->|No| A
    D -->|Yes| E[Count Successful Increment]
    E --> F{Worker Finished?}

    F -->|No| A
    F -->|Yes| G[Complete Worker]
```

### Verification Criteria

- Final counter equals 1,600.
- No successful increment is lost.
- WAL contains 1,600 successful PUT records.
- WAL LSNs remain sequential.
- WAL values reflect the expected increment order.
- Reopening preserves the final counter.

The WAL is independently reopened and inspected
after the engine is closed.

This verifies the persisted log sequence,
not only the final in-memory counter.

---

## 21. Repeated Stress Testing

The complete stress suite includes:

```text
Randomized Operations = 15500

Successful Atomic Increments = 1600

Counted Operations per Suite = 17100
```

The suite is repeated three times.

```text
Repeated Counted Operations = 17100 * 3

Repeated Counted Operations = 51300
```

These counts exclude:

- Failed CAS retry attempts.
- Internal database reads.
- Checkpoint operations.
- Setup operations.
- Final verification queries.
- Recovery-related internal operations.

Repeated execution helps exercise different
thread scheduling behavior.

The randomized operation sequences themselves
remain reproducible because fixed seeds are used.

---

## 22. Running the Tests

### Prerequisites

- C++20-compatible compiler.
- CMake 3.20 or later.
- Ninja.
- Threading support.

### Configure the Project

```bash
cmake -S . -B build -G Ninja
```

For Windows with MSYS2 UCRT64:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=C:/msys64/ucrt64/bin/g++.exe
```

### Build All Test Executables

```bash
cmake --build build
```

### List Available Test Suites

```bash
ctest --test-dir build -N
```

### Run All Test Suites

```bash
ctest --test-dir build --output-on-failure
```

### Run B+ Tree Tests

```bash
ctest --test-dir build -R "^BPlusTreeTests$" --output-on-failure
```

### Run Crash Recovery Tests

```bash
ctest --test-dir build -R "^CrashRecoveryTests$" --output-on-failure -V
```

### Run Concurrency Tests

```bash
ctest --test-dir build -R "^ConcurrentOperationsTests$" --output-on-failure -V
```

### Run Stress Tests

```bash
ctest --test-dir build -R "^StressTests$" --output-on-failure -V
```

### Repeat Stress Tests Three Times

```bash
ctest --test-dir build -R "^StressTests$" --repeat until-fail:3 --output-on-failure
```

### Run All Tests with Verbose Output

```bash
ctest --test-dir build --output-on-failure -V
```

---

## 23. Test Isolation

Database tests use dedicated test database
files instead of the normal CLI database.

Several integration and concurrency tests
create isolated temporary directories.

Test isolation helps prevent:

- Modification of normal application data.
- Interference between independent test workloads.
- Unexpected state from previous executions.
- Accidental reuse of unrelated WAL history.

Tests perform cleanup of their dedicated
database files when appropriate.

Failed or interrupted test executions may
leave temporary artifacts that require cleanup.

---

## 24. Test Execution Environment

The primary development and testing
environment is:

| Component | Environment |
|---|---|
| Operating System | Windows |
| Compiler | GCC through MSYS2 UCRT64 |
| Language Standard | C++20 |
| Build Configuration | CMake |
| Build System | Ninja |
| Test Runner | CTest |
| Development Environment | Visual Studio Code |

Linux and macOS compatibility have not yet
been independently verified.

---

## 25. Observed Correctness Results

The following results were observed during
local development testing.

| Metric | Result |
|---|---:|
| Automated test suites | 15 passing |
| B+ Tree randomized operations | 50,000 |
| WAL serialization round trips | 10,000 |
| Controlled process terminations | 29 |
| Crash recovery scenario groups | 11 |
| Maximum tested worker threads | 16 |
| Randomized operations per stress suite | 15,500 |
| Successful atomic increments per stress suite | 1,600 |
| Counted operations per stress suite | 17,100 |
| Counted operations across three repeated suites | 51,300 |
| Lost counter increments observed | 0 |

These results describe the tested workloads
and local execution environment.

They should not be interpreted as production
reliability guarantees or performance benchmarks.

---

## 26. Correctness Invariants

The testing strategy verifies the following
important database invariants.

### Storage Invariants

- Active records remain retrievable.
- Deleted records are not returned.
- Reused pages contain the new expected record.
- Persistent records remain accessible after reopening.

### Index Invariants

- Keys remain ordered.
- Existing keys map to the expected page IDs.
- Deleted keys are removed from the index.
- Range queries return ordered matching entries.

### Buffer Pool Invariants

- Cached page count does not exceed capacity.
- Pinned frames are not selected for eviction.
- Modified pages are flushed before dirty eviction.
- Cached record contents remain consistent.

### WAL Invariants

- Valid records maintain sequential LSNs.
- Invalid checksums are rejected.
- Logged modifications follow the write-ahead rule.
- Checkpoint truncation follows database synchronization.

### Concurrency Invariants

- Atomic conditional updates do not lose
  successful counter increments.
- Failed CAS comparisons do not append WAL records.
- Concurrent workloads preserve expected record values.
- Checkpoints do not invalidate active logical state.

---

## 27. Testing Limitations

The current testing strategy has several
important limitations.

- Fixed random seeds do not cover every workload.
- Randomized workers primarily use disjoint key ranges.
- Shared-key contention is tested separately.
- Thread scheduling is not exhaustively explored.
- Passing stress tests does not prove deadlock freedom.
- ThreadSanitizer verification is not yet completed.
- Arbitrary mid-write failures are not simulated.
- Torn-page recovery is not implemented.
- Hardware-level power-loss behavior is not verified.
- Multi-process concurrent database access is unsupported.
- Cross-platform testing remains incomplete.
- Formal linearizability verification is not implemented.

The tests provide practical correctness evidence
within the supported implementation scope.

---

## 28. Performance Benchmarking

Correctness testing and performance benchmarking
are treated as separate activities.

The current tests verify expected behavior.

A dedicated benchmark suite is planned to measure:

- Read throughput.
- Write throughput.
- Average operation latency.
- P50 latency.
- P95 latency.
- P99 latency.
- B+ Tree lookup performance.
- Cache hit ratios under different workloads.
- Buffer pool capacity effects.
- Concurrent throughput.
- Recovery latency.
- Performance before and after optimization.

Diagnostic timing printed by existing tests
is not considered a controlled benchmark.

Performance results will be published after
the benchmark implementation is completed
and measurements are verified.

---

## 29. Future Testing Improvements

Planned improvements include:

- Additional randomized workload seeds.
- Property-based testing.
- Serialization fuzz testing.
- AddressSanitizer verification.
- UndefinedBehaviorSanitizer verification.
- ThreadSanitizer verification.
- Broader same-key concurrency workloads.
- Linearizability testing.
- Mid-write fault injection.
- Simulated storage corruption.
- Automated regression testing.
- Cross-platform continuous integration.
- Controlled performance regression benchmarks.

---

## 30. Conclusion

MiniDB uses a layered automated testing strategy
covering individual components, integrated
database operations, logical crash recovery
and concurrent workloads.

Independent reference models, controlled process
termination and same-key contention testing
provide practical evidence of correctness.

The current testing foundation supports future
performance optimization and architectural
improvements while preserving expected
database behavior.
