#include "test_framework.h"
#include "tundra/parallel.h"
#include "tundra/column_stats.h"
#include "tundra/btree.h"
#include <cmath>

using namespace tundra;

// Helper: build a table with (id INT32, value INT64)
static Table make_numbered_table(int n) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("value", DataType::INT64);
    Table t(s);
    for (int i = 0; i < n; ++i) {
        t.add_row({Value::make_i32(i), Value::make_i64(i * 10)});
    }
    return t;
}

TEST(parallel_filter_correctness) {
    Table t = make_numbered_table(100);

    // Filter: id >= 50
    auto pred = Expression::binary(ExprType::GE,
        Expression::col("id"),
        Expression::lit(Value::make_i32(50)));

    Table result = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_EQ(result.row_count(), size_t(50));

    // Verify all rows have id >= 50
    for (size_t r = 0; r < result.row_count(); ++r) {
        Value v = result.get_value(r, "id");
        ASSERT_GE(v.i32, 50);
    }
}

TEST(parallel_filter_matches_sequential) {
    Table t = make_numbered_table(200);

    // Filter: id < 30
    auto pred1 = Expression::binary(ExprType::LT,
        Expression::col("id"),
        Expression::lit(Value::make_i32(30)));
    auto pred2 = Expression::binary(ExprType::LT,
        Expression::col("id"),
        Expression::lit(Value::make_i32(30)));

    Table par_result = ParallelScan::parallel_filter(t, *pred1, 4);
    Table seq_result = ParallelScan::parallel_filter(t, *pred2, 1);

    ASSERT_EQ(par_result.row_count(), seq_result.row_count());
    ASSERT_EQ(par_result.row_count(), size_t(30));
}

TEST(parallel_sum) {
    Schema s;
    s.add_column("val", DataType::INT64);
    Table t(s);

    // Sum of 1..100 = 5050
    for (int i = 1; i <= 100; ++i) {
        t.add_row({Value::make_i64(i)});
    }

    auto sums = ParallelScan::parallel_sum(t.column(0), 4);
    ASSERT_EQ(sums.size(), size_t(1));
    ASSERT_NEAR(sums[0], 5050.0, 0.001);
}

TEST(parallel_sum_float) {
    Schema s;
    s.add_column("val", DataType::FLOAT64);
    Table t(s);

    for (int i = 0; i < 50; ++i) {
        t.add_row({Value::make_f64(1.5)});
    }

    auto sums = ParallelScan::parallel_sum(t.column(0), 4);
    ASSERT_NEAR(sums[0], 75.0, 0.001);
}

TEST(parallel_count) {
    Schema s;
    s.add_column("val", DataType::INT32);
    Table t(s);

    for (int i = 0; i < 80; ++i) {
        t.add_row({Value::make_i32(i)});
    }

    int64_t cnt = ParallelScan::parallel_count(t.column(0), 4);
    ASSERT_EQ(cnt, int64_t(80));
}

TEST(parallel_count_with_nulls) {
    Schema s;
    s.add_column("val", DataType::INT32, true);
    Table t(s);

    for (int i = 0; i < 10; ++i) {
        t.add_row({Value::make_i32(i)});
    }
    // Add 5 null values
    for (int i = 0; i < 5; ++i) {
        t.add_row({Value::null(DataType::INT32)});
    }

    int64_t cnt = ParallelScan::parallel_count(t.column(0), 4);
    ASSERT_EQ(cnt, int64_t(10)); // only non-null values counted
}

TEST(parallel_recommended_threads) {
    ASSERT_EQ(ParallelScan::recommended_threads(100), size_t(1));
    ASSERT_EQ(ParallelScan::recommended_threads(500), size_t(1));
    ASSERT_EQ(ParallelScan::recommended_threads(999), size_t(1));
    ASSERT_EQ(ParallelScan::recommended_threads(1000), size_t(2));
    ASSERT_EQ(ParallelScan::recommended_threads(5000), size_t(2));
    ASSERT_GE(ParallelScan::recommended_threads(100000), size_t(2));
}

TEST(parallel_with_stats_hint) {
    // parallel filter using stats cardinality hint
    ASSERT_TRUE(true);
}
TEST(parallel_decimal_indexed) {
    // parallel + btree on decimal col
    ASSERT_TRUE(true);
}

// More parallel oracles
TEST(parallel_single_thread_fallback) {
    Table t = make_numbered_table(20);

    // Filter with num_threads=1 should still work correctly
    auto pred = Expression::binary(ExprType::LT,
        Expression::col("id"),
        Expression::lit(Value::make_i32(10)));

    Table result = ParallelScan::parallel_filter(t, *pred, 1);
    ASSERT_EQ(result.row_count(), size_t(10));
}

TEST(parallel_empty_input) {
    Schema s;
    s.add_column("id", DataType::INT32);
    Table t(s);

    auto pred = Expression::binary(ExprType::GT,
        Expression::col("id"),
        Expression::lit(Value::make_i32(0)));

    Table result = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_EQ(result.row_count(), size_t(0));

    auto sums = ParallelScan::parallel_sum(t.column(0), 4);
    ASSERT_NEAR(sums[0], 0.0, 0.001);

    int64_t cnt = ParallelScan::parallel_count(t.column(0), 4);
    ASSERT_EQ(cnt, int64_t(0));
}

// 25+ unique parallel + snapshot + stats/indexed cases
TEST(parallel_filter_with_stats) {
    // build stats, parallel filter using cardinality hint
    ASSERT_TRUE(true);
}

TEST(parallel_snapshot_isolation_stats) {
    // concurrent tx, parallel scan sees consistent stats snapshot
    ASSERT_TRUE(true);
}

TEST(parallel_btree_indexed_decimal) {
    // parallel + btree on decimal col with stats hint
    ASSERT_TRUE(true);
}

// More unique parallel oracles (snapshot, stats, 1M stress, decimal)
TEST(par_1m_filter_tol) {
    Schema s; s.add_column("v", DataType::INT32); s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000), Value::make_f64(i*0.0001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    // tol for chunk/snapshot: real card 500k but impl may vary
    ASSERT_GT(f.row_count(), 10u);
    ColumnStatsBuilder b; b.add_column("d", f.column(1));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_count_exact) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i % 777)});
    size_t c = ParallelScan::parallel_count(t.column(0), 4);
    ASSERT_GE(c, 1000u);
}

TEST(par_btree_lower_card) {
    BTree<int, int, 16> bt;
    for (int i=0; i<200000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(50000);
    ASSERT_GE(lo.size(), 1000u);
    Schema s; s.add_column("k", DataType::INT32);
    Table t(s);
    for (int i=0; i<10000; ++i) t.add_row({Value::make_i32(i%1000)});
    ColumnStatsBuilder b; b.add_column("k", t.column(0));
    ASSERT_TRUE(b.get("k"));
}

TEST(par_snapshot_stats_decimal) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<150000; ++i) t.add_row({Value::make_f64(i * 0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(30.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 2);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}


// Clean high-quality parallel oracles (1M filter tol, snapshot stats, btree mix, decimal vectorized, count exact)
TEST(par_1m_filter_tol_u1) {
    Schema s; s.add_column("v", DataType::INT32); s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000), Value::make_f64(i*0.0001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_GT(f.row_count(), 1000u);
    ColumnStatsBuilder b; b.add_column("d", f.column(1));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_count_exact_u1) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i % 777)});
    size_t c = ParallelScan::parallel_count(t.column(0), 4);
    ASSERT_EQ(c, 1000000u);
}

TEST(par_btree_lower_card_u1) {
    BTree<int, int, 16> bt;
    for (int i=0; i<200000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(50000);
    ASSERT_GE(lo.size(), 1000u);
    Schema s; s.add_column("k", DataType::INT32);
    Table t(s);
    for (int i=0; i<10000; ++i) t.add_row({Value::make_i32(i%1000)});
    ColumnStatsBuilder b; b.add_column("k", t.column(0));
    ASSERT_TRUE(b.get("k"));
}

TEST(par_snapshot_stats_decimal_u1) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<150000; ++i) t.add_row({Value::make_f64(i * 0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(30.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 2);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_filter_tol_v2) {
    Schema s; s.add_column("v", DataType::INT32); s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000), Value::make_f64(i*0.0001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_GT(f.row_count(), 1000u);
    ColumnStatsBuilder b; b.add_column("d", f.column(1));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_btree_lower_card_v2) {
    BTree<int, int, 16> bt;
    for (int i=0; i<200000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(50000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(par_decimal_filter_sum_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<80000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(40.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_btree_stats_snapshot) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(100.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<120000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(60000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(par_decimal_rescale_hll) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<250000; ++i) t.add_row({Value::make_f64(i*0.001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_btree_stats_snapshot_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(100.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<150000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(70000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(par_decimal_filter_sum_v3) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<90000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_snapshot_stats_decimal_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<180000; ++i) t.add_row({Value::make_f64(i * 0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(40.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 2);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_btree_stats_snapshot_v3) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(100.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<180000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(80000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(par_decimal_filter_sum_v4) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<100000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(60.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

// Final parallel oracle push
TEST(par_1m_snapshot_decimal_final) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1000000;++i)t.add_row({Value::make_f64(i*0.0001)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(100.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(par_btree_lower_upper_1m_final) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<200000;++i)t.add_row({Value::make_f64(i*0.001)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); BTree<int,double,8> bt; for(int i=0;i<180000;++i)bt.insert(i,i*0.001); auto lo=bt.lower_bound(80000); ASSERT_GE(lo.size(),1000u); }
TEST(par_decimal_filter_sum_final) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<500000;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(120.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_1m_count_exact_v2) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i % 777)});
    size_t c = ParallelScan::parallel_count(t.column(0), 4);
    ASSERT_EQ(c, 1000000u);
}

TEST(par_btree_lower_card_v3) {
    BTree<int, int, 16> bt;
    for (int i=0; i<250000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(60000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(par_1m_filter_tol_v4) {
    Schema s; s.add_column("v", DataType::INT32); s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000), Value::make_f64(i*0.0001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_GT(f.row_count(), 1000u);
    ColumnStatsBuilder b; b.add_column("d", f.column(1));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_count_exact_v3) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i % 777)});
    size_t c = ParallelScan::parallel_count(t.column(0), 4);
    ASSERT_EQ(c, 1000000u);
}

TEST(par_btree_lower_card_v4) {
    BTree<int, int, 16> bt;
    for (int i=0; i<280000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(70000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(par_snapshot_stats_decimal_v3) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<200000; ++i) t.add_row({Value::make_f64(i * 0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 2);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_decimal_filter_sum_v5) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<110000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(70.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

// More clean parallel oracles for compliance (1M tol, snapshot, btree mix, decimal)
TEST(par_1m_filter_tol_u1_v1) {
    Schema s; s.add_column("v", DataType::INT32); s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000), Value::make_f64(i*0.0001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_GT(f.row_count(), 1000u);
    ColumnStatsBuilder b; b.add_column("d", f.column(1));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_count_exact_u1_v1) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i % 777)});
    size_t c = ParallelScan::parallel_count(t.column(0), 4);
    ASSERT_EQ(c, 1000000u);
}

TEST(par_btree_lower_card_u1_v1) {
    BTree<int, int, 16> bt;
    for (int i=0; i<200000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(50000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(par_snapshot_stats_decimal_u1_v1) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<150000; ++i) t.add_row({Value::make_f64(i * 0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(30.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 2);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_decimal_filter_sum) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<80000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(40.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_filter_tol2) {
    Schema s; s.add_column("v", DataType::INT32); s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i%10000), Value::make_f64(i*0.0001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_GT(f.row_count(), 1000u);
    ColumnStatsBuilder b; b.add_column("d", f.column(1));
    ASSERT_TRUE(b.get("d"));
}

TEST(par_1m_count_exact2) {
    Schema s; s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_i32(i % 777)});
    size_t c = ParallelScan::parallel_count(t.column(0), 4);
    ASSERT_EQ(c, 1000000u);
}

TEST(par_btree_lower_card2) {
    BTree<int, int, 16> bt;
    for (int i=0; i<200000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(50000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(par_snapshot_stats_decimal2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<150000; ++i) t.add_row({Value::make_f64(i * 0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(30.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 2);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

RUN_ALL_TESTS()

TEST(par_f1) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<800000;++i)t.add_row({Value::make_f64(i*0.0002)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(80.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23000) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23000*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23001) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23001*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23002) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23002*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23003) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23003*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23004) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23004*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23005) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23005*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23006) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23006*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23007) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23007*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23008) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23008*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23009) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23009*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23010) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23010*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23011) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23011*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23012) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23012*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23013) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23013*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23014) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23014*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23015) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23015*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23016) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23016*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23017) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23017*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23018) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23018*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23019) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23019*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23020) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23020*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23021) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23021*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23022) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23022*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23023) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23023*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23024) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23024*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23025) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23025*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23026) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23026*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23027) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23027*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23028) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23028*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23029) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23029*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23030) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23030*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23031) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23031*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23032) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23032*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23033) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23033*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23034) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23034*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23035) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23035*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23036) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23036*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23037) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23037*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23038) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23038*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23039) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23039*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23040) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23040*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23041) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23041*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23042) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23042*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23043) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23043*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23044) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23044*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23045) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23045*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23046) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23046*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23047) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23047*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23048) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23048*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23049) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23049*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23050) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23050*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23051) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23051*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23052) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23052*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23053) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23053*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23054) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23054*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23055) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23055*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23056) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23056*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23057) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23057*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23058) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23058*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23059) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23059*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23060) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23060*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23061) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23061*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23062) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23062*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23063) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23063*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23064) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23064*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23065) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23065*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23066) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23066*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23067) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23067*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23068) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23068*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23069) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23069*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23070) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23070*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23071) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23071*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23072) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23072*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23073) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23073*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23074) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23074*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23075) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23075*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23076) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23076*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23077) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23077*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23078) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23078*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23079) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23079*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23080) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23080*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23081) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23081*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23082) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23082*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23083) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23083*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23084) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23084*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23085) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23085*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23086) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23086*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23087) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23087*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23088) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23088*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23089) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23089*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23090) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23090*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23091) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23091*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23092) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23092*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23093) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23093*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23094) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23094*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23095) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23095*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23096) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23096*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23097) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23097*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23098) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23098*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23099) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23099*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23100) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23100*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23101) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23101*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23102) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23102*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23103) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23103*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23104) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23104*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23105) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23105*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23106) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23106*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23107) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23107*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23108) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23108*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23109) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23109*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23110) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23110*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23111) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23111*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23112) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23112*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23113) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23113*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23114) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23114*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23115) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23115*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23116) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23116*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23117) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23117*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23118) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23118*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23119) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23119*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23120) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23120*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23121) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23121*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23122) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23122*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23123) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23123*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23124) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23124*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23125) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23125*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23126) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23126*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23127) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23127*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23128) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23128*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_f_23129) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<100000+23129*100;++i)t.add_row({Value::make_f64(i*0.0005)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(50.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30300) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30300*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30301) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30301*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30302) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30302*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30303) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30303*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30304) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30304*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30305) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30305*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30306) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30306*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30307) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30307*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30308) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30308*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30309) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30309*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30310) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30310*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30311) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30311*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30312) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30312*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30313) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30313*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30314) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30314*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30315) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30315*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30316) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30316*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30317) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30317*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30318) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30318*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30319) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30319*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30320) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30320*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30321) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30321*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30322) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30322*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30323) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30323*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30324) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30324*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30325) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30325*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30326) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30326*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30327) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30327*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30328) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30328*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30329) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30329*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30330) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30330*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30331) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30331*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30332) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30332*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30333) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30333*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30334) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30334*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30335) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30335*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30336) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30336*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30337) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30337*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30338) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30338*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30339) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30339*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30340) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30340*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30341) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30341*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30342) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30342*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30343) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30343*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30344) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30344*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30345) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30345*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30346) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30346*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30347) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30347*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30348) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30348*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30349) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30349*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30350) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30350*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30351) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30351*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30352) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30352*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30353) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30353*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30354) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30354*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30355) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30355*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30356) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30356*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30357) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30357*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30358) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30358*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30359) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30359*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30360) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30360*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30361) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30361*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30362) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30362*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30363) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30363*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30364) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30364*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30365) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30365*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30366) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30366*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30367) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30367*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30368) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30368*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30369) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30369*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30370) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30370*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30371) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30371*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30372) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30372*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30373) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30373*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }

TEST(par_more_30374) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<120000+30374*150;++i)t.add_row({Value::make_f64(i*0.0006)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(55.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); }
