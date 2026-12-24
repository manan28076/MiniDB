
# MiniDB — Engineering Design Decisions

[Back to README](../README.md) |
[System Architecture](ARCHITECTURE.md) |
[Testing and Correctness Verification](TESTING.md)

## 1. Introduction

This document describes the engineering decisions
behind MiniDB, a persistent key-value database
engine implemented in C++20.

Each decision documents:

- The problem being addressed.
- The selected implementation.
- Alternative approaches.
- Advantages and disadvantages.
- Potential future improvements.

The project prioritizes correctness, modularity,
implementation clarity and testability before
advanced performance optimization.

---

## ADR-001: C++20 as the Implementation Language

### Context

A database engine requires control over memory,
binary data representation, file I/O, resource
management and concurrent execution.

### Decision

Implement the database engine using C++20.

### Alternatives

- Python
- Java
- Rust
- C

### Rationale

C++ provides:

- Direct control over memory and binary data.
- Efficient standard library containers.
- RAII-based resource management.
- Native multithreading support.
- Low-level file access.
- Object-oriented and generic programming.

C++20 additionally provides modern concurrency
utilities such as `std::jthread`.

Python offers rapid development but introduces
additional runtime overhead for low-level
database operations.

Java provides mature concurrency and memory
management but uses a managed runtime.

Rust offers strong memory-safety guarantees
and is also a suitable systems programming language.

C provides low-level control but requires more
manual resource management.

### Trade-offs

- Greater implementation complexity.
- Potential memory-safety issues.
- Platform-specific file synchronization.
- Increased responsibility for concurrency correctness.

### Future Improvements

- Sanitizer-based testing.
- Static analysis.
- Cross-platform continuous integration.

---

## ADR-002: Fixed-Size 4 KB Pages

### Context

The database requires a predictable mechanism
for allocating, reading and writing persistent data.

### Decision

Organize the database file into fixed-size
4,096-byte pages.

### Alternatives

- Variable-length records stored sequentially.
- Append-only record storage.
- Larger fixed-size pages.
- Slotted pages.

### Rationale

Fixed-size pages provide predictable addressing.

```text
Page Offset = Page ID * PAGE_SIZE
```

The database can locate a page without scanning
preceding records.

Fixed-size pages also simplify:

- Buffer pool management.
- Page allocation.
- Page replacement.
- Binary serialization.
- Deleted-page reuse.

A 4 KB page size is a common starting point
for storage-oriented systems.

### Trade-offs

- Internal fragmentation.
- Limited maximum record size.
- Fixed-size allocation can waste storage.
- The chosen page size is not necessarily optimal
  for every workload or storage device.

### Future Improvements

- Configurable page sizes.
- Slotted-page storage.
- Overflow pages for large values.

---

## ADR-003: One Record per Page

### Context

The storage engine requires a mechanism for
mapping logical records to physical storage.

### Decision

Store one key-value record in each active page.

### Alternatives

- Multiple records per page.
- Slotted-page organization.
- Append-only variable-length records.

### Rationale

One record per page simplifies:

- Record addressing.
- Record serialization.
- Record updates.
- Deletion.
- Page reuse.
- Recovery logic.

The B+ Tree only needs to map a key to a page ID.

```text
Key -> Page ID -> Record
```

There is no additional slot identifier or
record-offset lookup.

### Trade-offs

Small records consume an entire 4 KB page.

For example, a 100-byte value occupies a page
containing:

- 16 bytes of record metadata.
- 100 bytes of value data.
- 3,980 bytes of unused capacity.

This produces significant storage overhead
for small values.

### Future Improvements

Introduce slotted pages containing multiple
variable-length records.

The index could then map:

```text
Key -> Page ID + Slot ID
```

---

## ADR-004: Binary Record Serialization

### Context

Records must be converted into a persistent
representation that can be written to disk
and reconstructed during startup.

### Decision

Use a custom binary record format with:

- A four-byte magic identifier.
- An eight-byte unsigned integer key.
- A four-byte payload length.
- A variable-length value.

Integer fields use little-endian encoding.

### Alternatives

- JSON serialization.
- CSV or plain-text storage.
- Protocol Buffers.
- Direct C++ structure serialization.

### Rationale

A custom binary format provides:

- Predictable field offsets.
- Compact record metadata.
- Explicit control over integer encoding.
- Straightforward validation.
- No external serialization dependency.

Directly writing C++ structures to disk can
introduce portability problems involving padding,
alignment and platform-dependent representation.

Explicit serialization avoids depending on the
compiler's internal structure layout.

### Trade-offs

- Custom serialization code must be maintained.
- Binary files are not directly human-readable.
- Format evolution requires compatibility planning.
- Data pages currently lack checksums.

### Future Improvements

- Record format versioning.
- Page-level checksums.
- Schema evolution support.

---

## ADR-005: Deleted-Page Reuse

### Context

Repeated insertion and deletion could cause
the database file to grow unnecessarily.

### Decision

Represent deleted records as zero-filled pages
and maintain a collection of reusable page IDs.

### Alternatives

- Append-only allocation.
- Immediate file compaction.
- Persistent free-page bitmap.
- Dedicated free-page metadata structures.

### Rationale

Deleted-page reuse allows subsequent insertions
to consume previously allocated storage.

This avoids allocating a new page whenever
a reusable page is available.

The reusable-page collection can be reconstructed
during startup by scanning zero-filled pages.

### Trade-offs

- Deletion does not shrink the database file.
- Startup requires scanning allocated pages.
- The free-page collection consumes memory.
- Zero-filled pages do not provide detailed
  allocation history.

### Future Improvements

- Persistent free-page metadata.
- File compaction.
- Free-space management.
- Storage fragmentation analysis.

---

## ADR-006: B+ Tree as the Primary Index

### Context

The database requires efficient point lookups,
insertions, deletions and ordered range queries.

### Decision

Implement an in-memory B+ Tree that maps
unsigned 64-bit keys to page identifiers.

### Alternatives

| Structure | Point Lookup | Ordered Range Query |
|---|---|---|
| Linear scan | O(n) | O(n) |
| Hash table | Expected O(1) | Requires scanning or additional indexing |
| AVL tree | O(log n) | O(log n + k) |
| Red-black tree | O(log n) | O(log n + k) |
| B+ Tree | O(log n) | O(log n + k) |

Here, n is the number of indexed records and
k is the number of returned entries.

### Rationale

B+ Trees support:

- Balanced search paths.
- Multiple keys per node.
- High branching factors.
- Sorted key traversal.
- Efficient range queries.
- Dynamic insertion and deletion.

Linked leaf nodes enable sequential traversal
without repeatedly searching from the root.

```mermaid
flowchart TD
    R["Root: 30 | 60"]

    R --> A["10 | 20"]
    R --> B["30 | 40 | 50"]
    R --> C["60 | 70 | 80"]

    A -. Next .-> B
    B -. Next .-> C
```

Hash tables may provide faster average point
lookups but do not naturally maintain key order.

AVL and red-black trees support ordered queries
and are also reasonable in-memory alternatives.

B+ Trees were selected because they demonstrate
a fundamental indexing structure used in
database and storage systems.

### Trade-offs

- More complex insertion and deletion logic.
- Node splitting and merging.
- Additional pointer and node overhead.
- More complex structural invariants.

The current index is in memory.

Consequently, traditional disk-based B+ Tree
I/O advantages are not fully realized in
the current implementation.

### Future Improvements

- Persistent B+ Tree pages.
- Page-oriented node serialization.
- Configurable node capacity.
- Controlled index performance benchmarks.

---

## ADR-007: In-Memory Index Reconstruction

### Context

The database requires an index that remains
consistent with persistent records across restarts.

### Decision

Maintain the B+ Tree in memory and reconstruct
it from database pages during startup.

### Alternatives

- Persist every B+ Tree node.
- Maintain a separate index file.
- Persist periodic index snapshots.
- Reconstruct the index entirely from the WAL.

### Rationale

Rebuilding the index from stored records avoids
maintaining a separate persistent index structure.

This simplifies:

- Index consistency.
- Page allocation.
- Recovery implementation.
- Initial database development.

The database pages provide the persistent
record representation.

The B+ Tree provides an in-memory lookup structure.

### Trade-offs

- Startup requires scanning all allocated pages.
- Index reconstruction becomes more expensive
  as the database grows.
- The complete index must fit in memory.
- Corrupted database pages may prevent startup.

### Future Improvements

Persist B+ Tree nodes using the page storage
and buffer pool infrastructure.

This would require additional recovery mechanisms
to protect persistent index modifications.

---

## ADR-008: Configurable Buffer Pool

### Context

Repeated record access can result in repeated
database page reads.

### Decision

Introduce a configurable in-memory buffer pool
between the RecordStore and DiskManager.

### Alternatives

- Direct file access for every operation.
- Unbounded in-memory caching.
- Operating-system caching alone.
- Memory-mapped database files.

### Rationale

A buffer pool provides explicit control over:

- Memory capacity.
- Page caching.
- Page pinning.
- Dirty-page tracking.
- Eviction policy.
- Cache statistics.

Frequently accessed pages can remain in memory,
reducing repeated DiskManager read calls.

The default buffer pool contains 64 pages.

```text
Page Payload Capacity = 64 * 4096

Page Payload Capacity = 262144 bytes

Page Payload Capacity = 256 KiB
```

Actual memory consumption is higher because
frames, lookup tables and replacement metadata
require additional memory.

### Trade-offs

- Additional memory consumption.
- Cache synchronization complexity.
- Page replacement overhead.
- Possible duplication of operating-system caching.

### Future Improvements

- Adaptive buffer pool sizing.
- Cache-aware workload benchmarking.
- Background page flushing.
- More advanced replacement policies.

---

## ADR-009: LRU Page Replacement

### Context

The buffer pool has limited capacity and must
select a page to evict when it becomes full.

### Decision

Implement Least Recently Used replacement
using a linked list and a hash map.

Only unpinned frames are eligible for eviction.

### Alternatives

| Policy | Selection Strategy |
|---|---|
| FIFO | Oldest inserted page |
| LRU | Least recently accessed eligible page |
| LFU | Least frequently accessed page |
| CLOCK | Approximate recency using reference bits |
| Random | Randomly selected eligible page |

### Rationale

LRU exploits temporal locality: recently accessed
pages may be accessed again in the near future.

The linked list maintains replacement order.

The hash map provides direct access to list entries.

Typical insertion, removal and victim selection
operations have expected constant-time complexity.

```text
MRU                               LRU

[P4] <--> [P2] <--> [P7] <--> [P1]

                               Victim
```

### Trade-offs

- Metadata must be updated during page access.
- Sequential scans can displace frequently used pages.
- Exact LRU introduces synchronization overhead.
- LRU is not optimal for every access pattern.

### Future Improvements

- CLOCK replacement.
- LRU-K.
- Scan-resistant replacement policies.
- Comparative cache benchmarks.

---

## ADR-010: Page Pinning and Dirty-Page Tracking

### Context

A cached page must not be evicted while an
operation is actively using it.

Modified pages must also be written back
before their cached contents are discarded.

### Decision

Maintain a pin count and dirty flag for
each buffer pool frame.

### Rationale

A positive pin count prevents eviction.

```text
pinCount > 0  -> Eviction prohibited

pinCount == 0 -> Eligible for replacement
```

The dirty flag identifies modified page contents.

Before evicting a dirty frame, the buffer pool
flushes its contents to the database file.

The normal fetch interface returns a copy of
the requested page rather than exposing a
mutable internal frame reference.

### Trade-offs

- Incorrect pin management can exhaust the pool.
- Page copies introduce memory-copy overhead.
- Dirty-page flushing can increase eviction latency.
- Manual pin and unpin operations require care.

### Future Improvements

- RAII-based page guards.
- Shared and exclusive page latches.
- Reduced unnecessary page copying.
- Background dirty-page flushing.

---

## ADR-011: Immediate Record Page Flushing

### Context

The database must decide when modified cached
pages should be written to the database file.

### Decision

The RecordStore explicitly flushes modified
pages during normal write operations.

The lower-level buffer pool also supports
dirty-page tracking and dirty-page eviction.

### Alternatives

- Deferred write-back caching.
- Periodic background flushing.
- Flush only during eviction.
- Flush only during checkpoints.

### Rationale

Immediate page flushing simplifies the
current persistence and recovery model.

It reduces the amount of modified data retained
only in the buffer pool.

The WAL is synchronized before record changes
are applied.

Flushing a page through the file stream is not
equivalent to guaranteeing physical durability.

Explicit database synchronization is performed
during checkpoints, startup recovery and FLUSH.

### Trade-offs

- Repeated updates can generate repeated writes.
- Reduced opportunity to combine page modifications.
- Higher potential write latency.
- Limited benefit from deferred dirty-page caching
  in the normal RecordStore write path.

### Future Improvements

Introduce controlled deferred page flushing
while preserving the write-ahead rule.

Benchmark the current implementation before
changing the persistence strategy.

---

## ADR-012: Write-Ahead Logging

### Context

An unexpected process termination may interrupt
a database modification.

The engine requires a mechanism to recover
operations that were logged but not fully applied.

### Decision

Implement a persistent logical Write-Ahead Log.

The WAL is synchronized before the corresponding
database modification begins.

### Alternatives

- Direct database writes without logging.
- Shadow paging.
- Copy-on-write storage.
- Physical page-level logging.
- Undo and redo logging.

### Rationale

Logical WAL records describe database operations:

```text
PUT key value

DELETE key
```

These operations can be replayed during startup.

```mermaid
flowchart TD
    A[Write Request] --> B[Append WAL Record]
    B --> C[Synchronize WAL]
    C --> D[Modify Database]
    D --> E[Return Success]
```

Logical operation logging is straightforward
for the current single-record key-value API.

A successful CAS operation is logged as a PUT
containing the resulting value.

### Trade-offs

- Additional storage consumption.
- Additional write operations.
- Synchronization overhead.
- Startup replay cost.
- Logical replay cannot repair every form of
  physical page corruption.

### Future Improvements

- Physical or physiological logging.
- Persistent page LSNs.
- Transaction-aware logging.
- Group commit.

---

## ADR-013: Per-Operation WAL Synchronization

### Context

Appending a WAL record to a buffered file does
not necessarily make the record durable.

### Decision

Synchronize the WAL for every successful
logged modification before applying it
to the RecordStore.

### Alternatives

- Buffered logging without immediate synchronization.
- Periodic synchronization.
- Asynchronous logging.
- Group commit.

### Rationale

Per-operation synchronization strengthens
the durability of acknowledged writes under
the supported storage assumptions.

On Windows, the implementation uses `_commit`.

On POSIX platforms, it uses `fsync`.

The implementation prioritizes recovery
correctness before throughput optimization.

### Trade-offs

- Potentially high write latency.
- Storage synchronization can dominate throughput.
- Concurrent writers remain serialized.
- Operating-system and hardware behavior affect
  actual durability guarantees.

### Future Improvements

Implement group commit so that multiple WAL
records can share a synchronization operation.

This would require redesigning write coordination
and acknowledgement handling.

Performance improvements must be verified
through controlled benchmarks.

---

## ADR-014: CRC32 WAL Integrity Verification

### Context

WAL records may contain incomplete or corrupted
data after interrupted writes or storage failures.

### Decision

Include a CRC32 checksum in every WAL record.

### Alternatives

- No integrity verification.
- Simple additive checksums.
- CRC64.
- Cryptographic hashes.

### Rationale

CRC32 provides a compact integrity check
for accidental record corruption.

The checksum occupies four bytes.

It covers the WAL header and payload.

During recovery, the calculated checksum is
compared with the stored checksum.

### Trade-offs

- Additional computation during encoding and decoding.
- CRC32 collisions are possible.
- It does not provide cryptographic authentication.
- It cannot independently repair corrupted records.

The current format also cannot reliably distinguish
every corrupted-length field from an incomplete tail.

### Future Improvements

- Versioned WAL record formats.
- Stronger record framing.
- Data-page checksums.
- Improved corruption diagnostics.

---

## ADR-015: Logical Replay and Recovery

### Context

The engine must restore logged operations
during database startup.

### Decision

Replay valid WAL records sequentially in
Log Sequence Number order.

For PUT operations:

- Insert or update the recorded value.
- Skip the operation if the current value matches.

For DELETE operations:

- Remove the record if it exists.
- Skip the operation if it is already absent.

### Alternatives

- Physical page redo.
- Transaction undo and redo.
- Snapshot-based recovery.
- ARIES-style recovery.

### Rationale

The current database exposes independent
single-record modifications.

Logical replay matches this operation model
without introducing transaction tables,
undo logs or persistent page LSNs.

Replaying a complete valid WAL sequence
reconstructs its final logical effects under
the supported recovery assumptions.

### Trade-offs

- Recovery may reapply intermediate operations.
- Existing data pages must be readable.
- No rollback of multi-record transactions.
- No comprehensive torn-page recovery.
- Recovery time increases with WAL history.

### Future Improvements

- Persistent page LSNs.
- Transaction-aware recovery.
- Physical corruption recovery.
- More advanced checkpoint metadata.

---

## ADR-016: Explicit Checkpointing

### Context

A continuously growing WAL increases storage
consumption and startup recovery work.

### Decision

Provide an explicit checkpoint operation.

A checkpoint:

1. Acquires the exclusive engine lock.
2. Synchronizes the WAL.
3. Synchronizes database pages.
4. Truncates the WAL.
5. Synchronizes the truncated WAL.
6. Resets the WAL sequence.

### Alternatives

- Never truncate the WAL.
- Automatic periodic checkpoints.
- Size-based checkpointing.
- Incremental or fuzzy checkpoints.

### Rationale

Once the database state has been synchronized,
the corresponding WAL history can be discarded
under the current recovery model.

This limits future replay work when checkpoints
are performed.

Exclusive synchronization prevents writes from
interleaving with WAL truncation.

### Trade-offs

- Checkpoints temporarily block other operations.
- WAL growth depends on checkpoint frequency.
- Explicit checkpoints require caller involvement.
- LSNs reset after each checkpoint interval.

### Future Improvements

- Automatic checkpoint scheduling.
- WAL size thresholds.
- Incremental checkpointing.
- Persistent checkpoint identifiers.

---

## ADR-017: Shared Mutex for Concurrency

### Context

Multiple threads may access the database
simultaneously.

Concurrent writes can otherwise introduce
data races and inconsistent database state.

### Decision

Use `std::shared_mutex` at the DatabaseEngine level.

Read operations acquire shared locks.

Write operations acquire exclusive locks.

### Alternatives

- A single ordinary mutex.
- Page-level locking.
- Record-level locking.
- Optimistic concurrency control.
- Multi-Version Concurrency Control.

### Rationale

A normal mutex serializes all operations,
including independent reads.

A shared mutex allows multiple readers to
hold compatible locks simultaneously.

Writers receive exclusive access to protect:

- The B+ Tree.
- Record allocation.
- Page modifications.
- WAL ordering.
- Checkpoint execution.

### Trade-offs

- Write operations remain serialized.
- Long reads may delay writers.
- Reader/writer fairness is not guaranteed.
- Fine-grained concurrency is limited.

### Future Improvements

- Page-level latching.
- Fine-grained record locking.
- Optimistic concurrency.
- MVCC.

---

## ADR-018: Separate Cache Synchronization

### Context

A database read can still modify internal
buffer pool metadata.

Examples include:

- Cache hit counters.
- Pin counts.
- LRU ordering.
- Page installation and eviction.

Shared engine locks alone cannot protect
these mutable cache structures from
concurrent readers.

### Decision

Introduce a separate cache mutex in RecordStore.

Cache fetches and relevant statistics access
are synchronized during concurrent reads.

### Alternatives

- Serialize all database reads.
- Internal buffer pool locking.
- Per-frame locks.
- Partitioned buffer pools.

### Rationale

The cache mutex protects mutable cache state
while preserving shared access to the broader
database engine.

The lock acquisition order is:

```text
DatabaseEngine lock
          |
          v
RecordStore cache mutex
```

Write operations are protected by the exclusive
engine lock.

### Trade-offs

- Cache fetches remain serialized.
- The cache mutex can become a bottleneck.
- Additional lock acquisition overhead.
- Lower-level components are not independently
  thread-safe for arbitrary direct access.

### Future Improvements

- Internal buffer pool synchronization.
- Per-frame latching.
- Partitioned replacement structures.
- Contention profiling.

---

## ADR-019: Atomic Compare-And-Swap

### Context

Individually thread-safe GET and PUT operations
do not make a combined read-modify-write sequence
atomic.

Concurrent threads may overwrite each other's
updates.

### Decision

Provide an atomic conditional update through
`compareAndSwap`.

```cpp
bool compareAndSwap(
    std::uint64_t key,
    const std::string& expectedValue,
    const std::string& newValue
);
```

### Alternatives

- Caller-managed locking.
- Dedicated atomic increment operations.
- Version-based conditional updates.
- Multi-record transactions.

### Rationale

CAS checks the current value and performs the
update while holding one exclusive engine lock.

```mermaid
flowchart TD
    A[Acquire Exclusive Lock] --> B[Read Current Value]
    B --> C{Expected Value Matches?}
    C -->|No| D[Return False]
    C -->|Yes| E[Append and Sync WAL]
    E --> F[Apply Update]
    F --> G[Return True]
```

Failed comparisons do not generate WAL records.

Successful comparisons reuse the existing
WAL-protected PUT implementation.

### Trade-offs

- Contention can cause repeated retries.
- No guaranteed retry fairness.
- CAS does not provide multi-record atomicity.
- Value-based comparison is susceptible to ABA.

### Future Improvements

- Version-based CAS.
- Atomic numeric operations.
- Retry backoff strategies.
- Transaction support.

---

## ADR-020: Fail-Closed Engine Health State

### Context

A storage or WAL failure may occur after
a modification has partially completed.

Continuing normal operations could compound
an uncertain database state.

### Decision

Maintain a database engine health flag.

Failures during protected modification sequences
can mark the engine unhealthy.

Subsequent normal operations are rejected until
the engine is reopened.

### Alternatives

- Continue operating after every failure.
- Automatically retry every failed operation.
- Terminate the entire application.
- Implement detailed transactional rollback.

### Rationale

The health flag limits further modifications
when the engine encounters an uncertain state.

It distinguishes ordinary input validation
errors from failures during WAL-protected writes
or checkpoint operations.

Reopening the engine invokes startup recovery.

### Trade-offs

- Reduced availability after certain failures.
- Manual reopening may be required.
- Recovery may fail if persistent data is corrupted.
- A failed request may still be replayed if its
  WAL record was already persisted.

### Future Improvements

- Structured error categories.
- Improved failure diagnostics.
- Controlled recovery and retry mechanisms.
- Transaction rollback.

---

## ADR-021: Reference-Model Testing

### Context

Database correctness cannot be established
solely by checking whether operations execute
without throwing exceptions.

### Decision

Compare randomized database operations against
independent `std::map` reference models.

### Alternatives

- Manual CLI testing.
- Fixed example-based tests only.
- Differential testing against another database.
- Formal verification.

### Rationale

Reference models provide expected logical results
for insertions, updates, deletions and queries.

Randomized tests verify:

- Operation return values.
- Record contents.
- Ordered range results.
- Final database state.
- Persistence after reopening.

Concurrent randomized workers use independent
key ranges and reference models.

Shared-key contention is tested separately
using atomic counter increments.

### Trade-offs

- Fixed seeds do not cover every possible workload.
- Disjoint key ranges limit arbitrary same-key
  concurrency coverage.
- Passing tests do not formally prove correctness.
- Test execution time increases with workload size.

### Future Improvements

- Additional randomized seeds.
- Property-based testing.
- Fuzz testing.
- ThreadSanitizer.
- Linearizability testing.

---

## ADR-022: Controlled Crash Injection

### Context

Normal application shutdown does not exercise
unexpected process termination during writes
and checkpoints.

### Decision

Introduce controlled process termination at
selected database operation boundaries.

### Rationale

Crash injection allows reproducible verification
of recovery behavior at important points:

- Before WAL append.
- After WAL synchronization.
- After data modification.
- Before WAL reset.
- After WAL reset.

Crash tests use separate processes and isolated
database files.

The parent test verifies database state after
the terminated process is reopened.

### Trade-offs

- Only selected operation boundaries are tested.
- Process termination is not equivalent to
  sudden hardware power loss.
- Arbitrary torn writes are not simulated.
- Storage-device failure behavior is not verified.

### Future Improvements

- Mid-write fault injection.
- Simulated partial page writes.
- File-system failure simulation.
- Broader recovery verification.

---

## ADR-023: Correctness Before Optimization

### Context

Database performance optimizations can introduce
subtle persistence and concurrency problems.

### Decision

Complete core functionality and correctness
testing before making major performance changes.

### Rationale

A stable implementation provides a baseline
for measuring optimization results.

The planned benchmarking suite will evaluate:

- Read throughput.
- Write throughput.
- Latency distributions.
- Index lookup performance.
- Cache hit ratios.
- Concurrent throughput.
- Recovery latency.

Optimization decisions will be based on
measured bottlenecks rather than assumptions.

### Trade-offs

- The initial implementation may be slower
  than more advanced alternatives.
- Some architectural choices may require
  redesign during optimization.

### Future Improvements

- Group commit.
- Deferred dirty-page flushing.
- Reduced page copying.
- Persistent indexing.
- Fine-grained synchronization.
- Profiling-guided optimization.

---

## Summary of Engineering Decisions

| Component | Selected Approach |
|---|---|
| Implementation | C++20 |
| Storage | Fixed-size 4 KB pages |
| Record organization | One record per page |
| Serialization | Custom binary format |
| Space reuse | Zero-filled reusable pages |
| Index | In-memory B+ Tree |
| Startup | Index reconstruction |
| Cache | Configurable buffer pool |
| Replacement | LRU |
| Frame management | Pin counts and dirty flags |
| Record writes | Immediate page flushing |
| Durability | Logical WAL |
| WAL synchronization | Per logged modification |
| Integrity | CRC32 |
| Recovery | Ordered logical replay |
| Checkpointing | Explicit synchronized truncation |
| Concurrency | Shared and exclusive engine locks |
| Cache protection | Separate cache mutex |
| Conditional updates | Atomic CAS |
| Failure handling | Engine health state |
| Correctness testing | Reference models |
| Recovery testing | Controlled crash injection |
| Optimization strategy | Benchmark-driven improvements |

---

## Conclusion

MiniDB's architecture deliberately prioritizes
correctness, modularity and implementation clarity.

The selected approaches demonstrate fundamental
database engineering concepts while maintaining
a manageable implementation scope.

The documented trade-offs provide a foundation
for future benchmarking, optimization and
architectural improvements.
