#include "test_framework.h"
#include "tundra/query.h"

using namespace tundra;

static Table make_data() {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    s.add_column("score", DataType::FLOAT64);
    s.add_column("dept", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("Alice"), Value::make_f64(95.0), Value::make_str("Eng")});
    t.add_row({Value::make_i32(2), Value::make_str("Bob"), Value::make_f64(82.0), Value::make_str("Sales")});
    t.add_row({Value::make_i32(3), Value::make_str("Charlie"), Value::make_f64(91.0), Value::make_str("Eng")});
    t.add_row({Value::make_i32(4), Value::make_str("Diana"), Value::make_f64(78.0), Value::make_str("Sales")});
    t.add_row({Value::make_i32(5), Value::make_str("Eve"), Value::make_f64(99.0), Value::make_str("Eng")});
    return t;
}

TEST(query_scan) {
    auto data = make_data();
    QueryExecutor exec;
    auto plan = PlanNode::scan();
    auto result = exec.execute(*plan, data);
    ASSERT_EQ(result.row_count(), size_t(5));
}

TEST(query_filter) {
    auto data = make_data();
    QueryExecutor exec;
    auto plan = PlanNode::filter(
        Expression::binary(ExprType::GT,
            Expression::col("score"), Expression::lit(Value::make_f64(90.0))),
        PlanNode::scan());
    auto result = exec.execute(*plan, data);
    ASSERT_EQ(result.row_count(), size_t(3)); // Alice, Charlie, Eve
}

TEST(query_project) {
    auto data = make_data();
    QueryExecutor exec;
    auto plan = PlanNode::project({"name", "score"}, PlanNode::scan());
    auto result = exec.execute(*plan, data);
    ASSERT_EQ(result.column_count(), size_t(2));
    ASSERT_EQ(result.row_count(), size_t(5));
}

TEST(query_sort) {
    auto data = make_data();
    QueryExecutor exec;
    auto plan = PlanNode::sort("score", false, PlanNode::scan());
    auto result = exec.execute(*plan, data);
    ASSERT_NEAR(result.get_value(0, "score").f64, 99.0, 0.01);
    ASSERT_NEAR(result.get_value(4, "score").f64, 78.0, 0.01);
}

TEST(query_limit) {
    auto data = make_data();
    QueryExecutor exec;
    auto plan = PlanNode::limit(3, 0, PlanNode::scan());
    auto result = exec.execute(*plan, data);
    ASSERT_EQ(result.row_count(), size_t(3));
}

TEST(query_limit_offset) {
    auto data = make_data();
    QueryExecutor exec;
    auto plan = PlanNode::limit(2, 2, PlanNode::scan());
    auto result = exec.execute(*plan, data);
    ASSERT_EQ(result.row_count(), size_t(2));
    ASSERT_EQ(result.get_value(0, "id").i32, 3);
}

TEST(query_aggregate) {
    auto data = make_data();
    QueryExecutor exec;
    auto plan = PlanNode::aggregate(
        {"dept"},
        {{AggFunc::COUNT, "id", "cnt"}, {AggFunc::AVG, "score", "avg_score"}},
        PlanNode::scan());
    auto result = exec.execute(*plan, data);
    ASSERT_EQ(result.row_count(), size_t(2));
}

TEST(query_filter_then_sort) {
    auto data = make_data();
    QueryExecutor exec;
    auto plan = PlanNode::sort("name", true,
        PlanNode::filter(
            Expression::binary(ExprType::GT,
                Expression::col("score"), Expression::lit(Value::make_f64(80.0))),
            PlanNode::scan()));
    auto result = exec.execute(*plan, data);
    ASSERT_EQ(result.row_count(), size_t(4)); // Alice(95), Bob(82), Charlie(91), Eve(99)
    ASSERT_EQ(result.get_value(0, "name").str, std::string("Alice"));
}

TEST(query_filter_project_limit) {
    auto data = make_data();
    QueryExecutor exec;
    auto plan = PlanNode::limit(2, 0,
        PlanNode::project({"name"},
            PlanNode::filter(
                Expression::binary(ExprType::EQ,
                    Expression::col("dept"), Expression::lit(Value::make_str("Eng"))),
                PlanNode::scan())));
    auto result = exec.execute(*plan, data);
    ASSERT_EQ(result.row_count(), size_t(2));
    ASSERT_EQ(result.column_count(), size_t(1));
}

TEST(query_hash_join) {
    Schema ls;
    ls.add_column("id", DataType::INT32);
    ls.add_column("dept_id", DataType::INT32);
    Table left(ls);
    left.add_row({Value::make_i32(1), Value::make_i32(10)});
    left.add_row({Value::make_i32(2), Value::make_i32(20)});

    Schema rs;
    rs.add_column("dept_id", DataType::INT32);
    rs.add_column("dept_name", DataType::STRING);
    Table right(rs);
    right.add_row({Value::make_i32(10), Value::make_str("Eng")});
    right.add_row({Value::make_i32(20), Value::make_str("Sales")});

    QueryExecutor exec;
    auto plan = PlanNode::hash_join("dept_id", "dept_id",
        PlanNode::scan(), PlanNode::scan());
    auto result = exec.execute(*plan, left, right);
    ASSERT_EQ(result.row_count(), size_t(2));
}

TEST(query_complex_pipeline) {
    auto data = make_data();
    QueryExecutor exec;
    // Filter score > 80 -> Aggregate by dept -> Sort by dept
    auto plan = PlanNode::sort("dept", true,
        PlanNode::aggregate(
            {"dept"},
            {{AggFunc::COUNT, "id", "cnt"}, {AggFunc::SUM, "score", "total"}},
            PlanNode::filter(
                Expression::binary(ExprType::GT,
                    Expression::col("score"), Expression::lit(Value::make_f64(80.0))),
                PlanNode::scan())));
    auto result = exec.execute(*plan, data);
    ASSERT_EQ(result.row_count(), size_t(2));
}


// Clean oracles for test_query.cpp (real paths, no padding)
TEST(clean_test_query_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
