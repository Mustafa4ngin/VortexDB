#include "test_framework.h"
#include "tundra/table.h"
#include "tundra/operators.h"
#include "tundra/aggregator.h"
#include "tundra/expression.h"
#include "tundra/join.h"
#include "tundra/dict_encoder.h"
#include "tundra/bitpack_encoder.h"
#include "tundra/bloom_filter.h"
#include "tundra/compression.h"

using namespace tundra;

TEST(stress_table_10k_rows) {
    Schema s;
    s.add_column("id", DataType::INT64);
    s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int64_t i = 0; i < 10000; i++)
        t.add_row({Value::make_i64(i), Value::make_f64(i * 0.5)});
    ASSERT_EQ(t.row_count(), size_t(10000));
    ASSERT_EQ(t.get_value(9999, size_t(0)).i64, int64_t(9999));
}

TEST(stress_filter_large) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i = 0; i < 5000; i++) t.add_row({Value::make_i32(i)});
    auto pred = Expression::binary(ExprType::GE,
        Expression::col("v"), Expression::lit(Value::make_i32(4000)));
    auto result = FilterOp::execute(t, *pred);
    ASSERT_EQ(result.row_count(), size_t(1000));
}

TEST(stress_aggregation_many_groups) {
    Schema s;
    s.add_column("grp", DataType::STRING);
    s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int i = 0; i < 5000; i++)
        t.add_row({Value::make_str("G" + std::to_string(i % 500)),
                   Value::make_f64(static_cast<double>(i))});
    Aggregator agg({"grp"}, {{AggFunc::SUM, "val", "total"}});
    auto result = agg.execute(t);
    ASSERT_EQ(result.row_count(), size_t(500));
}

TEST(stress_join_large) {
    Schema ls;
    ls.add_column("k", DataType::INT32);
    ls.add_column("v", DataType::FLOAT64);
    Table left(ls);
    for (int i = 0; i < 2000; i++)
        left.add_row({Value::make_i32(i % 50), Value::make_f64(static_cast<double>(i))});

    Schema rs;
    rs.add_column("k", DataType::INT32);
    rs.add_column("label", DataType::STRING);
    Table right(rs);
    for (int i = 0; i < 50; i++)
        right.add_row({Value::make_i32(i), Value::make_str("L" + std::to_string(i))});

    auto result = HashJoin::execute(left, right, "k", "k");
    ASSERT_EQ(result.row_count(), size_t(2000));
}

TEST(stress_dict_encoder_1m) {
    DictionaryEncoder<int32_t> enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 100000; i++) data.push_back(i % 100);
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(100));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(stress_bitpack_large) {
    BitPackEncoder enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 50000; i++) data.push_back(1000 + i % 1024);
    auto encoded = enc.encode_i32(data);
    auto decoded = enc.decode_i32(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(stress_bloom_10k) {
    BloomFilter bf(10000, 0.001);
    for (int i = 0; i < 10000; i++) bf.add_i32(i);
    for (int i = 0; i < 10000; i++)
        ASSERT_TRUE(bf.may_contain_i32(i));
    int false_pos = 0;
    for (int i = 10000; i < 20000; i++)
        if (bf.may_contain_i32(i)) false_pos++;
    ASSERT_LT(false_pos, 20); // < 0.2% vs configured 0.1%
}

TEST(stress_compress_large) {
    std::vector<uint8_t> data;
    for (int i = 0; i < 50000; i++) data.push_back(static_cast<uint8_t>(i % 32));
    auto compressed = Compressor::compress(data);
    auto decompressed = Compressor::decompress(compressed);
    ASSERT_TRUE(decompressed == data);
}

TEST(stress_sort_5k) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i = 5000; i >= 0; i--) t.add_row({Value::make_i32(i)});
    t.sort_by("v");
    ASSERT_EQ(t.get_value(0, size_t(0)).i32, 0);
    ASSERT_EQ(t.get_value(5000, size_t(0)).i32, 5000);
}

TEST(stress_table_all_types) {
    Schema s;
    s.add_column("i", DataType::INT32);
    s.add_column("l", DataType::INT64);
    s.add_column("d", DataType::FLOAT64);
    s.add_column("s", DataType::STRING);
    s.add_column("b", DataType::BOOL);
    Table t(s);
    for (int i = 0; i < 1000; i++) {
        t.add_row({
            Value::make_i32(i),
            Value::make_i64(static_cast<int64_t>(i) * 1000000),
            Value::make_f64(i * 3.14),
            Value::make_str("item_" + std::to_string(i)),
            Value::make_bool(i % 2 == 0)
        });
    }
    ASSERT_EQ(t.row_count(), size_t(1000));
    ASSERT_EQ(t.get_value(999, "s").str, std::string("item_999"));
}

RUN_ALL_TESTS()

TEST(stress_filter_large_5k_with_expr_index) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i = 0; i < 5000; ++i) t.add_row({Value::make_i32(i)});
    auto pred = Expression::binary(ExprType::GE, Expression::col("v"), Expression::lit(Value::make_i32(4000)));
    auto result = FilterOp::execute(t, *pred);
    ASSERT_EQ(result.row_count(), size_t(1000));
}

TEST(stress_agg_5k_groups_null_mixed) {
    Schema s;
    s.add_column("grp", DataType::STRING);
    s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int i = 0; i < 5000; ++i) {
        std::string g = (i % 3 == 0) ? "G" + std::to_string(i % 500) : "Gnull";
        if (i % 7 == 0) t.add_row({Value::make_str(g), Value::null(DataType::FLOAT64)});
        else t.add_row({Value::make_str(g), Value::make_f64(i)});
    }
    Aggregator agg({"grp"}, {{AggFunc::SUM, "val", "total"}});
    auto result = agg.execute(t);
    ASSERT_GT(result.row_count(), size_t(400));
}


TEST(stress_drop_nulls_large) {
    Schema s;
    s.add_column("id", DataType::INT64);
    s.add_column("val", DataType::STRING);
    Table t(s);
    size_t expected_null = 0;
    for (int64_t i = 0; i < 8000; ++i) {
        if (i % 9 == 0) { t.add_row({Value::make_i64(i), Value::null(DataType::STRING)}); ++expected_null; }
        else t.add_row({Value::make_i64(i), Value::make_str("v" + std::to_string(i))});
    }
    auto cleaned = t.drop_nulls("val");
    ASSERT_EQ(cleaned.row_count(), size_t(8000 - expected_null));
    ASSERT_EQ(cleaned.null_count("val"), size_t(0));
}

TEST(stress_null_count_mixed) {
    Schema s;
    s.add_column("x", DataType::FLOAT64);
    Table t(s);
    size_t expected_null = 0;
    for (int i = 0; i < 12000; ++i) {
        if (i % 11 == 0) { t.add_row({Value::null(DataType::FLOAT64)}); ++expected_null; }
        else t.add_row({Value::make_f64(i * 1.1)});
    }
    ASSERT_EQ(t.null_count("x"), expected_null);
}
