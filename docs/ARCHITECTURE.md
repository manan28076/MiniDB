
# MiniDB — System Architecture

[Back to README](../README.md) |
[Engineering Design Decisions](DESIGN_DECISIONS.md) |
[Testing and Correctness Verification](TESTING.md)

## 1. Introduction

MiniDB is a persistent, multithreaded key-value database
engine implemented from scratch in C++20.

The architecture separates database responsibilities
into independent components for storage, indexing,
memory management, durability, recovery and concurrency.

### Design Objectives

- Persistent key-value storage.
- Efficient indexed record retrieval.
- Bounded in-memory page caching.
- Safe concurrent database operations.
- Logical crash recovery using Write-Ahead Logging.
- Modular and independently testable components.
- Minimal external runtime dependencies.

---

## 2. High-Level Architecture

```mermaid
flowchart TD
    A[CLI / C++ API] --> B[Database Engine]

    B --> C[Concurrency Control]
    C --> D[WAL Manager]
    C --> E[Record Store]

    D --> F[(WAL File)]

    E --> G[B+ Tree Index]
    E --> H[Buffer Pool Manager]

    H --> I[LRU Replacer]
    H --> J[Disk Manager]

    J --> K[(Database File)]

    F --> L[Recovery Manager]
    L --> E
```

### Component Responsibilities

| Component | Responsibility |
|---|---|
| DatabaseEngine | Public database API and operation coordination |
| RecordStore | Record persistence and page management |
| DiskManager | Physical page allocation and file I/O |
| RecordSerializer | Binary record encoding and decoding |
| BPlusTree | In-memory ordered key-to-page index |
| BufferPoolManager | In-memory page caching |
| LRUReplacer | Eviction candidate selection |
| WALManager | Durable operation logging |
| RecoveryManager | Logical operation replay |
| CrashInjector | Controlled process termination during testing |

The DatabaseEngine acts as the primary coordination
layer for normal application operations.

Lower-level components are not intended to provide
the same concurrency and durability guarantees when
accessed independently.

---

## 3. Storage Engine

### 3.1 Page-Based Storage

MiniDB organizes its database file into fixed-size
pages of 4,096 bytes.

Each page has a unique unsigned 64-bit page identifier.

```text
Database File

+------------+------------+------------+------------+
|   Page 0   |   Page 1   |   Page 2   |   Page 3   |
| 4096 bytes | 4096 bytes | 4096 bytes | 4096 bytes |
+------------+------------+------------+------------+
```

The physical byte offset of a page is calculated as:

```text
Page Offset = Page ID * PAGE_SIZE

PAGE_SIZE = 4096 bytes
```

This enables direct page access without scanning
the complete database file.

### 3.2 Disk Manager

The DiskManager is responsible for:

- Opening and creating database files.
- Allocating new pages.
- Reading pages by page identifier.
- Writing pages by page identifier.
- Tracking the number of allocated pages.
- Flushing buffered file data.
- Requesting operating-system-level synchronization.

The database file size must be a multiple of
the configured page size.

Invalid page identifiers are rejected.

On Windows, durable synchronization uses `_commit`.
On POSIX platforms, the implementation uses `fsync`.

Platform-specific durability behavior depends on
the operating system and storage hardware.

### 3.3 Record Layout

Each active database page contains one key-value record.

```text
Byte Offset

0         4              12        16
|         |               |         |
+---------+---------------+---------+----------------+
| Magic   | Key           | Length  | Value Payload  |
| 4 bytes | 8 bytes       | 4 bytes | Up to 4080 B   |
+---------+---------------+---------+----------------+

Total page size: 4096 bytes
```

| Field | Offset | Size |
|---|---:|---:|
| Magic identifier | 0 | 4 bytes |
| Record key | 4 | 8 bytes |
| Value length | 12 | 4 bytes |
| Value payload | 16 | Variable |

The record magic identifier is `MDB1`.

Integer fields use little-endian encoding.

The maximum supported value size is:

```text
MAX_VALUE_SIZE = PAGE_SIZE - HEADER_SIZE

MAX_VALUE_SIZE = 4096 - 16

MAX_VALUE_SIZE = 4080 bytes
```

The serializer validates record metadata and payload
length before decoding a record.

The data-page format currently does not include a
page-level checksum.

### 3.4 Deleted Pages and Page Reuse

Deleted records are represented using zero-filled pages.

The RecordStore maintains a collection of reusable
page identifiers.

When inserting a new record:

1. Check whether the key already exists.
2. Update its existing page if found.
3. Otherwise, reuse a deleted page if available.
4. Allocate a new page when no reusable page exists.
5. Update the B+ Tree index.

Page reuse reduces unnecessary database file growth.

Deleting records does not immediately reduce the
physical database file size.

### 3.5 Startup Index Reconstruction

The B+ Tree index is maintained in memory.

During startup, the RecordStore scans existing
database pages.

```mermaid
flowchart TD
    A[Open Database File] --> B[Scan Pages]
    B --> C{Zero-filled Page?}
    C -->|Yes| D[Register Reusable Page]
    C -->|No| E[Deserialize Record]
    E --> F[Insert Key and Page ID into Index]
    D --> G{More Pages?}
    F --> G
    G -->|Yes| B
    G -->|No| H[Index Ready]
```

This reconstructs:

- The key-to-page index.
- The active record count.
- The reusable-page collection.

The reconstruction process scans all allocated pages,
including deleted pages.

---

## 4. B+ Tree Index

### 4.1 Purpose

The B+ Tree maps database keys to physical page
identifiers.

```text
Key -> Page ID -> Database Record
```

The index avoids scanning every database page for
individual record lookups.

### 4.2 Node Structure

The B+ Tree contains two node types.

Internal nodes contain:

- Sorted separator keys.
- Child node pointers.

Leaf nodes contain:

- Sorted database keys.
- Corresponding page identifiers.
- A pointer to the next leaf.

```mermaid
flowchart TD
    R["Internal Node: 30 | 60"]

    R --> A["Leaf: 10 | 20"]
    R --> B["Leaf: 30 | 40 | 50"]
    R --> C["Leaf: 60 | 70 | 80"]

    A -. Next Leaf .-> B
    B -. Next Leaf .-> C
```

The RecordStore currently configures the B+ Tree
with a maximum of 32 keys per node.

### 4.3 Search

A point lookup follows separator keys from the root
to the appropriate leaf node.

The leaf is searched for the requested key.

If the key exists, the corresponding page identifier
is returned.

### 4.4 Insertion

Insertion performs the following steps:

1. Locate the appropriate leaf.
2. Insert the key in sorted order.
3. Update the page identifier if the key already exists.
4. Split an overflowing node.
5. Propagate separator keys toward the root.
6. Create a new root when required.

### 4.5 Deletion

Deletion maintains the tree's structural invariants.

When a node contains too few keys, the implementation
can:

- Borrow entries from a sibling.
- Merge adjacent nodes.
- Refresh parent separator keys.
- Contract the root when appropriate.

### 4.6 Range Queries

Range queries locate the first relevant leaf and
traverse linked leaves until the upper bound is reached.

Both range boundaries are inclusive.

```text
RANGE 20 60

Leaf 1          Leaf 2           Leaf 3

[10, 20] ----> [30, 40, 50] ---> [60, 70]

Result:

20, 30, 40, 50, 60
```

### 4.7 Algorithmic Complexity

For a balanced B+ Tree with bounded node capacity:

| Operation | Expected Complexity |
|---|---|
| Point search | O(log n) |
| Insertion | O(log n) |
| Deletion | O(log n) |
| Range search returning k entries | O(log n + k) |
| Full ordered traversal | O(n) |

These describe index-level algorithmic behavior.

Actual database latency additionally depends on
page access, locking, cache behavior and disk I/O.

---

## 5. Buffer Pool Management

### 5.1 Purpose

Disk access is generally more expensive than accessing
data already present in memory.

The BufferPoolManager maintains a bounded collection
of cached database pages.

Its capacity is configurable when constructing
the DatabaseEngine.

The default capacity is 64 pages.

```text
Database Engine
       |
       v
Buffer Pool Manager
       |
       +---- Cache Hit ----> Cached Page
       |
       +---- Cache Miss ---> Disk Manager
```

### 5.2 Frame Structure

Each buffer pool frame contains:

| Field | Purpose |
|---|---|
| pageId | Identifier of the cached page |
| data | Fixed-size page contents |
| occupied | Whether the frame contains a page |
| dirty | Whether cached contents have changed |
| pinCount | Number of active page pins |

The buffer pool also maintains:

- A page-to-frame lookup table.
- A collection of free frames.
- An LRU replacement structure.
- Cache access and eviction statistics.

### 5.3 Page Fetch Lifecycle

```mermaid
flowchart TD
    A[Fetch Page] --> B{Page Cached?}

    B -->|Yes| C[Increment Hit Counter]
    C --> D[Pin Frame]

    B -->|No| E[Increment Miss Counter]
    E --> F{Frame Available?}

    F -->|No| G[Reject Fetch]
    F -->|Yes| H[Read Page from Disk]

    H --> I{Free Frame?}
    I -->|Yes| J[Use Free Frame]
    I -->|No| K[Select LRU Victim]

    K --> L{Victim Dirty?}
    L -->|Yes| M[Flush Victim]
    L -->|No| N[Evict Victim]
    M --> N

    J --> O[Install Requested Page]
    N --> O

    O --> D
    D --> P[Copy Page Data]
    P --> Q[Unpin Frame]
    Q --> R[Return Page Data]
```

A normal fetch returns a copy of the page contents.

This avoids exposing an unprotected mutable reference
to an internal cache frame.

### 5.4 Page Pinning

Pinning prevents a frame from being selected
for eviction.

```text
pinCount > 0  -> Not eligible for eviction

pinCount == 0 -> Eligible for eviction
```

When the final pin is released, the frame becomes
eligible for LRU replacement.

If every frame is pinned, a fetch requiring a new
frame cannot proceed.

### 5.5 LRU Replacement Policy

MiniDB implements Least Recently Used replacement
using a linked list and a hash map.

```text
Most Recently Used                  Least Recently Used

       MRU                                   LRU
        |                                     |
        v                                     v

      [P4] <----> [P2] <----> [P7] <----> [P1]

                                      Eviction Candidate
```

Only unpinned frames participate in replacement.

The hash map provides direct access to list entries.

Typical LRU operations have expected constant-time
complexity.

### 5.6 Dirty Page Management

A page becomes dirty when its cached contents
are modified.

Before evicting a dirty page, the buffer pool writes
its contents to the database file.

The current RecordStore also explicitly flushes
modified pages during record operations.

Therefore, although the buffer pool supports dirty-page
management, the normal RecordStore write path is
write-through-like rather than fully deferred
write-back caching.

### 5.7 Cache Statistics

The buffer pool tracks:

- Cache hits.
- Cache misses.
- Page evictions.
- Disk read calls.
- Disk write calls.
- Dirty-page evictions.

The cache hit ratio is calculated as:

```text
Hit Ratio = Hits / (Hits + Misses)
```

When no accesses have occurred, the reported
hit ratio is zero.

Disk counters represent DiskManager operations
initiated through the buffer pool.

They do not necessarily represent physical
storage-device I/O because the operating system
may perform additional caching.

---

## 6. Write-Ahead Logging

### 6.1 Purpose

Write-Ahead Logging records database modifications
before applying them to the data store.

MiniDB currently logs two logical operation types:

- PUT
- DELETE

A successful Compare-And-Swap is represented as
a PUT operation in the WAL.

### 6.2 Write-Ahead Rule

```text
Synchronize WAL record
          |
          v
Apply database modification
```

The log must be synchronized before the corresponding
data modification begins.

This allows the logged operation to be replayed
during database startup.

### 6.3 WAL Record Format

Each WAL record uses a variable-length binary format.

```text
+-------+-----+------+-----+--------+---------+----------+
| Magic | LSN | Type | Key | Length | Payload | Checksum |
+-------+-----+------+-----+--------+---------+----------+
|  4 B  | 8 B | 1 B  | 8 B |  4 B   | N bytes |   4 B    |
+-------+-----+------+-----+--------+---------+----------+
```

| Field | Offset | Size |
|---|---:|---:|
| Magic identifier | 0 | 4 bytes |
| Log Sequence Number | 4 | 8 bytes |
| Operation type | 12 | 1 byte |
| Record key | 13 | 8 bytes |
| Payload length | 21 | 4 bytes |
| Payload | 25 | Variable |
| CRC32 checksum | 25 + payload length | 4 bytes |

The magic identifier is `WAL1`.

Operation identifiers:

```text
PUT    = 1
DELETE = 2
```

Record size:

```text
WAL_RECORD_SIZE = 25 + PAYLOAD_SIZE + 4
```

Minimum record size:

```text
29 bytes
```

Maximum record size:

```text
29 + 4080 = 4109 bytes
```

DELETE records contain no value payload.

### 6.4 Log Sequence Numbers

Each WAL record receives a sequential Log Sequence
Number, starting at 1.

```text
LSN 1 -> PUT
LSN 2 -> PUT
LSN 3 -> DELETE
LSN 4 -> PUT
```

LSNs establish the ordering of operations within
the current WAL checkpoint interval.

The current implementation resets the LSN sequence
when the WAL is truncated after a checkpoint.

LSNs are therefore not globally unique across
the entire database lifetime.

### 6.5 CRC32 Integrity Verification

Every WAL record contains a CRC32 checksum.

The checksum is calculated over the record header
and payload, excluding the checksum field itself.

During decoding, the stored checksum is compared
against a newly calculated checksum.

CRC32 helps detect accidental corruption.

It is not a cryptographic authentication mechanism.

### 6.6 WAL Tail Handling

An interrupted append may leave an incomplete record
at the end of the WAL.

During initialization, MiniDB scans existing records
and can truncate an incomplete trailing record.

Complete records with invalid checksums or invalid
LSN sequences are rejected.

The current format cannot reliably distinguish
every possible corrupted-length field from an
incomplete trailing record.

---

## 7. Recovery and Checkpointing

### 7.1 Startup Recovery

Recovery occurs before the DatabaseEngine becomes
available to callers.

```mermaid
flowchart TD
    A[Open WAL Manager] --> B[Validate WAL and Repair Tail]
    B --> C[Open Record Store]
    C --> D[Reconstruct In-Memory Index]
    D --> E[Read WAL Records]
    E --> F[Replay in LSN Order]
    F --> G[Flush Record Store]
    G --> H[Synchronize Database]
    H --> I[Database Ready]
```

The recovery process replays logical PUT and DELETE
operations in their recorded order.

### 7.2 Logical Replay

For a PUT record:

- Read the current value.
- Skip the operation if the value already matches.
- Otherwise, insert or update the record.

For a DELETE record:

- Delete the record if it exists.
- Skip the operation if it is already absent.

Replaying a complete valid WAL history produces
the same final logical state under the supported
recovery assumptions.

Individual intermediate records may still need
to be reapplied during repeated recovery.

### 7.3 Checkpoint Lifecycle

Checkpoints reduce the amount of WAL history that
must be processed during future startup.

```mermaid
sequenceDiagram
    participant C as Caller
    participant E as DatabaseEngine
    participant W as WALManager
    participant S as RecordStore

    C->>E: checkpoint()
    E->>E: Acquire exclusive lock
    E->>W: Synchronize WAL
    E->>S: Synchronize database
    E->>W: Truncate WAL
    E->>W: Synchronize truncated WAL
    E->>E: Reset WAL sequence and release lock
    E-->>C: Success
```

The database must be synchronized before the
corresponding WAL history is discarded.

### 7.4 Recovery Guarantees and Boundaries

The recovery implementation is designed for logical
operation replay after controlled process termination.

The current architecture assumes that existing
database pages can be opened and decoded.

It does not implement:

- Physical page-level redo.
- Undo logging.
- Torn-page repair.
- Full transaction recovery.
- Persistent page LSNs.
- Guaranteed recovery from arbitrary storage corruption.

A failed write request may still be replayed if
its WAL record was successfully persisted before
the failure occurred.

---

## 8. Concurrency Control

### 8.1 Engine-Level Synchronization

The DatabaseEngine uses `std::shared_mutex`.

Read operations acquire shared locks.

Write operations acquire exclusive locks.

| Operation | Lock |
|---|---|
| GET | Shared |
| LIST | Shared |
| RANGE | Shared |
| PUT | Exclusive |
| DELETE | Exclusive |
| Compare-And-Swap | Exclusive |
| CHECKPOINT | Exclusive |
| FLUSH | Exclusive |
| Cache statistics | Shared engine lock |
| RESETCACHE | Exclusive |
| TREE | Exclusive |

Multiple readers can hold shared engine locks
simultaneously.

Writers require exclusive access and therefore
execute serially.

### 8.2 Reader and Writer Interaction

```mermaid
flowchart TD
    A[Database Requests] --> B{Operation Type}

    B -->|Read| C[Shared Lock]
    B -->|Write| D[Exclusive Lock]

    C --> E[Concurrent Read Operations]
    D --> F[Serialized Write Operation]

    E --> G[Database Components]
    F --> G
```

A writer cannot modify the B+ Tree, record store
or WAL while another operation holds a conflicting
engine lock.

### 8.3 Buffer Pool Synchronization

Even a read operation can modify cache metadata.

Examples include:

- Updating cache hit counters.
- Updating the LRU replacement order.
- Loading a missing page.
- Pinning and unpinning a frame.

Consequently, shared engine locks alone are
insufficient to protect the cache.

The RecordStore uses an additional cache mutex
to serialize cache fetches and relevant statistics
access during concurrent reads.

Write paths are protected by the exclusive
DatabaseEngine lock.

### 8.4 Lock Ordering

The lock acquisition order is:

```text
DatabaseEngine lock
          |
          v
RecordStore cache mutex
```

The reverse acquisition order is avoided.

Private write helpers do not reacquire the
DatabaseEngine lock when the caller already holds it.

This avoids nested acquisition of the same
non-recursive engine mutex.

### 8.5 Concurrency Limitations

The synchronization model is intentionally
coarse-grained.

It prioritizes correctness and implementation
simplicity over maximum write parallelism.

Current limitations include:

- Serialized writes.
- Serialized cache fetch operations.
- No row-level or page-level locking.
- No MVCC.
- No multi-record transactions.
- No multi-process coordination.
- No guaranteed reader/writer fairness.

The same database file should not be opened by
multiple independent engine instances concurrently.

---

## 9. Atomic Compare-And-Swap

### 9.1 Purpose

Compare-And-Swap provides atomic conditional
updates to individual database records.

```cpp
bool compareAndSwap(
    std::uint64_t key,
    const std::string& expectedValue,
    const std::string& newValue
);
```

The operation succeeds only if the current record
exists and its value matches the expected value.

### 9.2 Operation Lifecycle

```mermaid
flowchart TD
    A[CAS Request] --> B[Acquire Exclusive Lock]
    B --> C[Validate New Value]
    C --> D[Read Current Value]
    D --> E{Expected Value Matches?}

    E -->|No| F[Return False]
    E -->|Yes| G[Append PUT to WAL]

    G --> H[Synchronize WAL]
    H --> I[Update Record]
    I --> J[Return True]
```

The comparison and update execute under the same
exclusive engine lock.

An unsuccessful comparison does not append a WAL
record or consume an LSN.

### 9.3 Preventing Lost Updates

Consider a shared counter initialized to 10.

Without an atomic conditional update:

```text
Thread A reads 10
Thread B reads 10

Thread A writes 11
Thread B writes 11

Final value = 11
Expected value = 12
```

Using CAS:

```text
Thread A: CAS(10, 11) -> Success

Thread B: CAS(10, 11) -> Failure

Thread B reads 11

Thread B: CAS(11, 12) -> Success

Final value = 12
```

The caller can retry a failed conditional update
using the latest value.

CAS compares values rather than record versions.

It does not detect an intermediate modification
that restores the original value, commonly known
as the ABA problem.

---

## 10. Database Operation Lifecycles

### 10.1 PUT

```mermaid
sequenceDiagram
    participant C as Caller
    participant E as DatabaseEngine
    participant W as WALManager
    participant S as RecordStore
    participant B as BufferPool
    participant D as DiskManager

    C->>E: put(key, value)
    E->>E: Acquire exclusive lock
    E->>E: Validate value
    E->>W: Append PUT
    W->>W: Synchronize WAL
    W-->>E: LSN
    E->>S: Store record
    S->>S: Locate or allocate page
    S->>B: Modify cached page
    B->>D: Flush modified page
    S->>S: Update index as needed
    S-->>E: Complete
    E->>E: Release lock
    E-->>C: Success
```

### 10.2 GET

```mermaid
sequenceDiagram
    participant C as Caller
    participant E as DatabaseEngine
    participant S as RecordStore
    participant I as BPlusTree
    participant B as BufferPool
    participant D as DiskManager

    C->>E: get(key)
    E->>E: Acquire shared lock
    E->>S: Retrieve record
    S->>I: Search key
    I-->>S: Page ID or not found

    alt Key exists
        S->>S: Acquire cache mutex
        S->>B: Fetch page

        alt Cache miss
            B->>D: Read page
            D-->>B: Page data
        end

        B-->>S: Page copy
        S->>S: Release cache mutex
        S->>S: Deserialize record
    end

    S-->>E: Optional value
    E->>E: Release shared lock
    E-->>C: Result
```

### 10.3 DELETE

```mermaid
flowchart TD
    A[DELETE Request] --> B[Acquire Exclusive Lock]
    B --> C{Key Exists?}

    C -->|No| D[Return False]

    C -->|Yes| E[Append DELETE to WAL]
    E --> F[Synchronize WAL]
    F --> G[Write Zero-filled Page]
    G --> H[Remove Key from B+ Tree]
    H --> I[Register Reusable Page]
    I --> J[Return True]
```

### 10.4 RANGE

```mermaid
flowchart TD
    A[RANGE Request] --> B[Acquire Shared Lock]
    B --> C[Locate Starting Leaf]
    C --> D[Traverse Relevant Leaves]
    D --> E[Collect Matching Page IDs]
    E --> F[Fetch Record Pages]
    F --> G[Deserialize Records]
    G --> H[Return Sorted Results]
```

The shared engine lock remains held while
constructing the result.

Concurrent writes cannot change the indexed records
during that individual range operation.

---

## 11. Error Handling

MiniDB uses C++ exceptions for invalid operations
and storage-related failures.

Examples include:

- Invalid page identifiers.
- Oversized record values.
- Invalid record formats.
- Corrupted WAL records.
- Failed file operations.
- Exhausted buffer pool frames.

The DatabaseEngine maintains a health state.

If a WAL-protected write or checkpoint fails inside
its protected modification sequence, the engine
can mark itself unhealthy.

Subsequent normal operations are rejected until
the engine is reopened.

Input validation errors are handled separately
from failures that occur during database modification.

---

## 12. Testing Architecture

MiniDB uses automated component tests, integration
tests, crash recovery tests and concurrency tests.

```mermaid
flowchart TD
    A[Automated Testing] --> B[Component Tests]
    A --> C[Integration Tests]
    A --> D[Recovery Tests]
    A --> E[Concurrency Tests]

    B --> F[B+ Tree / LRU / Serialization]
    C --> G[Record Store / Buffer Pool / Engine]
    D --> H[WAL Replay / Crash Injection]
    E --> I[Thread Safety / CAS / Stress Tests]
```

### Reference Model Verification

Randomized workloads are compared against independent
`std::map` reference models.

This verifies record values and operation results,
rather than only checking record counts.

### Crash Injection

Controlled process termination is supported at
selected operation boundaries:

- Before WAL append.
- After WAL synchronization.
- After data modification.
- Before WAL reset.
- After WAL reset.

These tests simulate process termination, not
arbitrary hardware-level storage failure.

### Multithreaded Verification

Concurrency tests cover:

- Concurrent point reads.
- Concurrent range queries.
- Mixed read and write operations.
- Same-key conditional updates.
- Checkpoints during concurrent workloads.
- Randomized workloads with up to 16 worker threads.
- On-disk WAL ordering.
- Database consistency after reopening.

---

## 13. Architectural Trade-offs

| Design Decision | Benefit | Trade-off |
|---|---|---|
| Fixed-size pages | Direct page addressing | Internal fragmentation |
| One record per page | Simple record management | Higher storage overhead |
| In-memory B+ Tree | Efficient ordered lookup | Startup reconstruction |
| LRU cache | Simple replacement policy | Scan-heavy workload sensitivity |
| Logical WAL | Straightforward operation replay | Limited physical corruption recovery |
| Per-write WAL sync | Stronger operation durability | Higher write latency |
| Shared engine mutex | Simple synchronization | Serialized writes |
| Cache mutex | Protects mutable cache state | Reduced read parallelism |
| Explicit checkpoints | Bounded WAL history when invoked | Synchronization and truncation overhead |

These decisions prioritize clarity, correctness
and incremental implementation.

Performance benchmarking will be used to evaluate
their practical impact.

---

## 14. Future Architecture Improvements

Potential improvements include:

- Persistent on-disk B+ Tree pages.
- Slotted pages supporting multiple records.
- Page-level checksums.
- Physical recovery mechanisms.
- Group commit.
- Deferred dirty-page flushing.
- Automatic checkpoint scheduling.
- Fine-grained locking.
- Multi-record transactions.
- MVCC.
- Cross-platform verification.
- Performance monitoring.

These are potential extensions rather than
currently implemented functionality.

---

## 15. Summary

MiniDB combines persistent page-based storage,
ordered indexing, bounded memory caching,
Write-Ahead Logging, logical recovery and
thread-safe database operations.

Its modular architecture enables individual
components to be developed and tested independently.

The project demonstrates fundamental database
internals while explicitly documenting the
limitations of its educational implementation.
