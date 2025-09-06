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

## License

MIT
