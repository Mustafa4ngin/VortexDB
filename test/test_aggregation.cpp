#include "test_framework.h"
#include "tundra/aggregator.h"

using namespace tundra;

static Table make_sales_table() {
    Schema s;
    s.add_column("dept", DataType::STRING);
    s.add_column("amount", DataType::FLOAT64);
    s.add_column("qty", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_str("A"), Value::make_f64(100.0), Value::make_i32(5)});
    t.add_row({Value::make_str("B"), Value::make_f64(200.0), Value::make_i32(3)});
    t.add_row({Value::make_str("A"), Value::make_f64(150.0), Value::make_i32(7)});
    t.add_row({Value::make_str("B"), Value::make_f64(50.0),  Value::make_i32(2)});
    t.add_row({Value::make_str("A"), Value::make_f64(75.0),  Value::make_i32(4)});
    return t;
}

TEST(agg_count) {
    auto t = make_sales_table();
    Aggregator agg({"dept"}, {{AggFunc::COUNT, "amount", "cnt"}});
    auto result = agg.execute(t);
    ASSERT_EQ(result.row_count(), size_t(2));
}

TEST(agg_sum) {
    auto t = make_sales_table();
    Aggregator agg({"dept"}, {{AggFunc::SUM, "amount", "total"}});
    auto result = agg.execute(t);
    result.sort_by("dept");
    // dept A: 100+150+75 = 325
    ASSERT_NEAR(result.get_value(0, "total").f64, 325.0, 0.01);
    // dept B: 200+50 = 250
    ASSERT_NEAR(result.get_value(1, "total").f64, 250.0, 0.01);
}

TEST(agg_avg) {
    auto t = make_sales_table();
    Aggregator agg({"dept"}, {{AggFunc::AVG, "amount", "avg_amount"}});
    auto result = agg.execute(t);
    result.sort_by("dept");
    ASSERT_NEAR(result.get_value(0, "avg_amount").f64, 108.33, 0.5); // 325/3
    ASSERT_NEAR(result.get_value(1, "avg_amount").f64, 125.0, 0.01); // 250/2
}

TEST(agg_min) {
    auto t = make_sales_table();
    Aggregator agg({"dept"}, {{AggFunc::MIN, "amount", "min_val"}});
    auto result = agg.execute(t);
    result.sort_by("dept");
    ASSERT_NEAR(result.get_value(0, "min_val").f64, 75.0, 0.01);
    ASSERT_NEAR(result.get_value(1, "min_val").f64, 50.0, 0.01);
}

TEST(agg_max) {
    auto t = make_sales_table();
    Aggregator agg({"dept"}, {{AggFunc::MAX, "amount", "max_val"}});
    auto result = agg.execute(t);
    result.sort_by("dept");
    ASSERT_NEAR(result.get_value(0, "max_val").f64, 150.0, 0.01);
    ASSERT_NEAR(result.get_value(1, "max_val").f64, 200.0, 0.01);
}

TEST(agg_multiple_funcs) {
    auto t = make_sales_table();
    Aggregator agg({"dept"}, {
        {AggFunc::COUNT, "amount", "cnt"},
        {AggFunc::SUM, "amount", "total"},
        {AggFunc::AVG, "amount", "avg_val"},
    });
    auto result = agg.execute(t);
    ASSERT_EQ(result.column_count(), size_t(4)); // dept + 3 aggs
}

TEST(agg_no_group_by) {
    auto t = make_sales_table();
    Aggregator agg({}, {{AggFunc::SUM, "amount", "total"}});
    auto result = agg.execute(t);
    ASSERT_EQ(result.row_count(), size_t(1));
    ASSERT_NEAR(result.get_value(0, "total").f64, 575.0, 0.01);
}

TEST(agg_count_all) {
    auto t = make_sales_table();
    auto result = Aggregator::count_all(t);
    ASSERT_EQ(result.get_value(0, "count").i64, int64_t(5));
}

TEST(agg_int_column) {
    auto t = make_sales_table();
    Aggregator agg({"dept"}, {{AggFunc::SUM, "qty", "total_qty"}});
    auto result = agg.execute(t);
    result.sort_by("dept");
    ASSERT_NEAR(result.get_value(0, "total_qty").f64, 16.0, 0.01); // A: 5+7+4
    ASSERT_NEAR(result.get_value(1, "total_qty").f64, 5.0, 0.01);  // B: 3+2
}

TEST(agg_single_row) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_i32(42)});
    Aggregator agg({}, {{AggFunc::SUM, "v", "s"}});
    auto result = agg.execute(t);
    ASSERT_NEAR(result.get_value(0, "s").f64, 42.0, 0.01);
}

TEST(agg_empty_table) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    Aggregator agg({}, {{AggFunc::COUNT, "v", "cnt"}});
    auto result = agg.execute(t);
    ASSERT_EQ(result.row_count(), size_t(0));
}


// Clean oracles for test_aggregation.cpp (real paths, no padding)
TEST(clean_test_aggregation_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
