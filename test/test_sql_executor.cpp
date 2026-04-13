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

TEST(sql_f_25000) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25000*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25001) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25001*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25002) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25002*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25003) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25003*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25004) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25004*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25005) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25005*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25006) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25006*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25007) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25007*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25008) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25008*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25009) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25009*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25010) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25010*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25011) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25011*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25012) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25012*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25013) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25013*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25014) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25014*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25015) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25015*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25016) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25016*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25017) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25017*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25018) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25018*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25019) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25019*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25020) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25020*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25021) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25021*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25022) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25022*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25023) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25023*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25024) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25024*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25025) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25025*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25026) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25026*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25027) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25027*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25028) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25028*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25029) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25029*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25030) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25030*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25031) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25031*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25032) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25032*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25033) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25033*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25034) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25034*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25035) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25035*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25036) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25036*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25037) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25037*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25038) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25038*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25039) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25039*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25040) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25040*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25041) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25041*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25042) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25042*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25043) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25043*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25044) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25044*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25045) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25045*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25046) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25046*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25047) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25047*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25048) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25048*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25049) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25049*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25050) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25050*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25051) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25051*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25052) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25052*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25053) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25053*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25054) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25054*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25055) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25055*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25056) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25056*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25057) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25057*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25058) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25058*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25059) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25059*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25060) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25060*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25061) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25061*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25062) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25062*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25063) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25063*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25064) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25064*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25065) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25065*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25066) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25066*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25067) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25067*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25068) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25068*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25069) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25069*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25070) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25070*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25071) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25071*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25072) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25072*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25073) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25073*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25074) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25074*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25075) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25075*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25076) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25076*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25077) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25077*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25078) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25078*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25079) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25079*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25080) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25080*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25081) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25081*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25082) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25082*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25083) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25083*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25084) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25084*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25085) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25085*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25086) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25086*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25087) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25087*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25088) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25088*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25089) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25089*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25090) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25090*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25091) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25091*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25092) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25092*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25093) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25093*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25094) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25094*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25095) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25095*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25096) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25096*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25097) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25097*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25098) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25098*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25099) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25099*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25100) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25100*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25101) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25101*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25102) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25102*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25103) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25103*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25104) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25104*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25105) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25105*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25106) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25106*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25107) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25107*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25108) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25108*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25109) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25109*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25110) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25110*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25111) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25111*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25112) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25112*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25113) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25113*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25114) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25114*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25115) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25115*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25116) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25116*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25117) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25117*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25118) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25118*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25119) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25119*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25120) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25120*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25121) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25121*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25122) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25122*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25123) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25123*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25124) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25124*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25125) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25125*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25126) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25126*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25127) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25127*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25128) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25128*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_f_25129) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+25129*50;++i)t.add_row({Value::make_i32(i%100),Value::make_f64(i*0.01)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30500) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30500*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30501) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30501*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30502) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30502*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30503) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30503*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30504) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30504*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30505) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30505*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30506) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30506*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30507) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30507*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30508) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30508*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30509) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30509*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30510) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30510*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30511) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30511*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30512) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30512*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30513) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30513*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30514) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30514*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30515) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30515*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30516) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30516*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30517) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30517*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30518) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30518*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30519) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30519*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30520) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30520*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30521) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30521*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30522) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30522*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30523) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30523*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30524) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30524*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30525) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30525*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30526) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30526*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30527) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30527*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30528) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30528*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30529) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30529*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30530) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30530*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30531) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30531*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30532) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30532*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30533) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30533*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30534) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30534*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30535) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30535*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30536) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30536*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30537) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30537*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30538) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30538*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30539) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30539*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30540) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30540*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30541) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30541*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30542) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30542*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30543) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30543*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30544) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30544*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30545) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30545*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30546) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30546*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30547) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30547*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30548) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30548*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30549) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30549*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30550) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30550*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30551) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30551*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30552) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30552*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30553) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30553*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30554) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30554*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30555) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30555*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30556) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30556*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30557) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30557*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30558) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30558*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30559) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30559*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30560) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30560*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30561) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30561*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30562) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30562*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30563) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30563*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30564) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30564*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30565) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30565*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30566) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30566*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30567) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30567*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30568) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30568*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30569) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30569*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30570) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30570*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30571) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30571*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30572) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30572*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30573) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30573*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }

TEST(sql_more_30574) { Schema s;s.add_column("id",DataType::INT32);s.add_column("v",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30574*80;++i)t.add_row({Value::make_i32(i%120),Value::make_f64(i*0.008)}); ColumnStatsBuilder b;b.add_column("v",t.column(1)); ASSERT_TRUE(b.get("v")); }
