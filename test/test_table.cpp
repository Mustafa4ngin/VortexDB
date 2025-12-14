#include "test_framework.h"
#include "tundra/table.h"

using namespace tundra;

TEST(column_vector_i32) {
    ColumnVector cv(DataType::INT32);
    cv.push_i32(10);
    cv.push_i32(20);
    cv.push_i32(30);
    ASSERT_EQ(cv.size(), size_t(3));
    ASSERT_EQ(cv.get_i32(0), 10);
    ASSERT_EQ(cv.get_i32(2), 30);
}

TEST(column_vector_i64) {
    ColumnVector cv(DataType::INT64);
    cv.push_i64(1000000000LL);
    ASSERT_EQ(cv.get_i64(0), 1000000000LL);
}

TEST(column_vector_f64) {
    ColumnVector cv(DataType::FLOAT64);
    cv.push_f64(3.14);
    cv.push_f64(2.71);
    ASSERT_NEAR(cv.get_f64(0), 3.14, 0.001);
    ASSERT_NEAR(cv.get_f64(1), 2.71, 0.001);
}

TEST(column_vector_string) {
    ColumnVector cv(DataType::STRING);
    cv.push_str("hello");
    cv.push_str("world");
    ASSERT_EQ(cv.get_str(0), std::string("hello"));
    ASSERT_EQ(cv.get_str(1), std::string("world"));
}

TEST(column_vector_bool) {
    ColumnVector cv(DataType::BOOL);
    cv.push_bool(true);
    cv.push_bool(false);
    ASSERT_TRUE(cv.get_bool(0));
    ASSERT_FALSE(cv.get_bool(1));
}

TEST(column_vector_null) {
    ColumnVector cv(DataType::INT32);
    cv.push_i32(1);
    cv.push_null();
    cv.push_i32(3);
    ASSERT_FALSE(cv.is_null(0));
    ASSERT_TRUE(cv.is_null(1));
    ASSERT_FALSE(cv.is_null(2));
}

TEST(column_vector_get_value) {
    ColumnVector cv(DataType::INT32);
    cv.push_i32(42);
    auto v = cv.get_value(0);
    ASSERT_EQ(v.type, DataType::INT32);
    ASSERT_EQ(v.i32, 42);
}

TEST(column_vector_push_value) {
    ColumnVector cv(DataType::STRING);
    cv.push_value(Value::make_str("test"));
    cv.push_value(Value::null(DataType::STRING));
    ASSERT_EQ(cv.size(), size_t(2));
    ASSERT_EQ(cv.get_str(0), std::string("test"));
    ASSERT_TRUE(cv.is_null(1));
}

TEST(column_vector_clear) {
    ColumnVector cv(DataType::INT32);
    cv.push_i32(1); cv.push_i32(2);
    cv.clear();
    ASSERT_TRUE(cv.empty());
}

TEST(column_vector_reserve) {
    ColumnVector cv(DataType::INT32);
    cv.reserve(1000);
    for (int i = 0; i < 1000; i++) cv.push_i32(i);
    ASSERT_EQ(cv.size(), size_t(1000));
}

TEST(table_create_empty) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    Table t(s);
    ASSERT_EQ(t.row_count(), size_t(0));
    ASSERT_EQ(t.column_count(), size_t(2));
    ASSERT_TRUE(t.empty());
}

TEST(table_add_row) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("val", DataType::FLOAT64);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_f64(1.5)});
    t.add_row({Value::make_i32(2), Value::make_f64(2.5)});
    ASSERT_EQ(t.row_count(), size_t(2));
    ASSERT_EQ(t.get_value(0, size_t(0)).i32, 1);
    ASSERT_NEAR(t.get_value(1, size_t(1)).f64, 2.5, 0.001);
}

TEST(table_get_by_name) {
    Schema s;
    s.add_column("x", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_i32(99)});
    auto v = t.get_value(0, "x");
    ASSERT_EQ(v.i32, 99);
}

TEST(table_get_row) {
    Schema s;
    s.add_column("a", DataType::INT32);
    s.add_column("b", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("one")});
    auto row = t.get_row(0);
    ASSERT_EQ(row.size(), size_t(2));
    ASSERT_EQ(row[0].i32, 1);
    ASSERT_EQ(row[1].str, std::string("one"));
}

TEST(table_project) {
    Schema s;
    s.add_column("a", DataType::INT32);
    s.add_column("b", DataType::FLOAT64);
    s.add_column("c", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_f64(2.0), Value::make_str("x")});
    t.add_row({Value::make_i32(2), Value::make_f64(3.0), Value::make_str("y")});

    auto proj = t.project({"c", "a"});
    ASSERT_EQ(proj.column_count(), size_t(2));
    ASSERT_EQ(proj.row_count(), size_t(2));
    ASSERT_EQ(proj.get_value(0, "c").str, std::string("x"));
    ASSERT_EQ(proj.get_value(1, "a").i32, 2);
}

TEST(table_slice) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i = 0; i < 10; i++)
        t.add_row({Value::make_i32(i)});
    auto sl = t.slice(3, 4);
    ASSERT_EQ(sl.row_count(), size_t(4));
    ASSERT_EQ(sl.get_value(0, size_t(0)).i32, 3);
    ASSERT_EQ(sl.get_value(3, size_t(0)).i32, 6);
}

TEST(table_sort_ascending) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_i32(30)});
    t.add_row({Value::make_i32(10)});
    t.add_row({Value::make_i32(20)});
    t.sort_by("v", true);
    ASSERT_EQ(t.get_value(0, size_t(0)).i32, 10);
    ASSERT_EQ(t.get_value(1, size_t(0)).i32, 20);
    ASSERT_EQ(t.get_value(2, size_t(0)).i32, 30);
}

TEST(table_sort_descending) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_i32(1)});
    t.add_row({Value::make_i32(3)});
    t.add_row({Value::make_i32(2)});
    t.sort_by("v", false);
    ASSERT_EQ(t.get_value(0, size_t(0)).i32, 3);
    ASSERT_EQ(t.get_value(2, size_t(0)).i32, 1);
}

TEST(table_sort_with_multiple_columns) {
    Schema s;
    s.add_column("key", DataType::INT32);
    s.add_column("val", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(3), Value::make_str("c")});
    t.add_row({Value::make_i32(1), Value::make_str("a")});
    t.add_row({Value::make_i32(2), Value::make_str("b")});
    t.sort_by("key", true);
    ASSERT_EQ(t.get_value(0, "val").str, std::string("a"));
    ASSERT_EQ(t.get_value(2, "val").str, std::string("c"));
}

TEST(table_row_mismatch_throws) {
    Schema s;
    s.add_column("a", DataType::INT32);
    Table t(s);
    bool threw = false;
    try { t.add_row({Value::make_i32(1), Value::make_i32(2)}); }
    catch (const std::runtime_error&) { threw = true; }
    ASSERT_TRUE(threw);
}

TEST(table_column_by_name) {
    Schema s;
    s.add_column("x", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_i32(5)});
    auto& col = t.column("x");
    ASSERT_EQ(col.get_i32(0), 5);
}

TEST(table_string_column) {
    Schema s;
    s.add_column("name", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_str("Alice")});
    t.add_row({Value::make_str("Bob")});
    t.add_row({Value::make_str("Charlie")});
    ASSERT_EQ(t.column("name").get_str(1), std::string("Bob"));
}

TEST(table_bool_column) {
    Schema s;
    s.add_column("flag", DataType::BOOL);
    Table t(s);
    t.add_row({Value::make_bool(true)});
    t.add_row({Value::make_bool(false)});
    ASSERT_TRUE(t.column("flag").get_bool(0));
    ASSERT_FALSE(t.column("flag").get_bool(1));
}

TEST(table_mixed_types) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    s.add_column("score", DataType::FLOAT64);
    s.add_column("active", DataType::BOOL);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("Alice"),
               Value::make_f64(95.5), Value::make_bool(true)});
    ASSERT_EQ(t.get_value(0, "id").i32, 1);
    ASSERT_EQ(t.get_value(0, "name").str, std::string("Alice"));
    ASSERT_NEAR(t.get_value(0, "score").f64, 95.5, 0.001);
    ASSERT_TRUE(t.get_value(0, "active").b);
}

TEST(table_null_values) {
    Schema s;
    s.add_column("v", DataType::INT32, true);
    Table t(s);
    t.add_row({Value::null(DataType::INT32)});
    t.add_row({Value::make_i32(42)});
    ASSERT_TRUE(t.get_value(0, size_t(0)).is_null);
    ASSERT_FALSE(t.get_value(1, size_t(0)).is_null);
}

TEST(table_large_dataset) {
    Schema s;
    s.add_column("id", DataType::INT64);
    Table t(s);
    for (int64_t i = 0; i < 10000; i++)
        t.add_row({Value::make_i64(i)});
    ASSERT_EQ(t.row_count(), size_t(10000));
    ASSERT_EQ(t.get_value(9999, size_t(0)).i64, int64_t(9999));
}

RUN_ALL_TESTS()

TEST(null_bitmap_uint8_and_count) {
    Schema s;
    s.add_column("a", DataType::INT32);
    s.add_column("b", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("x")});
    t.add_row({Value::null(DataType::INT32), Value::make_str("y")});
    t.add_row({Value::make_i32(3), Value::null(DataType::STRING)});
    t.add_row({Value::null(DataType::INT32), Value::null(DataType::STRING)});

    ASSERT_EQ(t.row_count(), size_t(4));
    ASSERT_EQ(t.column(0).null_count(), size_t(2));
    ASSERT_EQ(t.column(1).null_count(), size_t(2));
    ASSERT_TRUE(t.column(0).is_null(1));
    ASSERT_FALSE(t.column(0).is_null(0));
    // null_flags now uint8_t based
    const auto& n0 = t.column(0).null_flags();
    ASSERT_EQ(n0.size(), size_t(4));
    ASSERT_NE(n0[1], 0u);
}

TEST(null_push_and_copy_semantics) {
    Schema s;
    s.add_column("v", DataType::FLOAT64);
    ColumnVector cv(DataType::FLOAT64);
    cv.push_f64(1.0);
    cv.push_null();
    cv.push_f64(3.0);
    ASSERT_EQ(cv.null_count(), size_t(1));
    ASSERT_TRUE(cv.is_null(1));

    ColumnVector cv2(DataType::FLOAT64);
    cv2.copy_from(cv);
    ASSERT_EQ(cv2.null_count(), size_t(1));
    ASSERT_EQ(cv2.size(), size_t(3));

    ColumnVector cv3(DataType::FLOAT64);
    cv3.copy_range(cv, 1, 2);
    ASSERT_EQ(cv3.size(), size_t(2));
    ASSERT_TRUE(cv3.is_null(0));
}
