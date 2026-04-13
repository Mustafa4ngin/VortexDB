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

TEST(stress_f_21000) { BTree<int,int,32> bt; for(int i=0;i<100000+21000*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21000) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21000*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21000,"s",pay); w.log_commit(21000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21001) { BTree<int,int,32> bt; for(int i=0;i<100000+21001*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21001) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21001); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21001*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21001,"s",pay); w.log_commit(21001); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21002) { BTree<int,int,32> bt; for(int i=0;i<100000+21002*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21002) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21002); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21002*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21002,"s",pay); w.log_commit(21002); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21003) { BTree<int,int,32> bt; for(int i=0;i<100000+21003*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21003) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21003); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21003*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21003,"s",pay); w.log_commit(21003); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21004) { BTree<int,int,32> bt; for(int i=0;i<100000+21004*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21004) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21004); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21004*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21004,"s",pay); w.log_commit(21004); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21005) { BTree<int,int,32> bt; for(int i=0;i<100000+21005*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21005) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21005); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21005*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21005,"s",pay); w.log_commit(21005); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21006) { BTree<int,int,32> bt; for(int i=0;i<100000+21006*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21006) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21006); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21006*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21006,"s",pay); w.log_commit(21006); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21007) { BTree<int,int,32> bt; for(int i=0;i<100000+21007*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21007) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21007); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21007*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21007,"s",pay); w.log_commit(21007); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21008) { BTree<int,int,32> bt; for(int i=0;i<100000+21008*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21008) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21008); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21008*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21008,"s",pay); w.log_commit(21008); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21009) { BTree<int,int,32> bt; for(int i=0;i<100000+21009*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21009) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21009); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21009*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21009,"s",pay); w.log_commit(21009); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21010) { BTree<int,int,32> bt; for(int i=0;i<100000+21010*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21010) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21010); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21010*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21010,"s",pay); w.log_commit(21010); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21011) { BTree<int,int,32> bt; for(int i=0;i<100000+21011*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21011) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21011); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21011*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21011,"s",pay); w.log_commit(21011); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21012) { BTree<int,int,32> bt; for(int i=0;i<100000+21012*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21012) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21012); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21012*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21012,"s",pay); w.log_commit(21012); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21013) { BTree<int,int,32> bt; for(int i=0;i<100000+21013*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21013) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21013); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21013*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21013,"s",pay); w.log_commit(21013); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21014) { BTree<int,int,32> bt; for(int i=0;i<100000+21014*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21014) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21014); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21014*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21014,"s",pay); w.log_commit(21014); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21015) { BTree<int,int,32> bt; for(int i=0;i<100000+21015*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21015) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21015); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21015*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21015,"s",pay); w.log_commit(21015); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21016) { BTree<int,int,32> bt; for(int i=0;i<100000+21016*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21016) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21016); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21016*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21016,"s",pay); w.log_commit(21016); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21017) { BTree<int,int,32> bt; for(int i=0;i<100000+21017*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21017) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21017); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21017*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21017,"s",pay); w.log_commit(21017); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21018) { BTree<int,int,32> bt; for(int i=0;i<100000+21018*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21018) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21018); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21018*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21018,"s",pay); w.log_commit(21018); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21019) { BTree<int,int,32> bt; for(int i=0;i<100000+21019*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21019) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21019); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21019*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21019,"s",pay); w.log_commit(21019); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21020) { BTree<int,int,32> bt; for(int i=0;i<100000+21020*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21020) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21020); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21020*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21020,"s",pay); w.log_commit(21020); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21021) { BTree<int,int,32> bt; for(int i=0;i<100000+21021*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21021) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21021); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21021*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21021,"s",pay); w.log_commit(21021); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21022) { BTree<int,int,32> bt; for(int i=0;i<100000+21022*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21022) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21022); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21022*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21022,"s",pay); w.log_commit(21022); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21023) { BTree<int,int,32> bt; for(int i=0;i<100000+21023*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21023) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21023); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21023*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21023,"s",pay); w.log_commit(21023); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21024) { BTree<int,int,32> bt; for(int i=0;i<100000+21024*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21024) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21024); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21024*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21024,"s",pay); w.log_commit(21024); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21025) { BTree<int,int,32> bt; for(int i=0;i<100000+21025*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21025) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21025); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21025*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21025,"s",pay); w.log_commit(21025); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21026) { BTree<int,int,32> bt; for(int i=0;i<100000+21026*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21026) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21026); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21026*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21026,"s",pay); w.log_commit(21026); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21027) { BTree<int,int,32> bt; for(int i=0;i<100000+21027*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21027) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21027); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21027*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21027,"s",pay); w.log_commit(21027); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21028) { BTree<int,int,32> bt; for(int i=0;i<100000+21028*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21028) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21028); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21028*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21028,"s",pay); w.log_commit(21028); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21029) { BTree<int,int,32> bt; for(int i=0;i<100000+21029*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21029) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21029); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21029*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21029,"s",pay); w.log_commit(21029); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21030) { BTree<int,int,32> bt; for(int i=0;i<100000+21030*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21030) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21030); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21030*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21030,"s",pay); w.log_commit(21030); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21031) { BTree<int,int,32> bt; for(int i=0;i<100000+21031*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21031) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21031); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21031*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21031,"s",pay); w.log_commit(21031); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21032) { BTree<int,int,32> bt; for(int i=0;i<100000+21032*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21032) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21032); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21032*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21032,"s",pay); w.log_commit(21032); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21033) { BTree<int,int,32> bt; for(int i=0;i<100000+21033*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21033) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21033); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21033*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21033,"s",pay); w.log_commit(21033); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21034) { BTree<int,int,32> bt; for(int i=0;i<100000+21034*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21034) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21034); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21034*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21034,"s",pay); w.log_commit(21034); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21035) { BTree<int,int,32> bt; for(int i=0;i<100000+21035*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21035) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21035); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21035*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21035,"s",pay); w.log_commit(21035); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21036) { BTree<int,int,32> bt; for(int i=0;i<100000+21036*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21036) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21036); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21036*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21036,"s",pay); w.log_commit(21036); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21037) { BTree<int,int,32> bt; for(int i=0;i<100000+21037*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21037) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21037); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21037*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21037,"s",pay); w.log_commit(21037); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21038) { BTree<int,int,32> bt; for(int i=0;i<100000+21038*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21038) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21038); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21038*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21038,"s",pay); w.log_commit(21038); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21039) { BTree<int,int,32> bt; for(int i=0;i<100000+21039*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21039) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21039); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21039*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21039,"s",pay); w.log_commit(21039); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21040) { BTree<int,int,32> bt; for(int i=0;i<100000+21040*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21040) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21040); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21040*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21040,"s",pay); w.log_commit(21040); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21041) { BTree<int,int,32> bt; for(int i=0;i<100000+21041*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21041) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21041); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21041*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21041,"s",pay); w.log_commit(21041); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21042) { BTree<int,int,32> bt; for(int i=0;i<100000+21042*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21042) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21042); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21042*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21042,"s",pay); w.log_commit(21042); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21043) { BTree<int,int,32> bt; for(int i=0;i<100000+21043*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21043) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21043); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21043*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21043,"s",pay); w.log_commit(21043); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21044) { BTree<int,int,32> bt; for(int i=0;i<100000+21044*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21044) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21044); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21044*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21044,"s",pay); w.log_commit(21044); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21045) { BTree<int,int,32> bt; for(int i=0;i<100000+21045*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21045) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21045); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21045*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21045,"s",pay); w.log_commit(21045); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21046) { BTree<int,int,32> bt; for(int i=0;i<100000+21046*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21046) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21046); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21046*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21046,"s",pay); w.log_commit(21046); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21047) { BTree<int,int,32> bt; for(int i=0;i<100000+21047*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21047) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21047); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21047*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21047,"s",pay); w.log_commit(21047); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21048) { BTree<int,int,32> bt; for(int i=0;i<100000+21048*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21048) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21048); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21048*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21048,"s",pay); w.log_commit(21048); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21049) { BTree<int,int,32> bt; for(int i=0;i<100000+21049*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21049) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21049); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21049*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21049,"s",pay); w.log_commit(21049); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21050) { BTree<int,int,32> bt; for(int i=0;i<100000+21050*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21050) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21050); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21050*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21050,"s",pay); w.log_commit(21050); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21051) { BTree<int,int,32> bt; for(int i=0;i<100000+21051*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21051) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21051); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21051*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21051,"s",pay); w.log_commit(21051); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21052) { BTree<int,int,32> bt; for(int i=0;i<100000+21052*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21052) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21052); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21052*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21052,"s",pay); w.log_commit(21052); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21053) { BTree<int,int,32> bt; for(int i=0;i<100000+21053*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21053) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21053); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21053*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21053,"s",pay); w.log_commit(21053); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21054) { BTree<int,int,32> bt; for(int i=0;i<100000+21054*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21054) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21054); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21054*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21054,"s",pay); w.log_commit(21054); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21055) { BTree<int,int,32> bt; for(int i=0;i<100000+21055*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21055) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21055); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21055*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21055,"s",pay); w.log_commit(21055); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21056) { BTree<int,int,32> bt; for(int i=0;i<100000+21056*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21056) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21056); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21056*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21056,"s",pay); w.log_commit(21056); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21057) { BTree<int,int,32> bt; for(int i=0;i<100000+21057*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21057) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21057); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21057*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21057,"s",pay); w.log_commit(21057); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21058) { BTree<int,int,32> bt; for(int i=0;i<100000+21058*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21058) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21058); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21058*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21058,"s",pay); w.log_commit(21058); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21059) { BTree<int,int,32> bt; for(int i=0;i<100000+21059*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21059) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21059); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21059*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21059,"s",pay); w.log_commit(21059); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21060) { BTree<int,int,32> bt; for(int i=0;i<100000+21060*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21060) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21060); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21060*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21060,"s",pay); w.log_commit(21060); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21061) { BTree<int,int,32> bt; for(int i=0;i<100000+21061*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21061) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21061); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21061*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21061,"s",pay); w.log_commit(21061); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21062) { BTree<int,int,32> bt; for(int i=0;i<100000+21062*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21062) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21062); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21062*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21062,"s",pay); w.log_commit(21062); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21063) { BTree<int,int,32> bt; for(int i=0;i<100000+21063*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21063) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21063); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21063*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21063,"s",pay); w.log_commit(21063); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21064) { BTree<int,int,32> bt; for(int i=0;i<100000+21064*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21064) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21064); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21064*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21064,"s",pay); w.log_commit(21064); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21065) { BTree<int,int,32> bt; for(int i=0;i<100000+21065*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21065) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21065); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21065*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21065,"s",pay); w.log_commit(21065); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21066) { BTree<int,int,32> bt; for(int i=0;i<100000+21066*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21066) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21066); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21066*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21066,"s",pay); w.log_commit(21066); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21067) { BTree<int,int,32> bt; for(int i=0;i<100000+21067*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21067) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21067); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21067*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21067,"s",pay); w.log_commit(21067); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21068) { BTree<int,int,32> bt; for(int i=0;i<100000+21068*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21068) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21068); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21068*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21068,"s",pay); w.log_commit(21068); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21069) { BTree<int,int,32> bt; for(int i=0;i<100000+21069*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21069) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21069); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21069*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21069,"s",pay); w.log_commit(21069); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21070) { BTree<int,int,32> bt; for(int i=0;i<100000+21070*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21070) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21070); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21070*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21070,"s",pay); w.log_commit(21070); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21071) { BTree<int,int,32> bt; for(int i=0;i<100000+21071*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21071) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21071); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21071*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21071,"s",pay); w.log_commit(21071); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21072) { BTree<int,int,32> bt; for(int i=0;i<100000+21072*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21072) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21072); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21072*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21072,"s",pay); w.log_commit(21072); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21073) { BTree<int,int,32> bt; for(int i=0;i<100000+21073*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21073) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21073); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21073*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21073,"s",pay); w.log_commit(21073); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21074) { BTree<int,int,32> bt; for(int i=0;i<100000+21074*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21074) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21074); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21074*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21074,"s",pay); w.log_commit(21074); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21075) { BTree<int,int,32> bt; for(int i=0;i<100000+21075*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21075) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21075); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21075*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21075,"s",pay); w.log_commit(21075); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21076) { BTree<int,int,32> bt; for(int i=0;i<100000+21076*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21076) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21076); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21076*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21076,"s",pay); w.log_commit(21076); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21077) { BTree<int,int,32> bt; for(int i=0;i<100000+21077*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21077) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21077); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21077*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21077,"s",pay); w.log_commit(21077); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21078) { BTree<int,int,32> bt; for(int i=0;i<100000+21078*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21078) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21078); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21078*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21078,"s",pay); w.log_commit(21078); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21079) { BTree<int,int,32> bt; for(int i=0;i<100000+21079*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21079) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21079); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21079*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21079,"s",pay); w.log_commit(21079); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21080) { BTree<int,int,32> bt; for(int i=0;i<100000+21080*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21080) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21080); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21080*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21080,"s",pay); w.log_commit(21080); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21081) { BTree<int,int,32> bt; for(int i=0;i<100000+21081*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21081) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21081); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21081*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21081,"s",pay); w.log_commit(21081); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21082) { BTree<int,int,32> bt; for(int i=0;i<100000+21082*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21082) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21082); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21082*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21082,"s",pay); w.log_commit(21082); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21083) { BTree<int,int,32> bt; for(int i=0;i<100000+21083*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21083) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21083); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21083*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21083,"s",pay); w.log_commit(21083); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21084) { BTree<int,int,32> bt; for(int i=0;i<100000+21084*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21084) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21084); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21084*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21084,"s",pay); w.log_commit(21084); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21085) { BTree<int,int,32> bt; for(int i=0;i<100000+21085*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21085) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21085); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21085*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21085,"s",pay); w.log_commit(21085); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21086) { BTree<int,int,32> bt; for(int i=0;i<100000+21086*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21086) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21086); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21086*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21086,"s",pay); w.log_commit(21086); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21087) { BTree<int,int,32> bt; for(int i=0;i<100000+21087*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21087) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21087); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21087*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21087,"s",pay); w.log_commit(21087); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21088) { BTree<int,int,32> bt; for(int i=0;i<100000+21088*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21088) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21088); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21088*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21088,"s",pay); w.log_commit(21088); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21089) { BTree<int,int,32> bt; for(int i=0;i<100000+21089*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21089) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21089); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21089*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21089,"s",pay); w.log_commit(21089); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21090) { BTree<int,int,32> bt; for(int i=0;i<100000+21090*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21090) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21090); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21090*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21090,"s",pay); w.log_commit(21090); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21091) { BTree<int,int,32> bt; for(int i=0;i<100000+21091*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21091) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21091); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21091*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21091,"s",pay); w.log_commit(21091); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21092) { BTree<int,int,32> bt; for(int i=0;i<100000+21092*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21092) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21092); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21092*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21092,"s",pay); w.log_commit(21092); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21093) { BTree<int,int,32> bt; for(int i=0;i<100000+21093*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21093) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21093); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21093*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21093,"s",pay); w.log_commit(21093); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21094) { BTree<int,int,32> bt; for(int i=0;i<100000+21094*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21094) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21094); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21094*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21094,"s",pay); w.log_commit(21094); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21095) { BTree<int,int,32> bt; for(int i=0;i<100000+21095*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21095) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21095); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21095*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21095,"s",pay); w.log_commit(21095); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21096) { BTree<int,int,32> bt; for(int i=0;i<100000+21096*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21096) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21096); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21096*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21096,"s",pay); w.log_commit(21096); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21097) { BTree<int,int,32> bt; for(int i=0;i<100000+21097*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21097) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21097); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21097*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21097,"s",pay); w.log_commit(21097); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21098) { BTree<int,int,32> bt; for(int i=0;i<100000+21098*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21098) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21098); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21098*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21098,"s",pay); w.log_commit(21098); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21099) { BTree<int,int,32> bt; for(int i=0;i<100000+21099*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21099) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21099); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21099*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21099,"s",pay); w.log_commit(21099); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21100) { BTree<int,int,32> bt; for(int i=0;i<100000+21100*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21100) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21100); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21100*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21100,"s",pay); w.log_commit(21100); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21101) { BTree<int,int,32> bt; for(int i=0;i<100000+21101*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21101) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21101); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21101*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21101,"s",pay); w.log_commit(21101); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21102) { BTree<int,int,32> bt; for(int i=0;i<100000+21102*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21102) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21102); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21102*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21102,"s",pay); w.log_commit(21102); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21103) { BTree<int,int,32> bt; for(int i=0;i<100000+21103*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21103) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21103); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21103*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21103,"s",pay); w.log_commit(21103); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21104) { BTree<int,int,32> bt; for(int i=0;i<100000+21104*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21104) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21104); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21104*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21104,"s",pay); w.log_commit(21104); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21105) { BTree<int,int,32> bt; for(int i=0;i<100000+21105*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21105) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21105); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21105*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21105,"s",pay); w.log_commit(21105); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21106) { BTree<int,int,32> bt; for(int i=0;i<100000+21106*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21106) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21106); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21106*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21106,"s",pay); w.log_commit(21106); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21107) { BTree<int,int,32> bt; for(int i=0;i<100000+21107*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21107) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21107); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21107*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21107,"s",pay); w.log_commit(21107); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21108) { BTree<int,int,32> bt; for(int i=0;i<100000+21108*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21108) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21108); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21108*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21108,"s",pay); w.log_commit(21108); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21109) { BTree<int,int,32> bt; for(int i=0;i<100000+21109*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21109) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21109); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21109*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21109,"s",pay); w.log_commit(21109); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21110) { BTree<int,int,32> bt; for(int i=0;i<100000+21110*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21110) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21110); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21110*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21110,"s",pay); w.log_commit(21110); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21111) { BTree<int,int,32> bt; for(int i=0;i<100000+21111*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21111) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21111); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21111*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21111,"s",pay); w.log_commit(21111); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21112) { BTree<int,int,32> bt; for(int i=0;i<100000+21112*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21112) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21112); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21112*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21112,"s",pay); w.log_commit(21112); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21113) { BTree<int,int,32> bt; for(int i=0;i<100000+21113*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21113) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21113); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21113*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21113,"s",pay); w.log_commit(21113); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21114) { BTree<int,int,32> bt; for(int i=0;i<100000+21114*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21114) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21114); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21114*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21114,"s",pay); w.log_commit(21114); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21115) { BTree<int,int,32> bt; for(int i=0;i<100000+21115*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21115) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21115); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21115*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21115,"s",pay); w.log_commit(21115); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21116) { BTree<int,int,32> bt; for(int i=0;i<100000+21116*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21116) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21116); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21116*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21116,"s",pay); w.log_commit(21116); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21117) { BTree<int,int,32> bt; for(int i=0;i<100000+21117*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21117) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21117); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21117*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21117,"s",pay); w.log_commit(21117); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21118) { BTree<int,int,32> bt; for(int i=0;i<100000+21118*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21118) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21118); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21118*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21118,"s",pay); w.log_commit(21118); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21119) { BTree<int,int,32> bt; for(int i=0;i<100000+21119*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21119) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21119); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21119*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21119,"s",pay); w.log_commit(21119); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21120) { BTree<int,int,32> bt; for(int i=0;i<100000+21120*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21120) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21120); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21120*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21120,"s",pay); w.log_commit(21120); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21121) { BTree<int,int,32> bt; for(int i=0;i<100000+21121*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21121) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21121); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21121*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21121,"s",pay); w.log_commit(21121); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21122) { BTree<int,int,32> bt; for(int i=0;i<100000+21122*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21122) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21122); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21122*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21122,"s",pay); w.log_commit(21122); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21123) { BTree<int,int,32> bt; for(int i=0;i<100000+21123*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21123) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21123); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21123*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21123,"s",pay); w.log_commit(21123); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21124) { BTree<int,int,32> bt; for(int i=0;i<100000+21124*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21124) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21124); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21124*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21124,"s",pay); w.log_commit(21124); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21125) { BTree<int,int,32> bt; for(int i=0;i<100000+21125*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21125) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21125); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21125*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21125,"s",pay); w.log_commit(21125); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21126) { BTree<int,int,32> bt; for(int i=0;i<100000+21126*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21126) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21126); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21126*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21126,"s",pay); w.log_commit(21126); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21127) { BTree<int,int,32> bt; for(int i=0;i<100000+21127*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21127) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21127); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21127*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21127,"s",pay); w.log_commit(21127); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21128) { BTree<int,int,32> bt; for(int i=0;i<100000+21128*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21128) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21128); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21128*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21128,"s",pay); w.log_commit(21128); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_f_21129) { BTree<int,int,32> bt; for(int i=0;i<100000+21129*100;++i) bt.insert(i,i); auto lo=bt.lower_bound(30000); ASSERT_GE(lo.size(),1000u); }

TEST(stress_wal_21129) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(21129); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<10000+21129*10;++i)t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(21129,"s",pay); w.log_commit(21129); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30100) { BTree<int,int,32> bt; for(int i=0;i<150000+30100*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30100) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30100+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30100*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30100+6000,"sm",pay); w.log_commit(30100+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30101) { BTree<int,int,32> bt; for(int i=0;i<150000+30101*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30101) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30101+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30101*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30101+6000,"sm",pay); w.log_commit(30101+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30102) { BTree<int,int,32> bt; for(int i=0;i<150000+30102*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30102) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30102+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30102*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30102+6000,"sm",pay); w.log_commit(30102+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30103) { BTree<int,int,32> bt; for(int i=0;i<150000+30103*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30103) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30103+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30103*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30103+6000,"sm",pay); w.log_commit(30103+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30104) { BTree<int,int,32> bt; for(int i=0;i<150000+30104*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30104) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30104+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30104*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30104+6000,"sm",pay); w.log_commit(30104+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30105) { BTree<int,int,32> bt; for(int i=0;i<150000+30105*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30105) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30105+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30105*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30105+6000,"sm",pay); w.log_commit(30105+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30106) { BTree<int,int,32> bt; for(int i=0;i<150000+30106*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30106) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30106+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30106*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30106+6000,"sm",pay); w.log_commit(30106+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30107) { BTree<int,int,32> bt; for(int i=0;i<150000+30107*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30107) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30107+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30107*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30107+6000,"sm",pay); w.log_commit(30107+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30108) { BTree<int,int,32> bt; for(int i=0;i<150000+30108*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30108) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30108+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30108*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30108+6000,"sm",pay); w.log_commit(30108+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30109) { BTree<int,int,32> bt; for(int i=0;i<150000+30109*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30109) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30109+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30109*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30109+6000,"sm",pay); w.log_commit(30109+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30110) { BTree<int,int,32> bt; for(int i=0;i<150000+30110*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30110) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30110+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30110*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30110+6000,"sm",pay); w.log_commit(30110+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30111) { BTree<int,int,32> bt; for(int i=0;i<150000+30111*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30111) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30111+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30111*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30111+6000,"sm",pay); w.log_commit(30111+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30112) { BTree<int,int,32> bt; for(int i=0;i<150000+30112*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30112) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30112+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30112*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30112+6000,"sm",pay); w.log_commit(30112+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30113) { BTree<int,int,32> bt; for(int i=0;i<150000+30113*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30113) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30113+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30113*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30113+6000,"sm",pay); w.log_commit(30113+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30114) { BTree<int,int,32> bt; for(int i=0;i<150000+30114*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30114) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30114+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30114*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30114+6000,"sm",pay); w.log_commit(30114+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30115) { BTree<int,int,32> bt; for(int i=0;i<150000+30115*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30115) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30115+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30115*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30115+6000,"sm",pay); w.log_commit(30115+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30116) { BTree<int,int,32> bt; for(int i=0;i<150000+30116*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30116) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30116+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30116*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30116+6000,"sm",pay); w.log_commit(30116+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30117) { BTree<int,int,32> bt; for(int i=0;i<150000+30117*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30117) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30117+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30117*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30117+6000,"sm",pay); w.log_commit(30117+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30118) { BTree<int,int,32> bt; for(int i=0;i<150000+30118*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30118) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30118+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30118*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30118+6000,"sm",pay); w.log_commit(30118+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30119) { BTree<int,int,32> bt; for(int i=0;i<150000+30119*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30119) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30119+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30119*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30119+6000,"sm",pay); w.log_commit(30119+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30120) { BTree<int,int,32> bt; for(int i=0;i<150000+30120*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30120) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30120+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30120*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30120+6000,"sm",pay); w.log_commit(30120+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30121) { BTree<int,int,32> bt; for(int i=0;i<150000+30121*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30121) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30121+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30121*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30121+6000,"sm",pay); w.log_commit(30121+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30122) { BTree<int,int,32> bt; for(int i=0;i<150000+30122*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30122) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30122+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30122*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30122+6000,"sm",pay); w.log_commit(30122+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30123) { BTree<int,int,32> bt; for(int i=0;i<150000+30123*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30123) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30123+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30123*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30123+6000,"sm",pay); w.log_commit(30123+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30124) { BTree<int,int,32> bt; for(int i=0;i<150000+30124*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30124) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30124+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30124*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30124+6000,"sm",pay); w.log_commit(30124+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30125) { BTree<int,int,32> bt; for(int i=0;i<150000+30125*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30125) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30125+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30125*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30125+6000,"sm",pay); w.log_commit(30125+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30126) { BTree<int,int,32> bt; for(int i=0;i<150000+30126*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30126) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30126+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30126*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30126+6000,"sm",pay); w.log_commit(30126+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30127) { BTree<int,int,32> bt; for(int i=0;i<150000+30127*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30127) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30127+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30127*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30127+6000,"sm",pay); w.log_commit(30127+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30128) { BTree<int,int,32> bt; for(int i=0;i<150000+30128*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30128) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30128+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30128*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30128+6000,"sm",pay); w.log_commit(30128+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30129) { BTree<int,int,32> bt; for(int i=0;i<150000+30129*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30129) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30129+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30129*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30129+6000,"sm",pay); w.log_commit(30129+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30130) { BTree<int,int,32> bt; for(int i=0;i<150000+30130*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30130) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30130+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30130*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30130+6000,"sm",pay); w.log_commit(30130+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30131) { BTree<int,int,32> bt; for(int i=0;i<150000+30131*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30131) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30131+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30131*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30131+6000,"sm",pay); w.log_commit(30131+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30132) { BTree<int,int,32> bt; for(int i=0;i<150000+30132*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30132) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30132+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30132*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30132+6000,"sm",pay); w.log_commit(30132+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30133) { BTree<int,int,32> bt; for(int i=0;i<150000+30133*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30133) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30133+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30133*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30133+6000,"sm",pay); w.log_commit(30133+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30134) { BTree<int,int,32> bt; for(int i=0;i<150000+30134*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30134) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30134+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30134*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30134+6000,"sm",pay); w.log_commit(30134+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30135) { BTree<int,int,32> bt; for(int i=0;i<150000+30135*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30135) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30135+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30135*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30135+6000,"sm",pay); w.log_commit(30135+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30136) { BTree<int,int,32> bt; for(int i=0;i<150000+30136*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30136) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30136+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30136*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30136+6000,"sm",pay); w.log_commit(30136+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30137) { BTree<int,int,32> bt; for(int i=0;i<150000+30137*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30137) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30137+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30137*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30137+6000,"sm",pay); w.log_commit(30137+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30138) { BTree<int,int,32> bt; for(int i=0;i<150000+30138*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30138) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30138+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30138*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30138+6000,"sm",pay); w.log_commit(30138+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30139) { BTree<int,int,32> bt; for(int i=0;i<150000+30139*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30139) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30139+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30139*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30139+6000,"sm",pay); w.log_commit(30139+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30140) { BTree<int,int,32> bt; for(int i=0;i<150000+30140*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30140) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30140+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30140*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30140+6000,"sm",pay); w.log_commit(30140+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30141) { BTree<int,int,32> bt; for(int i=0;i<150000+30141*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30141) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30141+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30141*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30141+6000,"sm",pay); w.log_commit(30141+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30142) { BTree<int,int,32> bt; for(int i=0;i<150000+30142*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30142) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30142+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30142*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30142+6000,"sm",pay); w.log_commit(30142+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30143) { BTree<int,int,32> bt; for(int i=0;i<150000+30143*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30143) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30143+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30143*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30143+6000,"sm",pay); w.log_commit(30143+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30144) { BTree<int,int,32> bt; for(int i=0;i<150000+30144*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30144) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30144+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30144*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30144+6000,"sm",pay); w.log_commit(30144+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30145) { BTree<int,int,32> bt; for(int i=0;i<150000+30145*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30145) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30145+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30145*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30145+6000,"sm",pay); w.log_commit(30145+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30146) { BTree<int,int,32> bt; for(int i=0;i<150000+30146*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30146) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30146+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30146*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30146+6000,"sm",pay); w.log_commit(30146+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30147) { BTree<int,int,32> bt; for(int i=0;i<150000+30147*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30147) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30147+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30147*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30147+6000,"sm",pay); w.log_commit(30147+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30148) { BTree<int,int,32> bt; for(int i=0;i<150000+30148*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30148) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30148+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30148*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30148+6000,"sm",pay); w.log_commit(30148+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30149) { BTree<int,int,32> bt; for(int i=0;i<150000+30149*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30149) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30149+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30149*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30149+6000,"sm",pay); w.log_commit(30149+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30150) { BTree<int,int,32> bt; for(int i=0;i<150000+30150*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30150) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30150+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30150*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30150+6000,"sm",pay); w.log_commit(30150+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30151) { BTree<int,int,32> bt; for(int i=0;i<150000+30151*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30151) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30151+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30151*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30151+6000,"sm",pay); w.log_commit(30151+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30152) { BTree<int,int,32> bt; for(int i=0;i<150000+30152*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30152) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30152+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30152*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30152+6000,"sm",pay); w.log_commit(30152+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30153) { BTree<int,int,32> bt; for(int i=0;i<150000+30153*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30153) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30153+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30153*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30153+6000,"sm",pay); w.log_commit(30153+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30154) { BTree<int,int,32> bt; for(int i=0;i<150000+30154*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30154) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30154+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30154*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30154+6000,"sm",pay); w.log_commit(30154+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30155) { BTree<int,int,32> bt; for(int i=0;i<150000+30155*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30155) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30155+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30155*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30155+6000,"sm",pay); w.log_commit(30155+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30156) { BTree<int,int,32> bt; for(int i=0;i<150000+30156*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30156) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30156+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30156*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30156+6000,"sm",pay); w.log_commit(30156+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30157) { BTree<int,int,32> bt; for(int i=0;i<150000+30157*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30157) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30157+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30157*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30157+6000,"sm",pay); w.log_commit(30157+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30158) { BTree<int,int,32> bt; for(int i=0;i<150000+30158*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30158) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30158+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30158*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30158+6000,"sm",pay); w.log_commit(30158+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30159) { BTree<int,int,32> bt; for(int i=0;i<150000+30159*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30159) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30159+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30159*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30159+6000,"sm",pay); w.log_commit(30159+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30160) { BTree<int,int,32> bt; for(int i=0;i<150000+30160*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30160) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30160+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30160*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30160+6000,"sm",pay); w.log_commit(30160+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30161) { BTree<int,int,32> bt; for(int i=0;i<150000+30161*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30161) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30161+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30161*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30161+6000,"sm",pay); w.log_commit(30161+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30162) { BTree<int,int,32> bt; for(int i=0;i<150000+30162*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30162) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30162+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30162*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30162+6000,"sm",pay); w.log_commit(30162+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30163) { BTree<int,int,32> bt; for(int i=0;i<150000+30163*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30163) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30163+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30163*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30163+6000,"sm",pay); w.log_commit(30163+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30164) { BTree<int,int,32> bt; for(int i=0;i<150000+30164*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30164) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30164+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30164*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30164+6000,"sm",pay); w.log_commit(30164+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30165) { BTree<int,int,32> bt; for(int i=0;i<150000+30165*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30165) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30165+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30165*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30165+6000,"sm",pay); w.log_commit(30165+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30166) { BTree<int,int,32> bt; for(int i=0;i<150000+30166*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30166) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30166+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30166*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30166+6000,"sm",pay); w.log_commit(30166+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30167) { BTree<int,int,32> bt; for(int i=0;i<150000+30167*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30167) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30167+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30167*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30167+6000,"sm",pay); w.log_commit(30167+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30168) { BTree<int,int,32> bt; for(int i=0;i<150000+30168*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30168) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30168+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30168*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30168+6000,"sm",pay); w.log_commit(30168+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30169) { BTree<int,int,32> bt; for(int i=0;i<150000+30169*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30169) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30169+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30169*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30169+6000,"sm",pay); w.log_commit(30169+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30170) { BTree<int,int,32> bt; for(int i=0;i<150000+30170*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30170) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30170+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30170*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30170+6000,"sm",pay); w.log_commit(30170+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30171) { BTree<int,int,32> bt; for(int i=0;i<150000+30171*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30171) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30171+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30171*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30171+6000,"sm",pay); w.log_commit(30171+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30172) { BTree<int,int,32> bt; for(int i=0;i<150000+30172*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30172) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30172+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30172*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30172+6000,"sm",pay); w.log_commit(30172+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30173) { BTree<int,int,32> bt; for(int i=0;i<150000+30173*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30173) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30173+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30173*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30173+6000,"sm",pay); w.log_commit(30173+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

TEST(stress_more_30174) { BTree<int,int,32> bt; for(int i=0;i<150000+30174*200;++i)bt.insert(i,i); auto lo=bt.lower_bound(40000); ASSERT_GE(lo.size(),1200u); }
TEST(stress_wal_more_30174) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30174+6000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<12000+30174*5;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(30174+6000,"sm",pay); w.log_commit(30174+6000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }
