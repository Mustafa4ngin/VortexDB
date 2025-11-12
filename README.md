# TundraDB

A high-performance embedded columnar analytics engine written in C++17.

TundraDB is designed for analytical (OLAP) workloads where data is stored column-by-column
rather than row-by-row. This layout enables vectorized processing, aggressive encoding,
and predicate pushdown — making analytical queries over large datasets significantly faster
than traditional row-oriented storage.

## Features

### Storage & Durability
- **Columnar Storage**: Data stored column-by-column for cache-friendly sequential scans
- **Adaptive Encoding**: Dictionary, RLE, Delta, and Bit-Pack encoders auto-selected per column
- **Block Compression**: Hash-based LZ77 compressor with varint encoding (~60x ratio)
- **Write-Ahead Log (WAL)**: Durable transaction logging with CRC32 integrity
- **Buffer Pool**: LRU page cache with move semantics for zero-copy eviction
- **Zone Maps**: Per-page min/max metadata for scan pruning

### Query Engine
- **SQL Parser**: Full recursive-descent parser with SELECT, WHERE, JOIN, GROUP BY, ORDER BY
- **SQL Executor**: End-to-end SQL query execution pipeline
- **Predicate Pushdown**: Bloom filters and zone maps skip irrelevant data blocks
- **Vectorized Execution**: Typed array evaluation without Value materialization (~96 bytes/elem saved)
- **Top-N Optimization**: Heap-based LIMIT without full sort (O(N log K) vs O(N log N))
- **Window Functions**: ROW_NUMBER, RANK, DENSE_RANK, LEAD, LAG, running SUM/AVG/COUNT
- **EXPLAIN**: Human-readable query plan printer with estimated costs

### Analytics & Processing
- **Hash Aggregation**: GROUP BY with COUNT, SUM, AVG, MIN, MAX
- **Join Algorithms**: Hash join for equi-joins, sort-merge join for sorted data
- **Semi/Anti Join**: Existence-based join variants
- **Set Operations**: UNION, INTERSECT, EXCEPT with dedup
- **DISTINCT**: Hash-based row deduplication
- **Pivot/Unpivot**: Table reshaping operations
- **String Functions**: UPPER, LOWER, LENGTH, SUBSTR, CONCAT, TRIM, CONTAINS

### Indexing
- **B-Tree Index**: Balanced tree with insert, delete, range scan, O(log N) lookups
- **Hash Index**: Robin Hood open-addressing with O(1) amortized lookups
- **Index Manager**: Create/drop indexes on any column, index-accelerated queries

### Infrastructure
- **Catalog**: Thread-safe table metadata registry with binary serialization
- **Batch Insert**: Column builders for efficient bulk data loading
- **Parallel Scan**: Multi-threaded filter and aggregation with automatic partitioning
- **Sampling**: Reservoir and Bernoulli sampling for approximate queries
- **Histograms**: Equi-width and equi-depth histograms for selectivity estimation
- **CSV I/O**: RFC 4180 CSV reader/writer with schema support
- **Zero External Dependencies**: Pure C++17, no third-party libraries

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

## Interactive CLI

```bash
./tundra_cli
tundra> load data.csv mydata
tundra> SELECT * FROM mydata WHERE score > 90 ORDER BY score DESC LIMIT 10
tundra> stats score
tundra> tables
```

## Project Structure

```
include/tundra/    — Public headers (30+ modules)
src/               — Core implementation files
test/              — Unit and integration tests (500+ test functions)
bench/             — Comprehensive benchmark suite
environment/       — Dockerfile for reproducible builds
```

## Architecture

```
                        ┌─────────────────────────────────────────────┐
                        │              SQL Frontend                   │
                        │  Tokenizer → Parser → AST → SQL Executor   │
                        └─────────────────┬───────────────────────────┘
                                          │
                        ┌─────────────────▼───────────────────────────┐
                        │           Query Planner                     │
                        │  EXPLAIN │ Predicate Pushdown │ Top-N      │
                        └─────────────────┬───────────────────────────┘
                                          │
            ┌─────────────────────────────▼────────────────────────────┐
            │                  Execution Engine                        │
            │  Vectorized Filter │ Parallel Scan │ Window Functions    │
            │  Hash Aggregate │ Hash/Merge Join │ Sort │ Project      │
            └──────────┬──────────────────────────────┬───────────────┘
                       │                              │
         ┌─────────────▼──────────┐     ┌─────────────▼──────────┐
         │     Index Layer        │     │    Storage Layer        │
         │  B-Tree │ Hash Index   │     │  Pages │ Segments       │
         │  Index Manager         │     │  Buffer Pool │ WAL      │
         └────────────────────────┘     │  Zone Maps │ Bloom      │
                                        └────────────────────────┘
                                                    │
                                        ┌───────────▼────────────┐
                                        │   Encoding Layer       │
                                        │  Dict │ RLE │ Delta    │
                                        │  BitPack │ LZ Compress │
                                        └────────────────────────┘
```

## Modules

| Category | Module | Description |
|---|---|---|
| **Core** | types, schema, table | Data types, columnar storage, Value |
| **Storage** | storage, segment, wal, catalog | Pages, WAL, metadata registry |
| **Encoding** | dict, rle, delta, bitpack | Column-specific encoding strategies |
| **Compression** | compression | Hash-based LZ77 with varint codec |
| **Indexing** | btree, hash_index, index_manager | B-Tree, Robin Hood hash, index lifecycle |
| **Query** | expression, operators, query | Plan nodes, filter/sort/project/limit |
| **Aggregation** | aggregator, window | GROUP BY, window functions |
| **Join** | join, semijoin, set_ops | Hash/merge join, semi/anti join, UNION/INTERSECT |
| **SQL** | tokenizer, parser, sql_executor | SQL parsing and execution pipeline |
| **Optimization** | predicate_pushdown, top_n, vectorized, zone_map | Query optimization strategies |
| **Analytics** | column_stats, histogram, sampling | Statistics, histograms, sampling |
| **Utility** | hash, crc32, bloom_filter, bitvector, timer | Infrastructure utilities |
| **I/O** | csv, batch_insert, pretty_print | Data loading and display |

## Example

```cpp
#include "tundra/tundra.h"
using namespace tundra;

// Method 1: SQL queries
SqlExecutor sql;
Schema s;
s.add_column("name", DataType::STRING);
s.add_column("score", DataType::FLOAT64);
sql.register_table("students", CsvReader().read_file("data.csv", s));

auto result = sql.execute("SELECT name, AVG(score) FROM students GROUP BY name ORDER BY AVG(score) DESC LIMIT 10");
PrettyPrinter::print(result);

// Method 2: Programmatic query plan
auto plan = PlanNode::limit(10, 0,
    PlanNode::sort("score", false,
        PlanNode::filter(
            Expression::binary(ExprType::GT,
                Expression::col("score"),
                Expression::lit(Value::make_f64(90.0))),
            PlanNode::scan())));
QueryExecutor exec;
auto result2 = exec.execute(*plan, sql.get_table("students"));

// Method 3: Vectorized execution
auto sel = VectorizedFilter::eval_gt_f64(table.column(1), 90.0);
auto filtered = VectorizedFilter::apply(table, sel);
double avg = VectorizedAgg::avg_f64(filtered.column(1));
```

## Stats

| Metric | Value |
|---|---|
| Lines of Code | 14,000+ |
| Source Files | 97 |
| Test Functions | 515+ |
| Test Suites | 43 |
| Modules | 30+ |
| External Dependencies | 0 |

## License

MIT
