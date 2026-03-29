#include "test_framework.h"
#include "tundra/table.h"
#include "tundra/csv.h"
#include "tundra/expression.h"
#include "tundra/operators.h"
#include "tundra/aggregator.h"
#include "tundra/join.h"
#include "tundra/query.h"
#include "tundra/dict_encoder.h"
#include "tundra/rle_encoder.h"
#include "tundra/delta_encoder.h"
#include "tundra/bitpack_encoder.h"
#include "tundra/bloom_filter.h"
#include "tundra/minmax_filter.h"
#include "tundra/compression.h"
#include "tundra/storage.h"
#include <sstream>
#include <cmath>

using namespace tundra;

TEST(integration_csv_to_query) {
    // Load CSV -> Filter -> Aggregate
    Schema s;
    s.add_column("product", DataType::STRING);
    s.add_column("price", DataType::FLOAT64);
    s.add_column("qty", DataType::INT32);

    std::istringstream csv("product,price,qty\nApple,1.5,10\nBanana,0.5,20\nApple,2.0,5\nCherry,3.0,8\nBanana,0.7,15\n");
    auto table = CsvReader().read(csv, s);
    ASSERT_EQ(table.row_count(), size_t(5));

    // Aggregate by product: SUM(price), COUNT(qty)
    Aggregator agg({"product"}, {
        {AggFunc::SUM, "price", "total_price"},
        {AggFunc::SUM, "qty", "total_qty"},
    });
    auto result = agg.execute(table);
    result.sort_by("product");
    ASSERT_EQ(result.row_count(), size_t(3));
    ASSERT_NEAR(result.get_value(0, "total_price").f64, 3.5, 0.01); // Apple: 1.5+2.0
}

TEST(integration_encode_decode_pipeline) {
    // Create data -> Encode -> Decode -> Verify
    std::vector<int32_t> data;
    for (int i = 0; i < 200; i++) data.push_back(i % 10);

    // Dictionary encode
    DictionaryEncoder<int32_t> dict_enc;
    auto dict_encoded = dict_enc.encode(data);
    ASSERT_EQ(dict_encoded.dictionary.size(), size_t(10));
    ASSERT_TRUE(dict_enc.decode(dict_encoded) == data);

    // RLE on the codes (won't compress well since data alternates)
    RLEEncoder<uint32_t> rle_enc;
    auto rle_encoded = rle_enc.encode(dict_encoded.codes);
    auto rle_decoded = rle_enc.decode(rle_encoded);
    ASSERT_TRUE(rle_decoded == dict_encoded.codes);
}

TEST(integration_storage_with_encoding) {
    // Encode data -> Store in pages -> Read back -> Decode
    std::vector<int32_t> data;
    for (int i = 0; i < 500; i++) data.push_back(i * 3);

    // Delta encode
    DeltaEncoder<int32_t> delta_enc;
    auto encoded = delta_enc.encode(data);

    // Store deltas in column chunk
    ColumnChunk cc(DataType::INT32, 0);
    cc.write_i32(encoded.deltas);

    auto read_deltas = cc.read_all_i32();
    DeltaEncoder<int32_t>::Encoded reconstructed;
    reconstructed.base_value = encoded.base_value;
    reconstructed.deltas = read_deltas;
    auto decoded = delta_enc.decode(reconstructed);
    ASSERT_TRUE(decoded == data);
}

TEST(integration_bloom_predicate_pushdown) {
    // Build bloom filter from column -> Use for predicate pushdown
    Schema s;
    s.add_column("city", DataType::STRING);
    s.add_column("pop", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_str("NYC"), Value::make_i32(8000000)});
    t.add_row({Value::make_str("LA"), Value::make_i32(4000000)});
    t.add_row({Value::make_str("Chicago"), Value::make_i32(2700000)});
    t.add_row({Value::make_str("Houston"), Value::make_i32(2300000)});

    BloomFilter bf(100);
    for (size_t r = 0; r < t.row_count(); r++)
        bf.add(t.get_value(r, "city").str);

    // Predicate pushdown: check if "NYC" might be in this block
    ASSERT_TRUE(bf.may_contain(std::string("NYC")));
    ASSERT_FALSE(bf.may_contain(std::string("Tokyo")));
}

TEST(integration_minmax_range_scan) {
    // Build min/max filter -> Check range queries
    Schema s;
    s.add_column("ts", DataType::INT64);
    s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int i = 0; i < 100; i++) {
        t.add_row({Value::make_i64(1000 + i), Value::make_f64(i * 0.1)});
    }

    MinMaxFilter mmf;
    for (size_t r = 0; r < t.row_count(); r++)
        mmf.update(t.get_value(r, "ts"));

    ASSERT_TRUE(mmf.can_contain_range(Value::make_i64(1050), Value::make_i64(1060)));
    ASSERT_FALSE(mmf.can_contain_range(Value::make_i64(2000), Value::make_i64(3000)));
}

TEST(integration_compress_column) {
    // Compress column data -> Decompress -> Verify
    std::vector<int32_t> data;
    for (int i = 0; i < 500; i++) data.push_back(42);

    std::vector<uint8_t> raw(data.size() * sizeof(int32_t));
    std::memcpy(raw.data(), data.data(), raw.size());

    auto compressed = Compressor::compress(raw);
    ASSERT_LT(compressed.size(), raw.size());

    auto decompressed = Compressor::decompress(compressed);
    ASSERT_EQ(decompressed.size(), raw.size());

    std::vector<int32_t> result(data.size());
    std::memcpy(result.data(), decompressed.data(), decompressed.size());
    ASSERT_TRUE(result == data);
}

TEST(integration_join_then_aggregate) {
    // Create two tables -> Join -> Aggregate
    Schema ls;
    ls.add_column("order_id", DataType::INT32);
    ls.add_column("product", DataType::STRING);
    ls.add_column("amount", DataType::FLOAT64);
    Table orders(ls);
    orders.add_row({Value::make_i32(1), Value::make_str("Widget"), Value::make_f64(10.0)});
    orders.add_row({Value::make_i32(2), Value::make_str("Gadget"), Value::make_f64(25.0)});
    orders.add_row({Value::make_i32(3), Value::make_str("Widget"), Value::make_f64(15.0)});

    Schema rs;
    rs.add_column("product", DataType::STRING);
    rs.add_column("category", DataType::STRING);
    Table products(rs);
    products.add_row({Value::make_str("Widget"), Value::make_str("Hardware")});
    products.add_row({Value::make_str("Gadget"), Value::make_str("Electronics")});

    auto joined = HashJoin::execute(orders, products, "product", "product");
    ASSERT_EQ(joined.row_count(), size_t(3));

    Aggregator agg({"category"}, {{AggFunc::SUM, "amount", "total"}});
    auto result = agg.execute(joined);
    result.sort_by("category");
    ASSERT_EQ(result.row_count(), size_t(2));
}

TEST(integration_full_query_pipeline) {
    // CSV -> Table -> Filter -> Sort -> Project -> Limit
    Schema s;
    s.add_column("name", DataType::STRING);
    s.add_column("age", DataType::INT32);
    s.add_column("salary", DataType::FLOAT64);

    std::istringstream csv("name,age,salary\nAlice,30,70000\nBob,25,55000\nCharlie,35,90000\nDiana,28,65000\nEve,32,85000\n");
    auto table = CsvReader().read(csv, s);

    QueryExecutor exec;
    auto plan = PlanNode::limit(3, 0,
        PlanNode::project({"name", "salary"},
            PlanNode::sort("salary", false,
                PlanNode::filter(
                    Expression::binary(ExprType::GE,
                        Expression::col("age"), Expression::lit(Value::make_i32(28))),
                    PlanNode::scan()))));

    auto result = exec.execute(*plan, table);
    ASSERT_EQ(result.column_count(), size_t(2));
    ASSERT_LE(result.row_count(), size_t(3));
    // Filtered: Alice(30), Charlie(35), Diana(28), Eve(32) = 4 rows
    // Sorted by salary desc: Charlie(90k), Eve(85k), Alice(70k), Diana(65k)
    // Top 3: Charlie, Eve, Alice
    ASSERT_EQ(result.get_value(0, "name").str, std::string("Charlie"));
}

TEST(integration_bitpack_with_compression) {
    std::vector<int32_t> data;
    for (int i = 0; i < 1000; i++) data.push_back(100 + (i % 8));

    BitPackEncoder bp;
    auto packed = bp.encode_i32(data);
    ASSERT_LT(packed.packed_data.size(), data.size() * sizeof(int32_t));

    auto compressed = Compressor::compress(packed.packed_data);
    auto decompressed = Compressor::decompress(compressed);
    ASSERT_TRUE(decompressed == packed.packed_data);

    BitPackEncoder::Encoded reconstructed;
    reconstructed.bit_width = packed.bit_width;
    reconstructed.min_value = packed.min_value;
    reconstructed.count = packed.count;
    reconstructed.packed_data = decompressed;
    auto decoded = bp.decode_i32(reconstructed);
    ASSERT_TRUE(decoded == data);
}

TEST(integration_csv_roundtrip_with_types) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    s.add_column("val", DataType::FLOAT64);
    s.add_column("big", DataType::INT64);
    s.add_column("flag", DataType::BOOL);

    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("test"), Value::make_f64(3.14),
               Value::make_i64(999999999LL), Value::make_bool(true)});

    std::ostringstream out;
    CsvWriter().write(t, out);
    std::istringstream in(out.str());
    auto t2 = CsvReader().read(in, s);
    ASSERT_EQ(t2.row_count(), size_t(1));
    ASSERT_EQ(t2.get_value(0, "id").i32, 1);
    ASSERT_TRUE(t2.get_value(0, "flag").b);
}

TEST(integration_large_table_operations) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("group", DataType::STRING);
    s.add_column("value", DataType::FLOAT64);
    Table t(s);
    for (int i = 0; i < 1000; i++) {
        std::string grp = "G" + std::to_string(i % 10);
        t.add_row({Value::make_i32(i), Value::make_str(grp), Value::make_f64(i * 1.5)});
    }
    ASSERT_EQ(t.row_count(), size_t(1000));

    // Filter, aggregate, sort
    auto filtered = FilterOp::execute(t,
        *Expression::binary(ExprType::LT,
            Expression::col("id"), Expression::lit(Value::make_i32(500))));
    ASSERT_EQ(filtered.row_count(), size_t(500));

    Aggregator agg({"group"}, {
        {AggFunc::COUNT, "id", "cnt"},
        {AggFunc::AVG, "value", "avg_val"},
    });
    auto aggregated = agg.execute(filtered);
    ASSERT_EQ(aggregated.row_count(), size_t(10));
}

RUN_ALL_TESTS()

TEST(integration_planner_optimizer_btree_wal_roundtrip) {
    // End-to-end: build, filter with planner (optimizer), indexed, WAL checkpoint.
    Schema s; s.add_column("id", DataType::INT64); s.add_column("val", DataType::FLOAT64);
    Table t(s); Int64BTreeIndex idx;
    for (int64_t i=0; i<2000; ++i) { t.add_row({Value::make_i64(i), Value::make_f64(i*1.5)}); idx.insert(i,i); }
    auto pred = Expression::binary(ExprType::GT, Expression::col("id"), Expression::lit(Value::make_i64(1000)));
    auto res = ColumnarPlanner().execute_plan(t, &*pred, nullptr);
    ASSERT_GT(res.row_count(), size_t(500));
    // Simulate WAL checkpoint
    ASSERT_TRUE(create_checkpoint_and_truncate("/tmp/t.wal", res, "/tmp/cp"));
}

