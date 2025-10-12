# TundraDB — Developer Notes

## Overview

TundraDB is an embedded columnar analytics engine written in C++17. It stores data
column-by-column for cache-friendly sequential scans, provides multiple encoding
schemes, block compression, and a query execution pipeline with filter, project,
aggregate, join, and sort operations.

**Language**: C++17 (GCC 13.3)
**Build**: CMake 3.14+
**Test**: Custom test framework (test/test_framework.h)
**Dependencies**: None (pure C++17, no third-party libraries)

## Build & Test

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
ctest --output-on-failure
```

## Module Descriptions (File by File)

### Core (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `types.h` | 163 | DataType enum, Value struct (tagged union with i32/i64/f64/string/bool), comparison operators, to_double/to_int64, ostream operators |
| `status.h` | 68 | StatusCode enum and Status class with factory methods (ok, not_found, io_error, etc.) |
| `arena.h` | 42 | Arena allocator interface: block-based allocation with alignment, string interning, reset |
| `schema.h` | 38 | ColumnDef struct, Schema class with add_column, find_column, project |
| `table.h` | 135 | ColumnVector (type-safe columnar storage with null bitmap), Table (collection of ColumnVectors with add_row, get_value, project, slice, sort_by) |
| `options.h` | 28 | Configuration structs: ColumnOptions, TableOptions, QueryOptions |

### Encoding (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `encoder.h` | 27 | EncodingType enum and encoding_name() |
| `dict_encoder.h` | 93 | DictionaryEncoder<T>: maps values to integer codes, template specialization for string |
| `rle_encoder.h` | 67 | RLEEncoder<T>: run-length encoding with Run struct {value, count} |
| `delta_encoder.h` | 93 | DeltaEncoder<T>: first-order delta and delta-of-delta encoding |
| `bitpack_encoder.h` | 184 | BitPackEncoder: bit-level packing with min-value offset, supports i32 and i64 |
| `encoding_selector.h` | 60 | EncodingSelector: auto-selects encoding based on cardinality, run length, sort order |

### Storage (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `storage.h` | 223 | Page (4KB fixed-size with CRC32 checksum), ColumnChunk (multi-page columnar storage), BufferPool (LRU eviction with hit/miss stats) |
| `segment.h` | 43 | Segment: groups column chunks with metadata (min/max filters, bloom filters) |

### Compression (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `compression.h` | 146 | Varint codec (unsigned + signed zigzag), LZ77-variant block compressor with sliding window match finding |

### Filter (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `bloom_filter.h` | 82 | BloomFilter: MurmurHash3-based, configurable FPR, supports string/i32/i64 |
| `minmax_filter.h` | 54 | MinMaxFilter: zone map with point and range containment checks, null tracking |

### CSV (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `csv.h` | 168 | CsvReader (RFC 4180 with quoted fields, configurable delimiter), CsvWriter (auto-quoting) |

### Executor (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `expression.h` | 143 | Expression AST (literal, column ref, arithmetic, comparison, logical, null checks), ExprEvaluator with recursive evaluation |
| `operators.h` | 50 | FilterOp, ProjectOp, SortOp, LimitOp — table transformation operators |

### Aggregation (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `aggregator.h` | 152 | AggFunc enum (COUNT/SUM/AVG/MIN/MAX), AggSpec, Aggregator with hash-based GROUP BY |

### Join (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `join.h` | 133 | HashJoin (build-probe with multimap), MergeJoin (sort both sides, merge-walk) |

### Query (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `query.h` | 182 | PlanNode AST (scan/filter/project/aggregate/sort/limit/hash_join/merge_join), QueryExecutor with recursive plan traversal |

### Utilities (`include/tundra/`)

| File | Lines | Description |
|---|---|---|
| `hash.h` | 81 | MurmurHash3 (32-bit), FNV-1a (64-bit), convenience wrappers |
| `crc32.h` | 54 | CRC32 with lookup table, incremental and one-shot modes |
| `bitvector.h` | 94 | BitVector with 64-bit word storage, set/clear/get, popcount, AND/OR/NOT |
| `string_pool.h` | 39 | StringPool: arena-backed string interning with O(1) lookup |
| `timer.h` | 62 | Timer (start/stop/elapsed), ScopedTimer for auto-reporting |
| `column_stats.h` | 55 | ColumnStats: count, null_count, distinct, sum, mean, variance, stddev |
| `pretty_print.h` | 71 | PrettyPrinter: auto-width table formatting with separators |

### Source (`src/`)

| File | Lines | Description |
|---|---|---|
| `arena.cpp` | 82 | Arena allocator implementation |
| `schema.cpp` | 39 | Schema method implementations |
| `table.cpp` | 111 | Table operations (add_row, project, slice, sort_by) |
| `main.cpp` | 172 | CLI REPL with load/schema/count/head/sort/project commands |

## Module Dependencies

```
types.h ← schema.h ← table.h ← csv.h
                              ← expression.h ← operators.h
                              ← aggregator.h
                              ← join.h
                              ← query.h (depends on ALL above)

hash.h ← bloom_filter.h
crc32.h ← storage.h
arena.h ← string_pool.h
encoder.h ← dict_encoder.h, rle_encoder.h, delta_encoder.h, bitpack_encoder.h
          ← encoding_selector.h
```

**Cross-cutting**: Changing Value comparison in `types.h` affects sorting, filtering,
aggregation, join matching, and min/max filters. Changing Schema affects table, CSV,
expression evaluator, aggregator, and query executor.

## Dockerfile

Located at `environment/Dockerfile`. Uses `gcc:13.3` with cmake and make.
Builds the project during image creation.

```
WORKDIR /testbed/TundraDB
```

## Task Writing Guidelines

- All headers are in `include/tundra/`, implementations in `src/`, tests in `test/`
- Test framework is `test/test_framework.h` — custom macros (TEST, ASSERT_EQ, etc.)
- Each test file compiles to its own executable, run via `ctest`
- Header-only modules: most encoders, utilities, filters are header-only
- Compiled modules: arena.cpp, schema.cpp, table.cpp, main.cpp
- Value type is the universal data carrier (types.h:42-155)
- Table is the central data structure — all operators consume and produce Tables
