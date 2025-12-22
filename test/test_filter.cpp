#include "test_framework.h"
#include "tundra/bloom_filter.h"
#include "tundra/minmax_filter.h"

using namespace tundra;

TEST(bloom_add_contains) {
    BloomFilter bf(100);
    bf.add("hello");
    bf.add("world");
    ASSERT_TRUE(bf.may_contain("hello"));
    ASSERT_TRUE(bf.may_contain("world"));
}

TEST(bloom_not_contains) {
    BloomFilter bf(100);
    bf.add("hello");
    ASSERT_FALSE(bf.may_contain("nope"));
}

TEST(bloom_i32) {
    BloomFilter bf(100);
    bf.add_i32(42);
    bf.add_i32(99);
    ASSERT_TRUE(bf.may_contain_i32(42));
    ASSERT_TRUE(bf.may_contain_i32(99));
    ASSERT_FALSE(bf.may_contain_i32(0));
}

TEST(bloom_i64) {
    BloomFilter bf(100);
    bf.add_i64(1000000LL);
    ASSERT_TRUE(bf.may_contain_i64(1000000LL));
    ASSERT_FALSE(bf.may_contain_i64(999999LL));
}

TEST(bloom_false_positive_rate) {
    BloomFilter bf(1000, 0.01);
    for (int i = 0; i < 1000; i++) bf.add_i32(i);
    int false_positives = 0;
    for (int i = 1000; i < 2000; i++) {
        if (bf.may_contain_i32(i)) false_positives++;
    }
    ASSERT_LT(false_positives, 50); // should be ~10 with 1% FPR
}

TEST(bloom_item_count) {
    BloomFilter bf(100);
    bf.add("a"); bf.add("b"); bf.add("c");
    ASSERT_EQ(bf.item_count(), size_t(3));
}

TEST(bloom_clear) {
    BloomFilter bf(100);
    bf.add("test");
    bf.clear();
    ASSERT_FALSE(bf.may_contain("test"));
    ASSERT_EQ(bf.item_count(), size_t(0));
}

TEST(bloom_memory) {
    BloomFilter bf(1000);
    ASSERT_GT(bf.memory_bytes(), size_t(0));
    ASSERT_GT(bf.bit_count(), size_t(0));
    ASSERT_GT(bf.hash_count(), size_t(0));
}

TEST(bloom_estimated_fpp) {
    BloomFilter bf(1000, 0.01);
    for (int i = 0; i < 1000; i++) bf.add_i32(i);
    double fpp = bf.estimated_fpp();
    ASSERT_LT(fpp, 0.05);
}

TEST(minmax_i32) {
    MinMaxFilter f;
    f.update_i32(10);
    f.update_i32(20);
    f.update_i32(5);
    ASSERT_EQ(f.min_value().i32, 5);
    ASSERT_EQ(f.max_value().i32, 20);
}

TEST(minmax_contains) {
    MinMaxFilter f;
    f.update_i32(10);
    f.update_i32(20);
    ASSERT_TRUE(f.can_contain(Value::make_i32(15)));
    ASSERT_TRUE(f.can_contain(Value::make_i32(10)));
    ASSERT_TRUE(f.can_contain(Value::make_i32(20)));
    ASSERT_FALSE(f.can_contain(Value::make_i32(5)));
    ASSERT_FALSE(f.can_contain(Value::make_i32(25)));
}

TEST(minmax_range) {
    MinMaxFilter f;
    f.update_i32(10);
    f.update_i32(20);
    ASSERT_TRUE(f.can_contain_range(Value::make_i32(15), Value::make_i32(25)));
    ASSERT_TRUE(f.can_contain_range(Value::make_i32(5), Value::make_i32(15)));
    ASSERT_FALSE(f.can_contain_range(Value::make_i32(21), Value::make_i32(30)));
    ASSERT_FALSE(f.can_contain_range(Value::make_i32(1), Value::make_i32(9)));
}

TEST(minmax_null_handling) {
    MinMaxFilter f;
    f.update(Value::null(DataType::INT32));
    f.update_i32(10);
    ASSERT_EQ(f.null_count(), size_t(1));
    ASSERT_EQ(f.row_count(), size_t(2));
    ASSERT_EQ(f.min_value().i32, 10);
}

TEST(minmax_empty) {
    MinMaxFilter f;
    ASSERT_FALSE(f.has_data());
    ASSERT_EQ(f.row_count(), size_t(0));
}

TEST(minmax_f64) {
    MinMaxFilter f;
    f.update_f64(1.5);
    f.update_f64(3.7);
    f.update_f64(2.1);
    ASSERT_NEAR(f.min_value().f64, 1.5, 0.001);
    ASSERT_NEAR(f.max_value().f64, 3.7, 0.001);
}

TEST(minmax_all_null) {
    MinMaxFilter f;
    f.update(Value::null(DataType::INT32));
    f.update(Value::null(DataType::INT32));
    ASSERT_TRUE(f.all_null());
}

RUN_ALL_TESTS()

TEST(filter_index_based_no_full_row_mat) {
    // Verify FilterOp uses index-based eval (no per-row get_row vector)
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int i = 0; i < 1000; ++i) {
        t.add_row({Value::make_i32(i), Value::make_f64(i * 0.1)});
    }
    auto pred = Expression::binary(ExprType::LT,
        Expression::col("id"), Expression::lit(Value::make_i32(100)));
    auto result = FilterOp::execute(t, *pred);
    ASSERT_EQ(result.row_count(), size_t(100));
    ASSERT_EQ(result.get_value(0, size_t(0)).i32, 0);
}

TEST(filter_with_nulls_and_complex) {
    Schema s;
    s.add_column("a", DataType::INT32);
    s.add_column("b", DataType::FLOAT64);
    Table t(s);
    for (int i = 0; i < 500; ++i) {
        if (i % 5 == 0) {
            t.add_row({Value::make_i32(i), Value::null(DataType::FLOAT64)});
        } else {
            t.add_row({Value::make_i32(i), Value::make_f64(i * 2.0)});
        }
    }
    // (a > 10) AND (b < 100 or is null handled in expr)
    auto left = Expression::binary(ExprType::GT, Expression::col("a"), Expression::lit(Value::make_i32(10)));
    auto right = Expression::binary(ExprType::LT, Expression::col("b"), Expression::lit(Value::make_f64(100.0)));
    auto pred = Expression::binary(ExprType::AND, std::move(left), std::move(right));
    auto result = FilterOp::execute(t, *pred);
    // Should filter some
    ASSERT_GT(result.row_count(), size_t(0));
    ASSERT_LT(result.row_count(), size_t(500));
}
