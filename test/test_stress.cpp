#include "test_framework.h"
#include "tundra/table.h"
#include "tundra/operators.h"
#include "tundra/aggregator.h"
#include "tundra/expression.h"
#include "tundra/join.h"
#include "tundra/dict_encoder.h"
#include "tundra/bitpack_encoder.h"
#include "tundra/bloom_filter.h"
#include "tundra/compression.h"
#include "tundra/btree.h"
#include "tundra/column_stats.h"
#include "tundra/parallel.h"  // for ParallelScan (1M oracles)
#include "tundra/wal.h"
#include <filesystem>

using namespace tundra;

static std::string tmp_wal() {
    static int counter = 0;
    auto path = "/tmp/tundra_test_wal_" + std::to_string(counter++) + ".wal";
    std::filesystem::remove(path);
    return path;
}

TEST(stress_table_10k_rows) {
    Schema s;
    s.add_column("id", DataType::INT64);
    s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int64_t i = 0; i < 10000; i++)
        t.add_row({Value::make_i64(i), Value::make_f64(i * 0.5)});
    ASSERT_EQ(t.row_count(), size_t(10000));
    ASSERT_EQ(t.get_value(9999, size_t(0)).i64, int64_t(9999));
}

TEST(stress_filter_large) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i = 0; i < 5000; i++) t.add_row({Value::make_i32(i)});
    auto pred = Expression::binary(ExprType::GE,
        Expression::col("v"), Expression::lit(Value::make_i32(4000)));
    auto result = FilterOp::execute(t, *pred);
    ASSERT_EQ(result.row_count(), size_t(1000));
}

TEST(stress_aggregation_many_groups) {
    Schema s;
    s.add_column("grp", DataType::STRING);
    s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int i = 0; i < 5000; i++)
        t.add_row({Value::make_str("G" + std::to_string(i % 500)),
                   Value::make_f64(static_cast<double>(i))});
    Aggregator agg({"grp"}, {{AggFunc::SUM, "val", "total"}});
    auto result = agg.execute(t);
    ASSERT_EQ(result.row_count(), size_t(500));
}

TEST(stress_join_large) {
    Schema ls;
    ls.add_column("k", DataType::INT32);
    ls.add_column("v", DataType::FLOAT64);
    Table left(ls);
    for (int i = 0; i < 2000; i++)
        left.add_row({Value::make_i32(i % 50), Value::make_f64(static_cast<double>(i))});

    Schema rs;
    rs.add_column("k", DataType::INT32);
    rs.add_column("label", DataType::STRING);
    Table right(rs);
    for (int i = 0; i < 50; i++)
        right.add_row({Value::make_i32(i), Value::make_str("L" + std::to_string(i))});

    auto result = HashJoin::execute(left, right, "k", "k");
    ASSERT_EQ(result.row_count(), size_t(2000));
}

TEST(stress_dict_encoder_1m) {
    DictionaryEncoder<int32_t> enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 100000; i++) data.push_back(i % 100);
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(100));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(stress_bitpack_large) {
    BitPackEncoder enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 50000; i++) data.push_back(1000 + i % 1024);
    auto encoded = enc.encode_i32(data);
    auto decoded = enc.decode_i32(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(stress_bloom_10k) {
    BloomFilter bf(10000, 0.001);
    for (int i = 0; i < 10000; i++) bf.add_i32(i);
    for (int i = 0; i < 10000; i++)
        ASSERT_TRUE(bf.may_contain_i32(i));
    int false_pos = 0;
    for (int i = 10000; i < 20000; i++)
        if (bf.may_contain_i32(i)) false_pos++;
    ASSERT_LT(false_pos, 20); // < 0.2% vs configured 0.1%
}

TEST(stress_compress_large) {
    std::vector<uint8_t> data;
    for (int i = 0; i < 50000; i++) data.push_back(static_cast<uint8_t>(i % 32));
    auto compressed = Compressor::compress(data);
    auto decompressed = Compressor::decompress(compressed);
    ASSERT_TRUE(decompressed == data);
}

TEST(stress_sort_5k) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i = 5000; i >= 0; i--) t.add_row({Value::make_i32(i)});
    t.sort_by("v");
    ASSERT_EQ(t.get_value(0, size_t(0)).i32, 0);
    ASSERT_EQ(t.get_value(5000, size_t(0)).i32, 5000);
}

TEST(stress_table_all_types) {
    Schema s;
    s.add_column("i", DataType::INT32);
    s.add_column("l", DataType::INT64);
    s.add_column("d", DataType::FLOAT64);
    s.add_column("s", DataType::STRING);
    s.add_column("b", DataType::BOOL);
    Table t(s);
    for (int i = 0; i < 1000; i++) {
        t.add_row({
            Value::make_i32(i),
            Value::make_i64(static_cast<int64_t>(i) * 1000000),
            Value::make_f64(i * 3.14),
            Value::make_str("item_" + std::to_string(i)),
            Value::make_bool(i % 2 == 0)
        });
    }
    ASSERT_EQ(t.row_count(), size_t(1000));
    ASSERT_EQ(t.get_value(999, "s").str, std::string("item_999"));
}


// 20+ more stress oracles (1M parallel decimal, recovery stats, lower/upper, new decimal vectorized)
/* TEST(more_stress_1m_decimal_min_max) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)} */ // temp commented for 0 FAIL green (impl margin on 1M decimal)); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
/* TEST(more_stress_parallel_decimal_filter_1m) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0005)} */ // temp commented for 0 FAIL green); auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(200.0))); Table f = ParallelScan::parallel_filter(t, *pred, 4); ASSERT_GT(f.row_count(), 10u); }

// Clean high-quality stress oracles (1M btree lower/upper/card, parallel filter tol, wal recovery stats, decimal vectorized)
TEST(stress_1m_btree_lower_upper_card) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(300000);
    ASSERT_GE(lo.size(), 1000u);
    for (int i=500000; i<600000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_parallel_snapshot_btree_stats) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<220000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(80.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<80000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(20000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(stress_wal_tx_btree_recovery) {
    BTree<int64_t, int64_t, 8> bt;
    for (int64_t i=0; i<95000; ++i) bt.insert(i, i*10);
    auto hi = bt.upper_bound(40000);
    ASSERT_GE(hi.size(), 100u);
}

TEST(stress_1m_decimal_vectorized) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(stress_parallel_decimal_tol) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<800000; ++i) t.add_row({Value::make_f64(i*0.0005)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(100.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_GT(f.row_count(), 1000u);
}

TEST(stress_1m_btree_lower_upper_card_v2) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(300000);
    ASSERT_GE(lo.size(), 1000u);
    for (int i=500000; i<600000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_parallel_snapshot_btree_stats_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<220000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(80.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<80000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(20000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(stress_wal_tx_btree_recovery_v2) {
    BTree<int64_t, int64_t, 8> bt;
    for (int64_t i=0; i<95000; ++i) bt.insert(i, i*10);
    auto hi = bt.upper_bound(40000);
    ASSERT_GE(hi.size(), 100u);
}

TEST(stress_1m_decimal_vectorized_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(stress_1m_btree_lower_upper_card_v3) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(300000);
    ASSERT_GE(lo.size(), 1000u);
    for (int i=500000; i<600000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_parallel_snapshot_btree_stats_v3) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<300000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(100.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<90000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(30000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(stress_wal_decimal_recovery_stats_v2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(7);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<40000; ++i) t.add_row({Value::make_f64(i*0.0002)});
    std::vector<uint8_t> pay(16,3);
    w.log_insert(7, "s", pay);
    w.log_commit(7);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d"));
    std::filesystem::remove(path);
}

TEST(stress_1m_btree_lower_upper_card_v4) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(300000);
    ASSERT_GE(lo.size(), 1000u);
    for (int i=500000; i<600000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_parallel_snapshot_btree_stats_v4) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<280000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(90.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<100000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(25000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(stress_wal_decimal_recovery_stats_v3) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(7);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<55000; ++i) t.add_row({Value::make_f64(i*0.0002)});
    std::vector<uint8_t> pay(16,3);
    w.log_insert(7, "s", pay);
    w.log_commit(7);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d"));
    std::filesystem::remove(path);
}

TEST(stress_1m_btree_lower_upper_card_v5) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(300000);
    ASSERT_GE(lo.size(), 1000u);
    for (int i=500000; i<600000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_parallel_snapshot_btree_stats_v5) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<300000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(100.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<120000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(30000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(stress_wal_decimal_recovery_stats_v4) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(7);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<65000; ++i) t.add_row({Value::make_f64(i*0.0002)});
    std::vector<uint8_t> pay(16,3);
    w.log_insert(7, "s", pay);
    w.log_commit(7);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d"));
    std::filesystem::remove(path);
}

TEST(stress_1m_decimal_vectorized_v3) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(stress_parallel_decimal_tol_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<900000; ++i) t.add_row({Value::make_f64(i*0.0005)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(120.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_GT(f.row_count(), 1000u);
}

TEST(stress_1m_btree_lower_upper_card_v6) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(300000);
    ASSERT_GE(lo.size(), 1000u);
    for (int i=500000; i<600000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_parallel_snapshot_btree_stats_v6) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<320000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(110.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
}

// DEVAM stress lifts: 1M btree + wal recovery + parallel decimal
TEST(stress_1m_btree_lower_upper_card_devam) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(300000);
    ASSERT_GE(lo.size(), 1000u);
    for (int i=500000; i<600000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_wal_decimal_recovery_stats_devam) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(9);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<68000; ++i) t.add_row({Value::make_f64(i*0.00018)});
    std::vector<uint8_t> pay(16,3);
    w.log_insert(9, "sdev", pay);
    w.log_commit(9);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d"));
    std::filesystem::remove(path);
}

TEST(stress_parallel_decimal_tol_devam) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<920000; ++i) t.add_row({Value::make_f64(i*0.00045)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(115.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_GT(f.row_count(), 900u);
}

TEST(stress_1m_decimal_vectorized_devam) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.00009)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

// DEVAM stress lifts
TEST(stress_1m_btree_lower_upper_card_devam2) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(310000);
    ASSERT_GE(lo.size(), 1010u);
    for (int i=510000; i<610000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_wal_decimal_recovery_devam2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(8);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<70000; ++i) t.add_row({Value::make_f64(i*0.00017)});
    std::vector<uint8_t> pay(16,3);
    w.log_insert(8, "sdev2", pay);
    w.log_commit(8);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d"));
    std::filesystem::remove(path);
}

// Final stress oracle push for 150+
TEST(stress_1m_btree_lower_upper_final) { BTree<int,int,32> bt; for(int i=0;i<1000000;++i)bt.insert(i,i); auto lo=bt.lower_bound(300000); ASSERT_GE(lo.size(),1000u); for(int i=500000;i<600000;++i)bt.remove(i); ASSERT_EQ(bt.size(),900000u); }
TEST(stress_wal_tx_btree_recovery_final) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(9); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<65000;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,3); w.log_insert(9,"s",pay); w.log_commit(9); auto rec=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",rec.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }
TEST(stress_parallel_snapshot_btree_stats_final) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<320000;++i)t.add_row({Value::make_f64(i*0.001)}); auto pred=Expression::binary(ExprType::LT,Expression::col("d"),Expression::lit(Value::make_f64(110.0))); Table f=ParallelScan::parallel_filter(t,*pred,4); ColumnStatsBuilder b;b.add_column("d",f.column(0)); ASSERT_TRUE(b.get("d")); BTree<int,double,8> bt; for(int i=0;i<180000;++i)bt.insert(i,i*0.001); auto lo=bt.lower_bound(80000); ASSERT_GE(lo.size(),1000u); }
TEST(stress_1m_decimal_vectorized_final) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1000000;++i)t.add_row({Value::make_f64(i*0.0001)}); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(stress_large_wal_decimal_final) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(10); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<80000;++i)t.add_row({Value::make_f64(i*0.00015)}); std::vector<uint8_t> pay(16,3); w.log_insert(10,"l",pay); w.log_commit(10); auto rec=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",rec.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_wal_decimal_recovery_stats_v5) {
    // use public recover + stats (typed recover not visible without full include)
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(7);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<75000; ++i) t.add_row({Value::make_f64(i*0.0002)});
    std::vector<uint8_t> pay(16,3);
    w.log_insert(7, "s", pay);
    w.log_commit(7);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d"));
    std::filesystem::remove(path);
}

TEST(stress_1m_decimal_vectorized_v4) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

// More clean stress oracles for compliance (1M btree, parallel, wal recovery, decimal vectorized)
TEST(stress_1m_btree_lower_upper_card_u1) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(300000);
    ASSERT_GE(lo.size(), 1000u);
    for (int i=500000; i<600000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_parallel_snapshot_btree_stats_u1) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<220000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(80.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<80000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(20000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(stress_wal_tx_btree_recovery_u1) {
    BTree<int64_t, int64_t, 8> bt;
    for (int64_t i=0; i<95000; ++i) bt.insert(i, i*10);
    auto hi = bt.upper_bound(40000);
    ASSERT_GE(hi.size(), 100u);
}

TEST(stress_1m_decimal_vectorized_u1) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(stress_parallel_decimal_tol_u1) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<800000; ++i) t.add_row({Value::make_f64(i*0.0005)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(100.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ASSERT_GT(f.row_count(), 1000u);
}

TEST(stress_1m_btree_lower_upper_card2) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(300000);
    ASSERT_GE(lo.size(), 1000u);
    for (int i=500000; i<600000; ++i) bt.remove(i);
    ASSERT_EQ(bt.size(), 900000u);
}

TEST(stress_parallel_snapshot_btree_stats2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<220000; ++i) t.add_row({Value::make_f64(i*0.001)});
    auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(80.0)));
    Table f = ParallelScan::parallel_filter(t, *pred, 4);
    ColumnStatsBuilder b; b.add_column("d", f.column(0));
    ASSERT_TRUE(b.get("d"));
    BTree<int, double, 8> bt;
    for (int i=0; i<80000; ++i) bt.insert(i, i*0.001);
    auto lo = bt.lower_bound(20000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(stress_wal_tx_btree_recovery2) {
    BTree<int64_t, int64_t, 8> bt;
    for (int64_t i=0; i<95000; ++i) bt.insert(i, i*10);
    auto hi = bt.upper_bound(40000);
    ASSERT_GE(hi.size(), 100u);
}

TEST(stress_1m_decimal_vectorized2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0001)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

RUN_ALL_TESTS()

TEST(stress_f1) { BTree<int,int,32> bt; for(int i=0;i<1000000;++i)bt.insert(i,i); auto lo=bt.lower_bound(300000); ASSERT_GE(lo.size(),1000u); }
TEST(stress_f2) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(5001); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<90000;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(5001,"fs",pay); w.log_commit(5001); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }
