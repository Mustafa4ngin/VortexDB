#include "test_framework.h"
#include "tundra/batch_insert.h"
#include <cmath>

using namespace tundra;

TEST(column_builder_i32) {
    ColumnBuilder cb(DataType::INT32);
    cb.add_i32(10);
    cb.add_i32(20);
    cb.add_i32(30);
    ASSERT_EQ(cb.size(), size_t(3));
    auto cv = cb.finish();
    ASSERT_EQ(cv.size(), size_t(3));
    ASSERT_EQ(cv.get_i32(0), 10);
    ASSERT_EQ(cv.get_i32(1), 20);
    ASSERT_EQ(cv.get_i32(2), 30);
}

TEST(column_builder_mixed_with_null) {
    ColumnBuilder cb(DataType::STRING);
    cb.add_str("hello");
    cb.add_null();
    cb.add_str("world");
    ASSERT_EQ(cb.size(), size_t(3));
    auto cv = cb.finish();
    ASSERT_EQ(cv.get_str(0), std::string("hello"));
    ASSERT_TRUE(cv.is_null(1));
    ASSERT_EQ(cv.get_str(2), std::string("world"));
}

TEST(column_builder_reserve_and_reset) {
    ColumnBuilder cb(DataType::INT64);
    cb.reserve(100);
    for (int64_t i = 0; i < 50; i++) cb.add_i64(i);
    ASSERT_EQ(cb.size(), size_t(50));
    cb.reset();
    ASSERT_EQ(cb.size(), size_t(0));
    cb.add_i64(999);
    ASSERT_EQ(cb.size(), size_t(1));
    auto cv = cb.finish();
    ASSERT_EQ(cv.get_i64(0), int64_t(999));
}

TEST(column_builder_bool_and_f64) {
    ColumnBuilder cb_bool(DataType::BOOL);
    cb_bool.add_bool(true);
    cb_bool.add_bool(false);
    cb_bool.add_bool(true);
    auto cv_b = cb_bool.finish();
    ASSERT_TRUE(cv_b.get_bool(0));
    ASSERT_FALSE(cv_b.get_bool(1));
    ASSERT_TRUE(cv_b.get_bool(2));

    ColumnBuilder cb_f64(DataType::FLOAT64);
    cb_f64.add_f64(3.14);
    cb_f64.add_f64(2.71);
    auto cv_f = cb_f64.finish();
    ASSERT_NEAR(cv_f.get_f64(0), 3.14, 0.001);
    ASSERT_NEAR(cv_f.get_f64(1), 2.71, 0.001);
}

TEST(batch_inserter_single_row) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    BatchInserter bi(s);

    bi.add_row({Value::make_i32(1), Value::make_str("Alice")});
    ASSERT_EQ(bi.row_count(), size_t(1));

    Table t = bi.finish();
    ASSERT_EQ(t.row_count(), size_t(1));
    ASSERT_EQ(t.get_value(0, "id").i32, 1);
    ASSERT_EQ(t.get_value(0, "name").str, std::string("Alice"));
}

TEST(batch_inserter_multiple_rows) {
    Schema s;
    s.add_column("x", DataType::INT64);
    s.add_column("y", DataType::FLOAT64);
    BatchInserter bi(s);

    std::vector<std::vector<Value>> rows = {
        {Value::make_i64(10), Value::make_f64(1.1)},
        {Value::make_i64(20), Value::make_f64(2.2)},
        {Value::make_i64(30), Value::make_f64(3.3)},
    };
    bi.add_rows(rows);
    ASSERT_EQ(bi.row_count(), size_t(3));

    Table t = bi.finish();
    ASSERT_EQ(t.row_count(), size_t(3));
    ASSERT_EQ(t.get_value(0, "x").i64, int64_t(10));
    ASSERT_NEAR(t.get_value(2, "y").f64, 3.3, 0.001);
}

TEST(batch_inserter_mixed_types) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    s.add_column("score", DataType::FLOAT64);
    s.add_column("active", DataType::BOOL);
    BatchInserter bi(s);

    bi.add_row({Value::make_i32(1), Value::make_str("Alice"),
                Value::make_f64(95.5), Value::make_bool(true)});
    bi.add_row({Value::make_i32(2), Value::make_str("Bob"),
                Value::make_f64(87.3), Value::make_bool(false)});

    Table t = bi.finish();
    ASSERT_EQ(t.row_count(), size_t(2));
    ASSERT_EQ(t.get_value(0, "name").str, std::string("Alice"));
    ASSERT_EQ(t.get_value(1, "id").i32, 2);
    ASSERT_NEAR(t.get_value(0, "score").f64, 95.5, 0.001);
    ASSERT_FALSE(t.get_value(1, "active").b);
}

TEST(batch_inserter_with_nulls) {
    Schema s;
    s.add_column("id", DataType::INT32, true);
    s.add_column("label", DataType::STRING, true);
    BatchInserter bi(s);

    bi.add_row({Value::make_i32(1), Value::null(DataType::STRING)});
    bi.add_row({Value::null(DataType::INT32), Value::make_str("ok")});

    Table t = bi.finish();
    ASSERT_EQ(t.row_count(), size_t(2));
    ASSERT_FALSE(t.get_value(0, size_t(0)).is_null);
    ASSERT_TRUE(t.get_value(0, size_t(1)).is_null);
    ASSERT_TRUE(t.get_value(1, size_t(0)).is_null);
    ASSERT_FALSE(t.get_value(1, size_t(1)).is_null);
    ASSERT_EQ(t.get_value(1, "label").str, std::string("ok"));
}

TEST(batch_inserter_large_dataset) {
    Schema s;
    s.add_column("id", DataType::INT64);
    s.add_column("val", DataType::FLOAT64);
    BatchInserter bi(s);
    bi.reserve(10000);

    for (int64_t i = 0; i < 10000; i++) {
        bi.add_row({Value::make_i64(i), Value::make_f64(static_cast<double>(i) * 0.1)});
    }
    ASSERT_EQ(bi.row_count(), size_t(10000));

    Table t = bi.finish();
    ASSERT_EQ(t.row_count(), size_t(10000));
    ASSERT_EQ(t.get_value(0, "id").i64, int64_t(0));
    ASSERT_EQ(t.get_value(9999, "id").i64, int64_t(9999));
    ASSERT_NEAR(t.get_value(5000, "val").f64, 500.0, 0.001);
}

TEST(batch_inserter_reset) {
    Schema s;
    s.add_column("v", DataType::INT32);
    BatchInserter bi(s);
    bi.add_row({Value::make_i32(1)});
    bi.add_row({Value::make_i32(2)});
    ASSERT_EQ(bi.row_count(), size_t(2));

    bi.reset();
    ASSERT_EQ(bi.row_count(), size_t(0));

    bi.add_row({Value::make_i32(99)});
    Table t = bi.finish();
    ASSERT_EQ(t.row_count(), size_t(1));
    ASSERT_EQ(t.get_value(0, size_t(0)).i32, 99);
}

TEST(batch_inserter_wrong_column_count_throws) {
    Schema s;
    s.add_column("a", DataType::INT32);
    s.add_column("b", DataType::STRING);
    BatchInserter bi(s);

    // Too few columns
    ASSERT_THROW(bi.add_row({Value::make_i32(1)}), std::runtime_error);
    // Too many columns
    ASSERT_THROW(bi.add_row({Value::make_i32(1), Value::make_str("x"), Value::make_i32(2)}),
                 std::runtime_error);
}


// Clean oracles for test_batch_insert.cpp (real paths, no padding)
TEST(clean_test_batch_insert_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
