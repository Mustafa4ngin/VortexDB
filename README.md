# TundraDB

A high-performance embedded columnar analytics engine written in C++17.

TundraDB is designed for analytical (OLAP) workloads where data is stored column-by-column
rather than row-by-row. This layout enables vectorized processing, aggressive encoding,
and predicate pushdown — making analytical queries over large datasets significantly faster
than traditional row-oriented storage.

## Features

- **Columnar Storage**: Data stored column-by-column for cache-friendly sequential scans
- **Adaptive Encoding**: Dictionary, Run-Length (RLE), Delta, and Bit-Pack encoders
  automatically selected per column based on data characteristics
- **Block Compression**: Custom LZ77-variant compressor with varint encoding
- **Predicate Pushdown**: Bloom filters and min/max zone maps skip irrelevant data blocks
- **Vectorized Execution**: Batch-oriented expression evaluator processes data in vectors
- **Hash Aggregation**: High-performance GROUP BY with multiple aggregate functions
  (COUNT, SUM, AVG, MIN, MAX)
- **Join Algorithms**: Hash join for equi-joins, sort-merge join for sorted data
- **Query Planner**: Plan tree with scan, filter, project, aggregate, sort, join, limit nodes
- **CSV I/O**: Streaming CSV parser and writer with RFC 4180 compliance
- **Buffer Pool**: LRU page cache for memory-bounded operation
- **Zero External Dependencies**: Pure C++17, no third-party libraries required

## Building

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

## Running Tests

```bash
cd build
ctest --output-on-failure
```

## Project Structure

```
include/tundra/    — Public headers
src/               — Implementation files
test/              — Unit and integration tests
bench/             — Benchmarks
environment/       — Dockerfile for reproducible builds
```

## Architecture

```
CSV/API  →  Table (columnar)  →  Encoding  →  Compressed Pages
                                                    ↓
Query Plan  →  Scan  →  Filter  →  Project  →  Aggregate  →  Results
                         ↑                        ↑
                    Bloom/MinMax              Hash Table
                    (pushdown)               (GROUP BY)
```

## Modules

| Module | Description | Key Files |
|---|---|---|
| **core** | Data types, Value, Status, Arena allocator | `types.h`, `status.h`, `arena.h` |
| **schema** | Column definitions, Schema, Table | `schema.h`, `table.h` |
| **encoding** | Dictionary, RLE, Delta, BitPack encoders | `dict_encoder.h`, `rle_encoder.h`, etc. |
| **storage** | Pages, ColumnChunks, LRU BufferPool | `storage.h`, `segment.h` |
| **compression** | LZ77-variant compressor, Varint codec | `compression.h` |
| **filter** | Bloom filter, Min/Max zone maps | `bloom_filter.h`, `minmax_filter.h` |
| **csv** | RFC 4180 CSV reader/writer | `csv.h` |
| **executor** | Expression evaluator, Filter/Project/Sort/Limit ops | `expression.h`, `operators.h` |
| **aggregation** | Hash-based GROUP BY aggregation | `aggregator.h` |
| **join** | Hash join, Sort-merge join | `join.h` |
| **query** | Query plan tree, recursive executor | `query.h` |
| **util** | MurmurHash3, CRC32, BitVector, StringPool, Timer | `hash.h`, `crc32.h`, etc. |

## Example

```cpp
#include "tundra/tundra.h"

// Load CSV
Schema s;
s.add_column("name", DataType::STRING);
s.add_column("score", DataType::FLOAT64);
auto table = CsvReader().read_file("data.csv", s);

// Query: SELECT name, score FROM table WHERE score > 90 ORDER BY score DESC LIMIT 10
QueryExecutor exec;
auto plan = PlanNode::limit(10, 0,
    PlanNode::sort("score", false,
        PlanNode::filter(
            Expression::binary(ExprType::GT,
                Expression::col("score"),
                Expression::lit(Value::make_f64(90.0))),
            PlanNode::scan())));
auto result = exec.execute(*plan, table);
PrettyPrinter::print(result);
```

## Stats

| Metric | Value |
|---|---|
| Lines of Code | 6,800+ |
| Source Files | 64 |
| Test Functions | 313 |
| Test Suites | 26 |
| Modules | 12 |
| External Dependencies | 0 |

## License

MIT
