#include <iostream>
#include <vector>
#include <string>
#include <cstdlib>
#include "tundra/table.h"
#include "tundra/timer.h"
#include "tundra/dict_encoder.h"
#include "tundra/rle_encoder.h"
#include "tundra/delta_encoder.h"
#include "tundra/bitpack_encoder.h"
#include "tundra/compression.h"
#include "tundra/bloom_filter.h"
#include "tundra/storage.h"
#include "tundra/expression.h"
#include "tundra/operators.h"
#include "tundra/aggregator.h"
#include "tundra/join.h"
#include "tundra/query.h"

using namespace tundra;

static Table make_bench_table(size_t rows) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("group", DataType::STRING);
    s.add_column("value", DataType::FLOAT64);
    s.add_column("count", DataType::INT64);
    Table t(s);
    for (size_t i = 0; i < rows; ++i) {
        std::string grp = "G" + std::to_string(i % 100);
        t.add_row({
            Value::make_i32(static_cast<int32_t>(i)),
            Value::make_str(grp),
            Value::make_f64(static_cast<double>(i) * 1.5),
            Value::make_i64(static_cast<int64_t>(i) * 10),
        });
    }
    return t;
}

static void bench_encoding(size_t n) {
    std::vector<int32_t> data;
    for (size_t i = 0; i < n; i++) data.push_back(static_cast<int32_t>(i % 256));

    {
        Timer t;
        t.start();
        DictionaryEncoder<int32_t> enc;
        auto encoded = enc.encode(data);
        enc.decode(encoded);
        t.stop();
        std::cout << "  Dictionary encode/decode " << n << " values: "
                  << t.elapsed_ms() << " ms (dict size: " << encoded.dictionary.size() << ")\n";
    }
    {
        Timer t;
        t.start();
        RLEEncoder<int32_t> enc;
        auto encoded = enc.encode(data);
        enc.decode(encoded);
        t.stop();
        std::cout << "  RLE encode/decode " << n << " values: "
                  << t.elapsed_ms() << " ms (runs: " << encoded.runs.size() << ")\n";
    }
    {
        Timer t;
        t.start();
        DeltaEncoder<int32_t> enc;
        auto encoded = enc.encode(data);
        enc.decode(encoded);
        t.stop();
        std::cout << "  Delta encode/decode " << n << " values: "
                  << t.elapsed_ms() << " ms\n";
    }
    {
        Timer t;
        t.start();
        BitPackEncoder enc;
        auto encoded = enc.encode_i32(data);
        enc.decode_i32(encoded);
        t.stop();
        std::cout << "  BitPack encode/decode " << n << " values: "
                  << t.elapsed_ms() << " ms (bit_width: " << (int)encoded.bit_width << ")\n";
    }
}

static void bench_compression(size_t n) {
    std::vector<uint8_t> data;
    for (size_t i = 0; i < n; i++) data.push_back(static_cast<uint8_t>(i % 64));

    Timer t;
    t.start();
    auto compressed = Compressor::compress(data);
    auto decompressed = Compressor::decompress(compressed);
    t.stop();
    double ratio = static_cast<double>(data.size()) / compressed.size();
    std::cout << "  LZ compress/decompress " << n << " bytes: "
              << t.elapsed_ms() << " ms (ratio: " << ratio << "x)\n";
}

static void bench_bloom(size_t n) {
    BloomFilter bf(n);
    Timer t;
    t.start();
    for (size_t i = 0; i < n; i++) bf.add_i32(static_cast<int32_t>(i));
    t.stop();
    std::cout << "  Bloom insert " << n << " items: " << t.elapsed_ms() << " ms\n";

    t.reset();
    t.start();
    int hits = 0;
    for (size_t i = 0; i < n; i++) {
        if (bf.may_contain_i32(static_cast<int32_t>(i))) hits++;
    }
    t.stop();
    std::cout << "  Bloom lookup " << n << " items: " << t.elapsed_ms()
              << " ms (hits: " << hits << ")\n";
}

static void bench_filter(const Table& t) {
    Timer timer;
    timer.start();
    auto pred = Expression::binary(ExprType::GT,
        Expression::col("value"), Expression::lit(Value::make_f64(50000.0)));
    auto result = FilterOp::execute(t, *pred);
    timer.stop();
    std::cout << "  Filter " << t.row_count() << " rows (value > 50000): "
              << timer.elapsed_ms() << " ms → " << result.row_count() << " rows\n";
}

static void bench_aggregation(const Table& t) {
    Timer timer;
    timer.start();
    Aggregator agg({"group"}, {
        {AggFunc::COUNT, "id", "cnt"},
        {AggFunc::SUM, "value", "total"},
        {AggFunc::AVG, "value", "avg_val"},
    });
    auto result = agg.execute(t);
    timer.stop();
    std::cout << "  Aggregate " << t.row_count() << " rows by group (COUNT+SUM+AVG): "
              << timer.elapsed_ms() << " ms → " << result.row_count() << " groups\n";
}

static void bench_sort(const Table& t) {
    Table copy(t.schema());
    for (size_t r = 0; r < t.row_count(); r++) copy.add_row(t.get_row(r));
    Timer timer;
    timer.start();
    copy.sort_by("value");
    timer.stop();
    std::cout << "  Sort " << t.row_count() << " rows by value: "
              << timer.elapsed_ms() << " ms\n";
}

static void bench_join(size_t n) {
    Schema ls;
    ls.add_column("k", DataType::INT32);
    ls.add_column("v", DataType::FLOAT64);
    Table left(ls);
    for (size_t i = 0; i < n; i++)
        left.add_row({Value::make_i32(static_cast<int32_t>(i % 100)),
                      Value::make_f64(static_cast<double>(i))});

    Schema rs;
    rs.add_column("k", DataType::INT32);
    rs.add_column("label", DataType::STRING);
    Table right(rs);
    for (int i = 0; i < 100; i++)
        right.add_row({Value::make_i32(i), Value::make_str("L" + std::to_string(i))});

    Timer timer;
    timer.start();
    auto result = HashJoin::execute(left, right, "k", "k");
    timer.stop();
    std::cout << "  Hash join " << n << " x 100 rows: "
              << timer.elapsed_ms() << " ms → " << result.row_count() << " rows\n";
}

int main() {
    std::cout << "=== TundraDB Benchmark Suite ===\n\n";

    std::cout << "[Encoding]\n";
    bench_encoding(100000);

    std::cout << "\n[Compression]\n";
    bench_compression(100000);

    std::cout << "\n[Bloom Filter]\n";
    bench_bloom(100000);

    size_t table_size = 100000;
    std::cout << "\n[Table Operations] (n=" << table_size << ")\n";
    auto bench_table = make_bench_table(table_size);

    bench_filter(bench_table);
    bench_aggregation(bench_table);
    bench_sort(bench_table);

    std::cout << "\n[Join]\n";
    bench_join(10000);

    std::cout << "\n=== Done ===\n";
    return 0;
}
