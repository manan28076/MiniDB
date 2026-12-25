
# MiniDB Performance Benchmarks

## 1. Overview

This document presents the measured performance of MiniDB,
a persistent key-value database engine implemented in C++20.

The benchmarks evaluate:

- B+ Tree indexing performance
- End-to-end database throughput
- Average and percentile latency
- LRU buffer pool effectiveness
- Logical disk-read reduction

All benchmarks use the existing database implementation
without disabling WAL synchronization.

## 2. Benchmark Environment

| Parameter | Configuration |
|---|---|
| Operating system | Windows |
| Language | C++20 |
| Compiler | GCC (MSYS2 UCRT64) |
| Build system | CMake + Ninja |
| Build mode | Release |
| Random seed | 12345 |
| Repetitions | 3 |
| Page size | 4 KB |
| CPU | To be recorded |
| RAM | To be recorded |

Results represent local measurements and are not
production performance guarantees.

## 3. B+ Tree Index Benchmark

### Methodology

- Dataset sizes: 1,000, 10,000 and 100,000 records
- 10,000 successful point lookups per dataset
- Identical search queries for both implementations
- B+ Tree node capacity: 32 keys
- Median execution time of three repetitions
- Dataset construction excluded from measured time
- Correctness verified before measurement

### Results

| Records | Linear Search (ms) | B+ Tree (ms) | Speedup |
|---:|---:|---:|---:|
| 1,000 | 1.318 | 0.470 | 2.803x |
| 10,000 | 12.142 | 0.705 | ~17.22x |
| 100,000 | 124.094 | 1.606 | 77.264x |

### Index Scalability

| Records | Tree Height |
|---:|---:|
| 1,000 | 3 |
| 10,000 | 4 |
| 100,000 | 4 |

At 100,000 records, the B+ Tree achieved approximately
6.22 million in-memory lookups per second.

### Key Findings

- B+ Tree search achieved up to 77.26x speedup over
  linear scanning.
- Increasing the dataset size by 100x increased
  linear search time by approximately 94x.
- B+ Tree search time increased by only approximately
  3.42x under the same dataset growth.

These measurements evaluate in-memory indexing,
not end-to-end database throughput.

The baseline is a linear scan, not another optimized
indexing algorithm.

## 4. End-to-End Database Benchmark

### Methodology

- 2,000 inserted records
- 20,000 uniformly random GET operations
- 1,000 UPDATE operations
- 500 DELETE operations
- 64-page buffer pool
- Three repetitions
- WAL synchronization enabled
- Median elapsed-time run selected per workload
- Persistence verified after reopening the database

### Throughput and Latency

All latency values are in microseconds.

| Operation | Ops/sec | Average | P50 | P95 | P99 |
|---|---:|---:|---:|---:|---:|
| INSERT | 1,265.853 | 789.924 | 718.8 | 964.4 | 2107.4 |
| GET | 212,174.127 | 4.677 | 4.1 | 9.7 | 16.1 |
| UPDATE | 1,296.387 | 771.326 | 701.9 | 983.8 | 1975.9 |
| DELETE | 1,294.403 | 772.502 | 709.7 | 1012.7 | 1874.1 |

### Cache Statistics During GET Workload

| Metric | Result |
|---|---:|
| Cache hits | 634 |
| Cache misses | 19,366 |
| Cache hit ratio | 3.17% |

### Key Findings

- MiniDB achieved approximately 212,000 GET
  operations per second with a 64-page buffer pool.
- P99 GET latency was 16.1 microseconds.
- WAL-synchronized INSERT throughput was approximately
  1,266 operations per second.
- Write operations were slower because they require
  WAL synchronization and data-page updates.
- All three persistence verification runs passed.

The observed 3.17% cache hit ratio is consistent
with uniform random access over 2,000 records
using a 64-page buffer pool.

## 5. Buffer Pool Performance Benchmark

### Methodology

- 2,000 records
- 20,000 measured GET operations per configuration
- 5,000 warm-up GET operations
- Buffer capacities: 1, 16, 64, 256 and 2,048 pages
- Uniform random and hotspot workloads
- Three repetitions per configuration
- 600,000 measured GET operations across all runs
- Identical access traces across capacities
- Cache counters reset after warm-up

The 1-page buffer pool serves as the baseline.

### 5.1 Uniform Random Workload

Every record has an equal probability of being accessed.

| Pages | Hit Ratio | Ops/sec | P99 (us) | Speedup |
|---:|---:|---:|---:|---:|
| 1 | 0.035% | 220,619 | 15.4 | 1.000x |
| 16 | 0.715% | 211,043 | 15.8 | 0.957x |
| 64 | 3.130% | 224,119 | 15.0 | 1.016x |
| 256 | 12.710% | 243,792 | 14.6 | 1.105x |
| 2,048 | 99.115% | 1,540,369 | 2.0 | 6.982x |

### Logical Disk-Manager Reads

| Buffer Pages | Read Calls |
|---:|---:|
| 1 | 19,993 |
| 16 | 19,857 |
| 64 | 19,374 |
| 256 | 17,458 |
| 2,048 | 177 |

### Key Findings

Increasing buffer capacity from 1 to 2,048 pages
produced:

- 6.98x higher GET throughput
- Approximately 99.1% fewer disk-manager read calls
- 87.01% lower P99 GET latency
- 99.115% cache hit ratio
- Approximately 1.54 million GET operations per second

The 16-page configuration performed slightly worse
than the 1-page baseline. This may reflect cache
management overhead or measurement variability.

### 5.2 Hotspot Workload

80% of generated requests target 10% of the records.

Selected measured results:

| Pages | Hit Ratio | Ops/sec | P99 (us) | Speedup |
|---:|---:|---:|---:|---:|
| 1 | 0.275% | 277,393 | 14.4 | 1.000x |
| 256 | 68.115% | 548,062 | 11.8 | 1.976x |
| 2,048 | 95.345% | 1,370,915 | 5.1 | 4.942x |

The complete configuration results are available
in the raw buffer pool benchmark output.

### Key Findings

- At 256 pages, the cache hit ratio increased from
  12.71% under uniform access to 68.115% under
  hotspot access.
- This demonstrates the importance of locality
  of reference.
- The 2,048-page buffer pool achieved 4.94x higher
  throughput than the 1-page hotspot baseline.

The finite warm-up period does not necessarily load
every record, even when the entire dataset can fit
inside the buffer pool.

## 6. Performance Summary

| Metric | Measured Result |
|---|---:|
| B+ Tree lookup speedup | 77.26x |
| Baseline GET throughput | 212K ops/sec |
| Maximum measured GET throughput | 1.54M ops/sec |
| Best measured P99 GET latency | 2 us |
| Buffer pool throughput speedup | 6.98x |
| Logical disk-manager read reduction | ~99.1% |
| WAL-synchronized INSERT throughput | 1,266 ops/sec |

## 7. Reproducing the Benchmarks

Configure an optimized Release build:

```bash
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
```

Build the benchmark targets:

```bash
cmake --build build-release --target benchmark_index
cmake --build build-release --target benchmark_throughput
cmake --build build-release --target benchmark_buffer_pool
```

Run on Windows using PowerShell:

```powershell
.\build-release\benchmark_index.exe
.\build-release\benchmark_throughput.exe
.\build-release\benchmark_buffer_pool.exe
```

An explicit C++ compiler path may be required
depending on the local development environment.

## 8. Raw Benchmark Results

- [Index benchmark](../benchmarks/index_results.txt)
- [Throughput benchmark](../benchmarks/throughput_results.txt)
- [Buffer pool benchmark](../benchmarks/buffer_pool_results.txt)

## 9. Benchmark Limitations

- Measurements were collected on one local machine.
- The B+ Tree baseline is a linear scan.
- Database benchmarks use a relatively small dataset.
- Disk-manager reads are logical read calls, not
  necessarily physical storage accesses.
- Operating-system file caching remains enabled.
- Per-operation timing introduces measurement overhead.
- GET measurements include inline correctness checks.
- Checkpointing and database initialization are excluded
  from measured operation throughput.
- Results are specific to the tested workloads.
- Concurrent throughput and WAL recovery latency
  have not been benchmarked.
- The buffer pool comparison changes memory capacity
  rather than the underlying cache algorithm.

## 10. Future Performance Work

Potential areas for future investigation:

- Multithreaded throughput and latency
- Cache mutex contention
- WAL recovery latency
- Group commit
- CRC32 checksum optimization
- Reduction of unnecessary page copying
- Larger datasets and longer-running workloads

Future optimizations should preserve correctness
and existing durability guarantees.

## 11. Conclusion

MiniDB demonstrates measurable indexing and caching
advantages through reproducible local benchmarks.

The B+ Tree achieved up to 77.26x faster in-memory
point lookups than linear scanning.

The 2,048-page buffer pool achieved approximately
1.54 million GET operations per second and a
P99 latency of 2 microseconds under the tested
uniform random workload.

All completed benchmarks passed their correctness
verification checks.
