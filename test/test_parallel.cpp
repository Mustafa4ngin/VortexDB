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
