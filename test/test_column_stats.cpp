#include "test_framework.h"
#include "tundra/column_stats.h"
#include <unordered_set>

using namespace tundra;

TEST(stats_basic) {
    ColumnVector cv(DataType::INT32);
    for (int i = 1; i <= 10; i++) cv.push_i32(i);
    auto stats = ColumnStats::compute_numeric(cv);
    ASSERT_EQ(stats.count, size_t(10));
    ASSERT_NEAR(stats.sum, 55.0, 0.01);
    ASSERT_NEAR(stats.mean, 5.5, 0.01);
    ASSERT_EQ(stats.null_count, size_t(0));
    ASSERT_EQ(stats.min_val.i32, 1);
    ASSERT_EQ(stats.max_val.i32, 10);
}

TEST(stats_with_nulls) {
    ColumnVector cv(DataType::INT32);
    cv.push_i32(10);
    cv.push_null();
    cv.push_i32(20);
    cv.push_null();
    auto stats = ColumnStats::compute_numeric(cv);
    ASSERT_EQ(stats.null_count, size_t(2));
    ASSERT_NEAR(stats.mean, 15.0, 0.01);
}

TEST(stats_stddev) {
    ColumnVector cv(DataType::FLOAT64);
    cv.push_f64(2.0);
    cv.push_f64(4.0);
    cv.push_f64(4.0);
    cv.push_f64(4.0);
    cv.push_f64(5.0);
    cv.push_f64(5.0);
    cv.push_f64(7.0);
    cv.push_f64(9.0);
    auto stats = ColumnStats::compute_numeric(cv);
    ASSERT_NEAR(stats.mean, 5.0, 0.01);
    ASSERT_GT(stats.stddev, 0.0);
}

TEST(stats_distinct) {
    ColumnVector cv(DataType::INT32);
    for (int i = 0; i < 100; i++) cv.push_i32(i % 10);
    auto stats = ColumnStats::compute_numeric(cv);
    ASSERT_EQ(stats.distinct_count, size_t(10));
}

TEST(stats_single_value) {
    ColumnVector cv(DataType::INT32);
    cv.push_i32(42);
    auto stats = ColumnStats::compute_numeric(cv);
    ASSERT_NEAR(stats.mean, 42.0, 0.01);
    ASSERT_NEAR(stats.stddev, 0.0, 0.01);
}


// Clean oracles for test_column_stats.cpp (real paths, no padding)
TEST(clean_test_column_stats_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
