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
#include "tundra/btree.h"
#include "tundra/hash_index.h"
#include "tundra/vectorized.h"
#include "tundra/top_n.h"
#include "tundra/window.h"
#include "tundra/zone_map.h"
#include "tundra/sql_executor.h"
#include "tundra/batch_insert.h"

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
    bench_encoding(50000);

    std::cout << "\n[Compression]\n";
    bench_compression(50000);

    std::cout << "\n[Bloom Filter]\n";
    bench_bloom(50000);

    size_t table_size = 50000;
    std::cout << "\n[Table Operations] (n=" << table_size << ")\n";
    auto bench_table = make_bench_table(table_size);

    bench_filter(bench_table);
    bench_aggregation(bench_table);
    bench_sort(bench_table);

    std::cout << "\n[Join]\n";
    bench_join(10000);

    // B-Tree index benchmarks
    std::cout << "\n[B-Tree Index]\n";
    {
        BTree<int32_t, size_t> btree;
        Timer t;
        t.start();
        for (size_t i = 0; i < table_size; ++i)
            btree.insert(static_cast<int32_t>(i), i);
        t.stop();
        std::cout << "  B-Tree insert " << table_size << " entries: "
                  << t.elapsed_ms() << " ms (height: " << btree.height() << ")\n";

        t.reset(); t.start();
        int found = 0;
        for (size_t i = 0; i < table_size; ++i)
            if (btree.search(static_cast<int32_t>(i))) found++;
        t.stop();
        std::cout << "  B-Tree lookup " << table_size << " entries: "
                  << t.elapsed_ms() << " ms (found: " << found << ")\n";

        t.reset(); t.start();
        auto range = btree.range_scan(1000, 2000);
        t.stop();
        std::cout << "  B-Tree range scan [1000,2000]: "
                  << t.elapsed_ms() << " ms (results: " << range.size() << ")\n";
    }

    // Hash index benchmarks
    std::cout << "\n[Hash Index]\n";
    {
        HashIndex<int32_t, size_t> hash_idx(table_size * 2);
        Timer t;
        t.start();
        for (size_t i = 0; i < table_size; ++i)
            hash_idx.insert(static_cast<int32_t>(i), i);
        t.stop();
        std::cout << "  Hash insert " << table_size << " entries: "
                  << t.elapsed_ms() << " ms (load: "
                  << hash_idx.load_factor() << ")\n";

        t.reset(); t.start();
        int found = 0;
        for (size_t i = 0; i < table_size; ++i)
            if (hash_idx.find(static_cast<int32_t>(i))) found++;
        t.stop();
        std::cout << "  Hash lookup " << table_size << " entries: "
                  << t.elapsed_ms() << " ms (found: " << found << ")\n";
    }

    // Vectorized filter benchmarks
    std::cout << "\n[Vectorized Execution]\n";
    {
        Timer t;
        t.start();
        auto sel = VectorizedFilter::eval_gt_f64(bench_table.column(2), 50000.0);
        auto result = VectorizedFilter::apply(bench_table, sel);
        t.stop();
        std::cout << "  Vectorized filter " << table_size << " rows (value > 50000): "
                  << t.elapsed_ms() << " ms -> " << result.row_count() << " rows\n";

        t.reset(); t.start();
        auto sum = VectorizedAgg::sum_f64(bench_table.column(2));
        t.stop();
        std::cout << "  Vectorized sum_f64 " << table_size << " values: "
                  << t.elapsed_ms() << " ms (sum: " << sum << ")\n";
    }

    // Top-N benchmark
    std::cout << "\n[Top-N]\n";
    {
        Timer t;
        t.start();
        auto top = TopN::execute(bench_table, "value", true, 10);
        t.stop();
        std::cout << "  Top-10 from " << table_size << " rows: "
                  << t.elapsed_ms() << " ms\n";
    }

    // Zone map benchmark
    std::cout << "\n[Zone Map]\n";
    {
        ZoneMap zm(4096);
        Timer t;
        t.start();
        zm.build(bench_table.column(0));
        t.stop();
        std::cout << "  Zone map build " << table_size << " rows: "
                  << t.elapsed_ms() << " ms (" << zm.zone_count() << " zones)\n";

        t.reset(); t.start();
        auto zones = zm.prune_range(Value::make_i32(1000), Value::make_i32(2000));
        t.stop();
        std::cout << "  Zone map prune range: "
                  << t.elapsed_ms() << " ms (" << zones.size() << " surviving zones)\n";
    }

    // Batch insert benchmark
    std::cout << "\n[Batch Insert]\n";
    {
        Schema s;
        s.add_column("x", DataType::INT32);
        s.add_column("y", DataType::FLOAT64);
        Timer t;
        t.start();
        BatchInserter bi(s);
        size_t bi_size = 10000;
        bi.reserve(bi_size);
        for (size_t i = 0; i < bi_size; ++i) {
            bi.add_row({Value::make_i32(static_cast<int32_t>(i)),
                        Value::make_f64(static_cast<double>(i))});
        }
        auto tbl = bi.finish();
        t.stop();
        std::cout << "  Batch insert " << bi_size << " rows: "
                  << t.elapsed_ms() << " ms\n";
    }

    // SQL executor benchmark
    std::cout << "\n[SQL Executor]\n";
    {
        SqlExecutor exec;
        exec.register_table("bench", bench_table);
        Timer t;
        t.start();
        auto r = exec.execute("SELECT * FROM bench LIMIT 100");
        t.stop();
        std::cout << "  SQL SELECT * LIMIT 100: " << t.elapsed_ms() << " ms\n";
    }

    std::cout << "\n=== Done ===\n";
    return 0;
}
