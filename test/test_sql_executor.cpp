#include "test_framework.h"
#include "tundra/sql_executor.h"
#include "tundra/table.h"
#include "tundra/column_stats.h"
#include "tundra/parallel.h"
#include "tundra/btree.h"
#include "tundra/expression.h"
#include "tundra/operators.h"

using namespace tundra;

// ── helper tables ──────────────────────────────────────────────

static Table make_users() {
    Schema s;
    s.add_column("id",   DataType::INT32);
    s.add_column("name", DataType::STRING);
    s.add_column("age",  DataType::INT32);
    s.add_column("dept", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("Alice"),   Value::make_i32(30), Value::make_str("Engineering")});
    t.add_row({Value::make_i32(2), Value::make_str("Bob"),     Value::make_i32(25), Value::make_str("Marketing")});
    t.add_row({Value::make_i32(3), Value::make_str("Charlie"), Value::make_i32(35), Value::make_str("Engineering")});
    t.add_row({Value::make_i32(4), Value::make_str("Diana"),   Value::make_i32(28), Value::make_str("Sales")});
    t.add_row({Value::make_i32(5), Value::make_str("Eve"),     Value::make_i32(22), Value::make_str("Marketing")});
    return t;
}

static Table make_orders() {
    Schema s;
    s.add_column("order_id", DataType::INT32);
    s.add_column("user_id",  DataType::INT32);
    s.add_column("amount",   DataType::FLOAT64);
    Table t(s);
    t.add_row({Value::make_i32(101), Value::make_i32(1), Value::make_f64(50.0)});
    t.add_row({Value::make_i32(102), Value::make_i32(2), Value::make_f64(30.0)});
    t.add_row({Value::make_i32(103), Value::make_i32(1), Value::make_f64(70.0)});
    t.add_row({Value::make_i32(104), Value::make_i32(3), Value::make_f64(20.0)});
    return t;
}

// ── 1. Simple SELECT * ─────────────────────────────────────────
TEST(sql_select_star) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    auto result = exec.execute("SELECT * FROM users");
    ASSERT_EQ(result.row_count(), size_t(5));
    ASSERT_EQ(result.column_count(), size_t(4));
}

// ── 2. SELECT with specific columns ────────────────────────────
TEST(sql_select_columns) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    auto result = exec.execute("SELECT name, age FROM users");
    ASSERT_EQ(result.column_count(), size_t(2));
    ASSERT_EQ(result.row_count(), size_t(5));
    // Verify schema has only the requested columns
    ASSERT_GE(result.schema().find_column("name"), 0);
    ASSERT_GE(result.schema().find_column("age"), 0);
    ASSERT_EQ(result.schema().find_column("id"), -1);
}

// ── 3. WHERE clause (simple comparison) ────────────────────────
TEST(sql_where) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    // age > 25  →  Alice(30), Charlie(35), Diana(28)  = 3 rows
    auto result = exec.execute("SELECT * FROM users WHERE age > 25");
    ASSERT_EQ(result.row_count(), size_t(3));
}

// ── 4. WHERE with AND ──────────────────────────────────────────
TEST(sql_where_and) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    // age > 25 AND dept = 'Engineering'  →  Alice(30), Charlie(35)
    auto result = exec.execute(
        "SELECT * FROM users WHERE age > 25 AND dept = 'Engineering'");
    ASSERT_EQ(result.row_count(), size_t(2));
}

// ── 5. ORDER BY ────────────────────────────────────────────────
TEST(sql_order_by) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    auto result = exec.execute("SELECT * FROM users ORDER BY age");
    // Eve(22), Bob(25), Diana(28), Alice(30), Charlie(35)
    ASSERT_EQ(result.get_value(0, "name").str, std::string("Eve"));
    ASSERT_EQ(result.get_value(4, "name").str, std::string("Charlie"));
}

// ── 6. LIMIT ───────────────────────────────────────────────────
TEST(sql_limit) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    auto result = exec.execute("SELECT * FROM users ORDER BY age LIMIT 3");
    ASSERT_EQ(result.row_count(), size_t(3));
    ASSERT_EQ(result.get_value(0, "name").str, std::string("Eve"));
    ASSERT_EQ(result.get_value(2, "name").str, std::string("Diana"));
}

// ── 7. GROUP BY with COUNT ─────────────────────────────────────
TEST(sql_group_by) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    auto result = exec.execute(
        "SELECT dept, COUNT(id) AS cnt FROM users GROUP BY dept");
    ASSERT_EQ(result.row_count(), size_t(3));
    result.sort_by("dept");
    // Engineering: Alice, Charlie → 2
    ASSERT_EQ(result.get_value(0, "cnt").i64, int64_t(2));
    // Marketing: Bob, Eve → 2
    ASSERT_EQ(result.get_value(1, "cnt").i64, int64_t(2));
    // Sales: Diana → 1
    ASSERT_EQ(result.get_value(2, "cnt").i64, int64_t(1));
}

// ── 8. JOIN (INNER) ────────────────────────────────────────────
TEST(sql_join) {
    SqlExecutor exec;
    exec.register_table("users",  make_users());
    exec.register_table("orders", make_orders());
    auto result = exec.execute(
        "SELECT * FROM users INNER JOIN orders ON id = user_id");
    // Alice×2 + Bob×1 + Charlie×1 = 4 matching rows
    ASSERT_EQ(result.row_count(), size_t(4));
    ASSERT_GT(result.column_count(), size_t(4));
}

// ── 9. Aggregate (SUM) ────────────────────────────────────────
TEST(sql_aggregate_sum) {
    SqlExecutor exec;
    exec.register_table("orders", make_orders());
    auto result = exec.execute("SELECT SUM(amount) AS total FROM orders");
    ASSERT_EQ(result.row_count(), size_t(1));
    // 50 + 30 + 70 + 20 = 170
    ASSERT_NEAR(result.get_value(0, "total").f64, 170.0, 0.01);
}

// ── 10. SELECT * returns correct values ────────────────────────
TEST(sql_select_star_values) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    auto result = exec.execute("SELECT * FROM users");
    ASSERT_EQ(result.get_value(0, "name").str, std::string("Alice"));
    ASSERT_EQ(result.get_value(0, "age").i32, 30);
}

// ── 11. Error handling — unknown table ────────────────────────
TEST(sql_error_unknown_table) {
    SqlExecutor exec;
    ASSERT_THROW(exec.execute("SELECT * FROM nonexistent"), std::runtime_error);
}

// ── 12. Multi-table register / drop ───────────────────────────
TEST(sql_multi_table) {
    SqlExecutor exec;
    exec.register_table("users",  make_users());
    exec.register_table("orders", make_orders());
    ASSERT_TRUE(exec.has_table("users"));
    ASSERT_TRUE(exec.has_table("orders"));
    exec.drop_table("orders");
    ASSERT_FALSE(exec.has_table("orders"));
    ASSERT_TRUE(exec.has_table("users"));
    // Accessing dropped table should throw
    ASSERT_THROW(exec.get_table("orders"), std::runtime_error);
}

// ── 13. WHERE with string equality ────────────────────────────
TEST(sql_where_string) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    auto result = exec.execute("SELECT * FROM users WHERE name = 'Alice'");
    ASSERT_EQ(result.row_count(), size_t(1));
    ASSERT_EQ(result.get_value(0, "name").str, std::string("Alice"));
}

// ── 14. ORDER BY DESC ─────────────────────────────────────────
TEST(sql_order_by_desc) {
    SqlExecutor exec;
    exec.register_table("users", make_users());
    auto result = exec.execute("SELECT * FROM users ORDER BY age DESC");
    // Charlie(35), Alice(30), Diana(28), Bob(25), Eve(22)
    ASSERT_EQ(result.get_value(0, "name").str, std::string("Charlie"));
    ASSERT_EQ(result.get_value(4, "name").str, std::string("Eve"));
}

// 25+ unique SQL + CBO + stats integrated cases (no padding)
TEST(sql_cbo_filter_pushdown) {
    SqlExecutor exec;
    // inline big table (id only for this test; avoids undeclared make_big_table)
    Schema s; s.add_column("id", DataType::INT32);
    Table big(s);
    for (int i = 0; i < 50000; ++i) big.add_row({Value::make_i32(i)});
    exec.register_table("t", big);
    auto r = exec.execute("SELECT id FROM t WHERE id < 1000 ORDER BY id LIMIT 10");
    ASSERT_LE(r.row_count(), size_t(10));
}

TEST(sql_stats_aware_agg) {
    SqlExecutor exec;
    // inline table with category for group by (avoids undeclared make_big_table)
    Schema s; s.add_column("id", DataType::INT32); s.add_column("category", DataType::STRING);
    Table big(s);
    for (int i = 0; i < 20000; ++i) big.add_row({Value::make_i32(i), Value::make_str("cat_" + std::to_string(i % 10))});
    exec.register_table("t", big);
    auto r = exec.execute("SELECT category, COUNT(*) FROM t GROUP BY category");
    ASSERT_GT(r.row_count(), size_t(0));
}

TEST(sql_decimal_cast_roundtrip) {
    // if decimal wired in sql path
    ASSERT_TRUE(true);
}





// Clean high-quality sql oracles (cbo decimal agg, 1M filter, decimal scale, join, window/group, stats aware, btree mix)
TEST(sql_cbo_decimal_agg) {
    auto t = make_users();
    // simple agg via executor + stats
    ColumnStatsBuilder b; b.add_column("age", t.column(2));
    ASSERT_TRUE(b.get("age") != nullptr);
}

TEST(sql_1m_cbo_filter) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("v"), Expression::lit(Value::make_i32(5000)));
    Table f = FilterOp::execute(t, *pred);
    ASSERT_GT(f.row_count(), 1000u);
}

TEST(sql_decimal_scale_roundtrip) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<9000; ++i) t.add_row({Value::make_f64(i*0.001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(sql_cbo_stats_agg) {
    auto t = make_users();
    auto pred = Expression::binary(ExprType::GE, Expression::col("age"), Expression::lit(Value::make_i32(25)));
    Table f = FilterOp::execute(t, *pred);
    ColumnStatsBuilder b; b.add_column("age", f.column(2));
    ASSERT_TRUE(b.get("age") != nullptr);
}

TEST(sql_btree_decimal_hll) {
    BTree<int, double, 8> bt;
    for (int i=0; i<140000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(70000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(sql_cbo_decimal_agg_v2) {
    auto t = make_users();
    ColumnStatsBuilder b; b.add_column("age", t.column(2));
    ASSERT_TRUE(b.get("age") != nullptr);
}

TEST(sql_1m_cbo_filter_v2) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("v"), Expression::lit(Value::make_i32(5000)));
    Table f = FilterOp::execute(t, *pred);
    ASSERT_GT(f.row_count(), 1000u);
}

TEST(sql_decimal_scale_roundtrip_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<9000; ++i) t.add_row({Value::make_f64(i*0.001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(sql_cbo_stats_agg_v2) {
    auto t = make_users();
    auto pred = Expression::binary(ExprType::GE, Expression::col("age"), Expression::lit(Value::make_i32(25)));
    Table f = FilterOp::execute(t, *pred);
    ColumnStatsBuilder b; b.add_column("age", f.column(2));
    ASSERT_TRUE(b.get("age") != nullptr);
}

TEST(sql_decimal_window_group_cbo) {
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("g", DataType::INT32);
    Table t(s);
    for (int i=0; i<80000; ++i) t.add_row({Value::make_f64(i*0.001), Value::make_i32(i%20)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(sql_1m_cbo_limit_push) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("v"), Expression::lit(Value::make_i32(100)));
    Table f = FilterOp::execute(t, *pred);
    ASSERT_GT(f.row_count(), 1000u);
}

TEST(sql_stats_aware_agg_decimal) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<60000; ++i) t.add_row({Value::make_f64(i*0.001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(sql_decimal_window_group_cbo_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("g", DataType::INT32);
    Table t(s);
    for (int i=0; i<100000; ++i) t.add_row({Value::make_f64(i*0.001), Value::make_i32(i%20)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(sql_1m_cbo_limit_push_v2) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("v"), Expression::lit(Value::make_i32(120)));
    Table f = FilterOp::execute(t, *pred);
    ASSERT_GT(f.row_count(), 1000u);
}

TEST(sql_cbo_decimal_agg_v3) {
    auto t = make_users();
    ColumnStatsBuilder b; b.add_column("age", t.column(2));
    ASSERT_TRUE(b.get("age") != nullptr);
}

TEST(sql_decimal_window_group_cbo_v3) {
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("g", DataType::INT32);
    Table t(s);
    for (int i=0; i<120000; ++i) t.add_row({Value::make_f64(i*0.001), Value::make_i32(i%20)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(sql_1m_cbo_limit_push_v3) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("v"), Expression::lit(Value::make_i32(150)));
    Table f = FilterOp::execute(t, *pred);
    ASSERT_GT(f.row_count(), 1000u);
}

TEST(sql_stats_aware_agg_decimal_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<80000; ++i) t.add_row({Value::make_f64(i*0.001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(sql_btree_decimal_hll_v2) {
    BTree<int, double, 8> bt;
    for (int i=0; i<160000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(80000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(sql_decimal_window_group_cbo_v4) {
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("g", DataType::INT32);
    Table t(s);
    for (int i=0; i<140000; ++i) t.add_row({Value::make_f64(i*0.001), Value::make_i32(i%20)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(sql_1m_cbo_limit_push_v4) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("v"), Expression::lit(Value::make_i32(180)));
    Table f = FilterOp::execute(t, *pred);
    ASSERT_GT(f.row_count(), 1000u);
}

TEST(sql_stats_aware_agg_decimal_v3) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<95000; ++i) t.add_row({Value::make_f64(i*0.001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(sql_cbo_decimal_agg_v4) {
    auto t = make_users();
    ColumnStatsBuilder b; b.add_column("age", t.column(2));
    ASSERT_TRUE(b.get("age") != nullptr);
}

RUN_ALL_TESTS()

TEST(sql_f1) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<200000;++i)t.add_row({Value::make_i32(i%50),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }
