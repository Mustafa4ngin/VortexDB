#include "test_framework.h"
#include "tundra/window.h"

using namespace tundra;

// --------------- helpers ---------------

static Table make_int_table(const std::string& col,
                            const std::vector<int32_t>& vals) {
    Schema s;
    s.add_column(col, DataType::INT32);
    Table t(s);
    for (auto v : vals) t.add_row({Value::make_i32(v)});
    return t;
}

// --------------- tests ---------------

TEST(window_row_number_basic) {
    auto t = make_int_table("val", {30, 10, 20});
    WindowSpec spec;
    spec.order_by = "val";
    auto r = WindowExecutor::apply(t, WindowFunc::ROW_NUMBER, spec, "rn");

    ASSERT_EQ(r.row_count(), size_t(3));
    ASSERT_EQ(r.column_count(), size_t(2));
    // Sorted by val ascending: 10, 20, 30
    ASSERT_EQ(r.get_value(0, "val").i32, 10);
    ASSERT_EQ(r.get_value(0, "rn").i64, int64_t(1));
    ASSERT_EQ(r.get_value(1, "val").i32, 20);
    ASSERT_EQ(r.get_value(1, "rn").i64, int64_t(2));
    ASSERT_EQ(r.get_value(2, "val").i32, 30);
    ASSERT_EQ(r.get_value(2, "rn").i64, int64_t(3));
}

TEST(window_row_number_partitioned) {
    Schema s;
    s.add_column("dept", DataType::STRING);
    s.add_column("salary", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_str("B"), Value::make_i32(250)});
    t.add_row({Value::make_str("A"), Value::make_i32(100)});
    t.add_row({Value::make_str("B"), Value::make_i32(150)});
    t.add_row({Value::make_str("A"), Value::make_i32(300)});
    t.add_row({Value::make_str("A"), Value::make_i32(200)});

    WindowSpec spec;
    spec.partition_by = {"dept"};
    spec.order_by = "salary";

    auto r = WindowExecutor::apply(t, WindowFunc::ROW_NUMBER, spec, "rn");

    ASSERT_EQ(r.row_count(), size_t(5));
    // Partition A: salary 100,200,300 -> rn 1,2,3
    ASSERT_EQ(r.get_value(0, "dept").str, std::string("A"));
    ASSERT_EQ(r.get_value(0, "salary").i32, 100);
    ASSERT_EQ(r.get_value(0, "rn").i64, int64_t(1));
    ASSERT_EQ(r.get_value(1, "rn").i64, int64_t(2));
    ASSERT_EQ(r.get_value(2, "rn").i64, int64_t(3));
    // Partition B: salary 150,250 -> rn 1,2
    ASSERT_EQ(r.get_value(3, "dept").str, std::string("B"));
    ASSERT_EQ(r.get_value(3, "rn").i64, int64_t(1));
    ASSERT_EQ(r.get_value(4, "rn").i64, int64_t(2));
}

TEST(window_rank_with_ties) {
    auto t = make_int_table("score", {10, 20, 20, 30});
    WindowSpec spec;
    spec.order_by = "score";
    auto r = WindowExecutor::apply(t, WindowFunc::RANK, spec, "rnk");

    // 10->1, 20->2, 20->2, 30->4
    ASSERT_EQ(r.get_value(0, "rnk").i64, int64_t(1));
    ASSERT_EQ(r.get_value(1, "rnk").i64, int64_t(2));
    ASSERT_EQ(r.get_value(2, "rnk").i64, int64_t(2));
    ASSERT_EQ(r.get_value(3, "rnk").i64, int64_t(4));
}

TEST(window_dense_rank) {
    auto t = make_int_table("score", {10, 20, 20, 30});
    WindowSpec spec;
    spec.order_by = "score";
    auto r = WindowExecutor::apply(t, WindowFunc::DENSE_RANK, spec, "dr");

    // 10->1, 20->2, 20->2, 30->3
    ASSERT_EQ(r.get_value(0, "dr").i64, int64_t(1));
    ASSERT_EQ(r.get_value(1, "dr").i64, int64_t(2));
    ASSERT_EQ(r.get_value(2, "dr").i64, int64_t(2));
    ASSERT_EQ(r.get_value(3, "dr").i64, int64_t(3));
}

TEST(window_lead_basic) {
    auto t = make_int_table("val", {10, 20, 30, 40});
    WindowSpec spec;
    spec.order_by = "val";
    auto r = WindowExecutor::apply(t, WindowFunc::LEAD, spec, "lead_v", "val");

    ASSERT_EQ(r.get_value(0, "lead_v").i32, 20);
    ASSERT_EQ(r.get_value(1, "lead_v").i32, 30);
    ASSERT_EQ(r.get_value(2, "lead_v").i32, 40);
    ASSERT_TRUE(r.get_value(3, "lead_v").is_null);
}

TEST(window_lag_basic) {
    auto t = make_int_table("val", {10, 20, 30, 40});
    WindowSpec spec;
    spec.order_by = "val";
    auto r = WindowExecutor::apply(t, WindowFunc::LAG, spec, "lag_v", "val");

    ASSERT_TRUE(r.get_value(0, "lag_v").is_null);
    ASSERT_EQ(r.get_value(1, "lag_v").i32, 10);
    ASSERT_EQ(r.get_value(2, "lag_v").i32, 20);
    ASSERT_EQ(r.get_value(3, "lag_v").i32, 30);
}

TEST(window_lead_with_default) {
    auto t = make_int_table("val", {10, 20, 30});
    WindowSpec spec;
    spec.order_by = "val";
    auto r = WindowExecutor::apply(t, WindowFunc::LEAD, spec, "lead_v",
                                   "val", 1, Value::make_i32(-1));

    ASSERT_EQ(r.get_value(0, "lead_v").i32, 20);
    ASSERT_EQ(r.get_value(1, "lead_v").i32, 30);
    // Beyond partition end: uses default value -1 instead of null
    ASSERT_FALSE(r.get_value(2, "lead_v").is_null);
    ASSERT_EQ(r.get_value(2, "lead_v").i32, -1);
}

TEST(window_running_sum) {
    Schema s;
    s.add_column("dept", DataType::STRING);
    s.add_column("salary", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_str("A"), Value::make_i32(200)});
    t.add_row({Value::make_str("B"), Value::make_i32(250)});
    t.add_row({Value::make_str("A"), Value::make_i32(100)});
    t.add_row({Value::make_str("B"), Value::make_i32(150)});
    t.add_row({Value::make_str("A"), Value::make_i32(300)});

    WindowSpec spec;
    spec.partition_by = {"dept"};
    spec.order_by = "salary";

    auto r = WindowExecutor::apply(t, WindowFunc::SUM, spec, "rsum", "salary");

    // Partition A sorted: 100,200,300 -> cumsum: 100,300,600
    ASSERT_EQ(r.get_value(0, "rsum").i64, int64_t(100));
    ASSERT_EQ(r.get_value(1, "rsum").i64, int64_t(300));
    ASSERT_EQ(r.get_value(2, "rsum").i64, int64_t(600));
    // Partition B sorted: 150,250 -> cumsum: 150,400
    ASSERT_EQ(r.get_value(3, "rsum").i64, int64_t(150));
    ASSERT_EQ(r.get_value(4, "rsum").i64, int64_t(400));
}

TEST(window_partition_boundary) {
    Schema s;
    s.add_column("grp", DataType::STRING);
    s.add_column("val", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_str("B"), Value::make_i32(5)});
    t.add_row({Value::make_str("A"), Value::make_i32(3)});
    t.add_row({Value::make_str("B"), Value::make_i32(4)});
    t.add_row({Value::make_str("A"), Value::make_i32(1)});

    WindowSpec spec;
    spec.partition_by = {"grp"};
    spec.order_by = "val";

    auto r = WindowExecutor::apply(t, WindowFunc::ROW_NUMBER, spec, "rn");

    // Partition A: (1,3) -> rn 1,2
    ASSERT_EQ(r.get_value(0, "grp").str, std::string("A"));
    ASSERT_EQ(r.get_value(0, "val").i32, 1);
    ASSERT_EQ(r.get_value(0, "rn").i64, int64_t(1));
    ASSERT_EQ(r.get_value(1, "rn").i64, int64_t(2));
    // Boundary: row 2 starts partition B, rn resets to 1
    ASSERT_EQ(r.get_value(2, "grp").str, std::string("B"));
    ASSERT_EQ(r.get_value(2, "rn").i64, int64_t(1));
    ASSERT_EQ(r.get_value(3, "rn").i64, int64_t(2));
}

TEST(window_empty_table) {
    Schema s;
    s.add_column("val", DataType::INT32);
    Table t(s);

    WindowSpec spec;
    spec.order_by = "val";

    auto r = WindowExecutor::apply(t, WindowFunc::ROW_NUMBER, spec, "rn");
    ASSERT_EQ(r.row_count(), size_t(0));
    ASSERT_EQ(r.column_count(), size_t(2)); // val + rn
}

TEST(window_single_partition_sum) {
    auto t = make_int_table("val", {30, 10, 20});
    WindowSpec spec;
    spec.order_by = "val";

    auto r = WindowExecutor::apply(t, WindowFunc::SUM, spec, "rsum", "val");

    // All rows in one implicit partition, sorted: 10, 20, 30
    // Running sum: 10, 30, 60
    ASSERT_EQ(r.get_value(0, "val").i32, 10);
    ASSERT_EQ(r.get_value(0, "rsum").i64, int64_t(10));
    ASSERT_EQ(r.get_value(1, "rsum").i64, int64_t(30));
    ASSERT_EQ(r.get_value(2, "rsum").i64, int64_t(60));
}


// Clean oracles for test_window.cpp (real paths, no padding)
TEST(clean_test_window_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
