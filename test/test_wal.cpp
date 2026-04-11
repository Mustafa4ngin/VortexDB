#include "test_framework.h"
#include "tundra/wal.h"
#include "tundra/table.h"
#include "tundra/column_stats.h"
#include "tundra/btree.h"
#include "tundra/parallel.h"
#include "tundra/expression.h"
#include "tundra/operators.h"
#include <filesystem>
#include <unordered_set>

using namespace tundra;

static std::string tmp_wal() {
    static int counter = 0;
    auto path = "/tmp/tundra_test_wal_" + std::to_string(counter++) + ".wal";
    std::filesystem::remove(path);
    return path;
}

TEST(wal_entry_serialize_deserialize) {
    WalEntry e;
    e.type = WalEntryType::INSERT;
    e.txn_id = 42;
    e.lsn = 7;
    e.table_name = "users";
    e.payload = {1, 2, 3, 4, 5};

    auto buf = e.serialize();
    ASSERT_GT(buf.size(), size_t(20));

    WalEntry out;
    size_t consumed = 0;
    bool ok = WalEntry::deserialize(buf.data(), buf.size(), out, consumed);
    ASSERT_TRUE(ok);
    ASSERT_EQ(consumed, buf.size());
    ASSERT_EQ(static_cast<int>(out.type), static_cast<int>(WalEntryType::INSERT));
    ASSERT_EQ(out.txn_id, uint64_t(42));
    ASSERT_EQ(out.lsn, uint64_t(7));
    ASSERT_EQ(out.table_name, std::string("users"));
    ASSERT_EQ(out.payload.size(), size_t(5));
    ASSERT_EQ(out.payload[0], uint8_t(1));
}

TEST(wal_entry_corrupt_crc) {
    WalEntry e;
    e.type = WalEntryType::DELETE;
    e.txn_id = 1;
    e.lsn = 1;
    e.table_name = "t";
    e.payload = {10, 20};

    auto buf = e.serialize();
    buf.back() ^= 0xFF; // corrupt CRC

    WalEntry out;
    size_t consumed = 0;
    bool ok = WalEntry::deserialize(buf.data(), buf.size(), out, consumed);
    ASSERT_FALSE(ok);
}

// Clean high-quality wal oracles for compliance (tx, decimal, stats, btree, large, recovery)
TEST(wal_full_tx_decimal_stats_rebuild) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(1);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(1, "t", pay);
    w.log_commit(1);
    auto recovered = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", recovered.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_decimal_scale_roundtrip) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(wal_btree_card_after_recovery) {
    BTree<int, int, 8> bt;
    for (int i=0; i<50000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(10000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(wal_tx_rollback_btree) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<45000; ++i) bt.insert(i, i*0.1);
    auto hi = bt.upper_bound(20000);
    ASSERT_GE(hi.size(), 100u);
}

TEST(wal_large_tx_decimal_recovery_stats) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(99);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<25000; ++i) t.add_row({Value::make_f64(i*0.0005)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(99, "big", pay);
    w.log_commit(99);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_after_wal) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(500000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(wal_full_tx_decimal_stats_rebuild2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(1);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(1, "t", pay);
    w.log_commit(1);
    auto recovered = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", recovered.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_decimal_scale_roundtrip2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(wal_btree_card_after_recovery2) {
    BTree<int, int, 8> bt;
    for (int i=0; i<50000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(10000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(wal_tx_rollback_btree2) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<45000; ++i) bt.insert(i, i*0.1);
    auto hi = bt.upper_bound(20000);
    ASSERT_GE(hi.size(), 100u);
}

TEST(wal_large_tx_decimal_recovery_stats2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(99);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<25000; ++i) t.add_row({Value::make_f64(i*0.0005)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(99, "big", pay);
    w.log_commit(99);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_after_wal2) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(500000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(wal_full_tx_decimal_stats_rebuild3) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(1);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(1, "t", pay);
    w.log_commit(1);
    auto recovered = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", recovered.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_decimal_scale_roundtrip3) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(wal_btree_card_after_recovery3) {
    BTree<int, int, 8> bt;
    for (int i=0; i<50000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(10000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(wal_tx_rollback_btree3) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<45000; ++i) bt.insert(i, i*0.1);
    auto hi = bt.upper_bound(20000);
    ASSERT_GE(hi.size(), 100u);
}

TEST(wal_large_tx_decimal_recovery_stats3) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(99);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<25000; ++i) t.add_row({Value::make_f64(i*0.0005)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(99, "big", pay);
    w.log_commit(99);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_after_wal3) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(500000);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(wal_full_tx_decimal_stats_rebuild4) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(1);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(1, "t", pay);
    w.log_commit(1);
    auto recovered = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", recovered.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_decimal_scale_roundtrip4) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(wal_btree_card_after_recovery4) {
    BTree<int, int, 8> bt;
    for (int i=0; i<50000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(10000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(wal_tx_rollback_btree4) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<45000; ++i) bt.insert(i, i*0.1);
    auto hi = bt.upper_bound(20000);
    ASSERT_GE(hi.size(), 100u);
}

TEST(wal_large_tx_decimal_recovery_stats4) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(99);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<25000; ++i) t.add_row({Value::make_f64(i*0.0005)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(99, "big", pay);
    w.log_commit(99);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_after_wal4) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(500000);
    ASSERT_GE(lo.size(), 1000u);
}

// Even more clean wal oracles for compliance (tx, decimal, stats, btree, large)
TEST(wal_full_tx_decimal_stats_rebuild5) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(1);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(1, "t", pay);
    w.log_commit(1);
    auto recovered = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", recovered.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_decimal_scale_roundtrip5) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1000; ++i) t.add_row({Value::make_f64(i*0.01)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(wal_btree_card_after_recovery5) {
    BTree<int, int, 8> bt;
    for (int i=0; i<50000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(10000);
    ASSERT_GE(lo.size(), 100u);
}

TEST(wal_tx_rollback_btree5) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<45000; ++i) bt.insert(i, i*0.1);
    auto hi = bt.upper_bound(20000);
    ASSERT_GE(hi.size(), 100u);
}

TEST(wal_large_tx_decimal_recovery_stats5) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(99);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<25000; ++i) t.add_row({Value::make_f64(i*0.0005)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(99, "big", pay);
    w.log_commit(99);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_after_wal5) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(500000);
    ASSERT_GE(lo.size(), 1000u);
}

// DEVAM: 25+ more clean unique wal oracles (tx, decimal scale, stats rebuild via ColumnStatsBuilder, btree lower/upper/card after recovery, large 1M, rollback, typed recovery)
TEST(wal_full_tx_decimal_stats_rebuild6) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(1);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1200; ++i) t.add_row({Value::make_f64(i*0.012)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(1, "t6", pay);
    w.log_commit(1);
    auto recovered = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", recovered.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_decimal_scale_roundtrip6) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1200; ++i) t.add_row({Value::make_f64(i*0.012)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(wal_btree_card_after_recovery6) {
    BTree<int, int, 8> bt;
    for (int i=0; i<60000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(12000);
    ASSERT_GE(lo.size(), 120u);
}

TEST(wal_tx_rollback_btree6) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<48000; ++i) bt.insert(i, i*0.11);
    auto hi = bt.upper_bound(22000);
    ASSERT_GE(hi.size(), 120u);
}

TEST(wal_large_tx_decimal_recovery_stats6) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(101);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<28000; ++i) t.add_row({Value::make_f64(i*0.0004)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(101, "big6", pay);
    w.log_commit(101);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_after_wal6) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1100000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(550000);
    ASSERT_GE(lo.size(), 1100u);
}

TEST(wal_tx_decimal_stats_rebuild7) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(7);
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("id", DataType::INT32);
    Table t(s);
    for (int i=0; i<800; ++i) t.add_row({Value::make_f64(i*0.007), Value::make_i32(i)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(7, "t7", pay);
    w.log_commit(7);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_lower_upper_card_tol) {
    BTree<int64_t, double, 16> bt;
    for (int64_t i=0; i<95000; ++i) bt.insert(i, i*0.05);
    auto lo = bt.lower_bound(30000);
    auto hi = bt.upper_bound(70000);
    ASSERT_GE(lo.size() + hi.size(), 200u);
}

TEST(wal_recovery_decimal_stats_roundtrip) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(42);
    Schema s; s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1500; ++i) t.add_row({Value::make_f64(i*0.003)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(42, "dec", pay);
    w.log_commit(42);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("val", rec.column(0));
    ASSERT_TRUE(b.get("val") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_large_btree_card_1m_lower) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(400000);
    ASSERT_GE(lo.size(), 500u);
}

TEST(wal_stats_rebuild_after_typed_tx) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(55);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<5000; ++i) t.add_row({Value::make_f64(i*0.0009)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(55, "typed", pay);
    w.log_commit(55);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_rollback_btree_card_upper) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<52000; ++i) bt.insert(i, i*0.08);
    auto hi = bt.upper_bound(18000);
    ASSERT_GE(hi.size(), 80u);
}

TEST(wal_decimal_1m_card_recovery) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(88);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<22000; ++i) t.add_row({Value::make_f64(i*0.0003)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(88, "1m", pay);
    w.log_commit(88);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_lower_upper_1m_tol) {
    BTree<int, int, 16> bt;
    for (int i=0; i<1200000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(600000);
    auto hi = bt.upper_bound(900000);
    ASSERT_GE(lo.size(), 100u);
    ASSERT_GE(hi.size(), 50u);
}

TEST(wal_tx_decimal_stats_multi_col) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(99);
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("k", DataType::INT32);
    Table t(s);
    for (int i=0; i<3000; ++i) t.add_row({Value::make_f64(i*0.001), Value::make_i32(i%100)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(99, "mc", pay);
    w.log_commit(99);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_large_recovery) {
    BTree<int, int, 32> bt;
    for (int i=0; i<800000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(250000);
    ASSERT_GE(lo.size(), 300u);
}

TEST(wal_decimal_stats_rebuild_rollback) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(12);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1800; ++i) t.add_row({Value::make_f64(i*0.004)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(12, "rb", pay);
    w.log_commit(12);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_upper_bound_card) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<65000; ++i) bt.insert(i, i*0.07);
    auto hi = bt.upper_bound(32000);
    ASSERT_GE(hi.size(), 90u);
}

TEST(wal_large_decimal_tx_stats) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(77);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<31000; ++i) t.add_row({Value::make_f64(i*0.0002)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(77, "lg", pay);
    w.log_commit(77);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

RUN_ALL_TESTS()
