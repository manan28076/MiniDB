cmake_minimum_required(VERSION 3.20)

project(MiniDB VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

# ==========================================
# Main MiniDB Executable
# ==========================================

add_executable(minidb
    src/main.cpp

    src/engine/database_engine.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp

    src/wal/log_record.cpp
    src/wal/wal_manager.cpp
    src/wal/recovery_manager.cpp
)

target_include_directories(minidb PRIVATE include)


# ==========================================
# Enable Automated Testing
# ==========================================

enable_testing()


# ==========================================
# Test 1: B+ Tree
# ==========================================

add_executable(test_bplus_tree
    tests/test_bplus_tree.cpp
    src/index/bplus_tree.cpp
)

target_include_directories(test_bplus_tree PRIVATE include)

add_test(
    NAME BPlusTreeTests
    COMMAND test_bplus_tree
)


# ==========================================
# Test 2: Record Store
# ==========================================

add_executable(test_record_store
    tests/test_record_store.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp
)

target_include_directories(test_record_store PRIVATE include)

add_test(
    NAME RecordStoreTests
    COMMAND test_record_store
)


# ==========================================
# Test 3: LRU Replacer
# ==========================================

add_executable(test_lru_replacer
    tests/test_lru_replacer.cpp
    src/buffer/lru_replacer.cpp
)

target_include_directories(test_lru_replacer PRIVATE include)

add_test(
    NAME LRUReplacerTests
    COMMAND test_lru_replacer
)


# ==========================================
# Test 4: Buffer Pool Manager
# ==========================================

add_executable(test_buffer_pool
    tests/test_buffer_pool.cpp

    src/buffer/buffer_pool_manager.cpp
    src/buffer/lru_replacer.cpp

    src/storage/disk_manager.cpp
)

target_include_directories(test_buffer_pool PRIVATE include)

add_test(
    NAME BufferPoolTests
    COMMAND test_buffer_pool
)


# ==========================================
# Test 5: Buffer Pool Write Operations
# ==========================================

add_executable(test_buffer_pool_write
    tests/test_buffer_pool_write.cpp

    src/buffer/buffer_pool_manager.cpp
    src/buffer/lru_replacer.cpp

    src/storage/disk_manager.cpp
)

target_include_directories(test_buffer_pool_write PRIVATE include)

add_test(
    NAME BufferPoolWriteTests
    COMMAND test_buffer_pool_write
)


# ==========================================
# Test 6: Record Store Cache Integration
# ==========================================

add_executable(test_record_store_cache
    tests/test_record_store_cache.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp
)

target_include_directories(test_record_store_cache PRIVATE include)

add_test(
    NAME RecordStoreCacheTests
    COMMAND test_record_store_cache
)


# ==========================================
# Test 7: WAL Record Serialization
# ==========================================

add_executable(test_log_record
    tests/test_log_record.cpp

    src/wal/log_record.cpp
)

target_include_directories(test_log_record PRIVATE include)

add_test(
    NAME WALRecordTests
    COMMAND test_log_record
)


# ==========================================
# Test 8: WAL Manager
# ==========================================

add_executable(test_wal_manager
    tests/test_wal_manager.cpp

    src/wal/wal_manager.cpp
    src/wal/log_record.cpp
)

target_include_directories(test_wal_manager PRIVATE include)

add_test(
    NAME WALManagerTests
    COMMAND test_wal_manager
)


# ==========================================
# Test 9: Recovery Manager
# ==========================================

add_executable(test_recovery_manager
    tests/test_recovery_manager.cpp

    src/wal/recovery_manager.cpp
    src/wal/wal_manager.cpp
    src/wal/log_record.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp
)

target_include_directories(test_recovery_manager PRIVATE include)

add_test(
    NAME RecoveryManagerTests
    COMMAND test_recovery_manager
)


# ==========================================
# Test 10: Integrated Database Engine
# ==========================================

add_executable(test_database_engine
    tests/test_database_engine.cpp

    src/engine/database_engine.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp

    src/wal/log_record.cpp
    src/wal/wal_manager.cpp
    src/wal/recovery_manager.cpp
)

target_include_directories(test_database_engine PRIVATE include)

add_test(
    NAME DatabaseEngineTests
    COMMAND test_database_engine
)


# ==========================================
# Test 11: Crash Recovery
# ==========================================

add_executable(test_crash_recovery
    tests/test_crash_recovery.cpp

    src/engine/database_engine.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp

    src/wal/log_record.cpp
    src/wal/wal_manager.cpp
    src/wal/recovery_manager.cpp
)

target_include_directories(
    test_crash_recovery PRIVATE include
)

add_test(
    NAME CrashRecoveryTests
    COMMAND test_crash_recovery
)

set_tests_properties(
    CrashRecoveryTests
    PROPERTIES TIMEOUT 120
)


# ==========================================
# Test 12: Thread Safety
# ==========================================

add_executable(test_thread_safety
    tests/test_thread_safety.cpp

    src/engine/database_engine.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp

    src/wal/log_record.cpp
    src/wal/wal_manager.cpp
    src/wal/recovery_manager.cpp
)

target_include_directories(
    test_thread_safety PRIVATE include
)

target_link_libraries(
    test_thread_safety PRIVATE Threads::Threads
)

add_test(
    NAME ThreadSafetyTests
    COMMAND test_thread_safety
)

set_tests_properties(
    ThreadSafetyTests
    PROPERTIES TIMEOUT 180
)


# ==========================================
# Thread support for existing engine targets
# ==========================================

target_link_libraries(
    minidb PRIVATE Threads::Threads
)

target_link_libraries(
    test_database_engine PRIVATE Threads::Threads
)

target_link_libraries(
    test_crash_recovery PRIVATE Threads::Threads
)


# ==========================================
# Test 13: Read/Write Synchronization
# ==========================================

add_executable(test_read_write_sync
    tests/test_read_write_sync.cpp

    src/engine/database_engine.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp

    src/wal/log_record.cpp
    src/wal/wal_manager.cpp
    src/wal/recovery_manager.cpp
)

target_include_directories(
    test_read_write_sync PRIVATE include
)

target_link_libraries(
    test_read_write_sync PRIVATE Threads::Threads
)

add_test(
    NAME ReadWriteSyncTests
    COMMAND test_read_write_sync
)

set_tests_properties(
    ReadWriteSyncTests
    PROPERTIES TIMEOUT 180
)


# ==========================================
# Thread support for RecordStore targets
# ==========================================

target_link_libraries(
    test_record_store PRIVATE Threads::Threads
)

target_link_libraries(
    test_record_store_cache PRIVATE Threads::Threads
)

target_link_libraries(
    test_recovery_manager PRIVATE Threads::Threads
)
# ==========================================
# Test 14: Concurrent Database Operations
# ==========================================

add_executable(test_concurrent_operations
    tests/test_concurrent_operations.cpp

    src/engine/database_engine.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp

    src/wal/log_record.cpp
    src/wal/wal_manager.cpp
    src/wal/recovery_manager.cpp
)

target_include_directories(
    test_concurrent_operations PRIVATE include
)

target_link_libraries(
    test_concurrent_operations PRIVATE Threads::Threads
)

add_test(
    NAME ConcurrentOperationsTests
    COMMAND test_concurrent_operations
)

set_tests_properties(
    ConcurrentOperationsTests
    PROPERTIES TIMEOUT 180
)
# ==========================================
# Test 15: Multithreaded Stress Testing
# ==========================================

add_executable(test_stress
    tests/test_stress.cpp

    src/engine/database_engine.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp

    src/wal/log_record.cpp
    src/wal/wal_manager.cpp
    src/wal/recovery_manager.cpp
)

target_include_directories(
    test_stress PRIVATE include
)

target_link_libraries(
    test_stress PRIVATE Threads::Threads
)

add_test(
    NAME StressTests
    COMMAND test_stress
)

set_tests_properties(
    StressTests
    PROPERTIES TIMEOUT 300
)
# ========================================
# Performance Benchmarks
# ========================================

add_executable(benchmark_index
    benchmarks/benchmark_index.cpp
    src/index/bplus_tree.cpp
)

target_include_directories(benchmark_index PRIVATE include)
add_executable(benchmark_throughput
    benchmarks/benchmark_throughput.cpp

    src/engine/database_engine.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp

    src/wal/log_record.cpp
    src/wal/wal_manager.cpp
    src/wal/recovery_manager.cpp
)

target_include_directories(
    benchmark_throughput PRIVATE include
)

target_link_libraries(
    benchmark_throughput PRIVATE Threads::Threads
)
add_executable(benchmark_buffer_pool
    benchmarks/benchmark_buffer_pool.cpp

    src/engine/database_engine.cpp

    src/storage/disk_manager.cpp
    src/storage/page.cpp
    src/storage/record.cpp
    src/storage/record_store.cpp

    src/index/bplus_tree.cpp

    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp

    src/wal/log_record.cpp
    src/wal/wal_manager.cpp
    src/wal/recovery_manager.cpp
)

target_include_directories(
    benchmark_buffer_pool PRIVATE include
)

target_link_libraries(
    benchmark_buffer_pool PRIVATE Threads::Threads
)