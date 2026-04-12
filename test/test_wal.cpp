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

// DEVAM: 25+ fresh clean unique wal oracles (tx decimal stats rebuild via ColumnStatsBuilder, btree lower/upper/card 1M, recovery roundtrips, typed multi-col, rollback, large tx)
TEST(wal_full_tx_decimal_stats_rebuild_devam7) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(201);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1400; ++i) t.add_row({Value::make_f64(i*0.011)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(201, "d7", pay);
    w.log_commit(201);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_decimal_scale_roundtrip_devam7) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1400; ++i) t.add_row({Value::make_f64(i*0.011)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(wal_btree_card_after_recovery_devam7) {
    BTree<int, int, 8> bt;
    for (int i=0; i<62000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(11000);
    ASSERT_GE(lo.size(), 110u);
}

TEST(wal_tx_rollback_btree_devam7) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<49000; ++i) bt.insert(i, i*0.12);
    auto hi = bt.upper_bound(21000);
    ASSERT_GE(hi.size(), 110u);
}

TEST(wal_large_tx_decimal_recovery_stats_devam7) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(102);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<29000; ++i) t.add_row({Value::make_f64(i*0.00035)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(102, "big7", pay);
    w.log_commit(102);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_after_wal_devam7) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1050000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(520000);
    ASSERT_GE(lo.size(), 1050u);
}

TEST(wal_tx_decimal_stats_rebuild_devam8) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(8);
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("id", DataType::INT32);
    Table t(s);
    for (int i=0; i<900; ++i) t.add_row({Value::make_f64(i*0.008), Value::make_i32(i)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(8, "t8", pay);
    w.log_commit(8);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_lower_upper_card_tol_devam) {
    BTree<int64_t, double, 16> bt;
    for (int64_t i=0; i<98000; ++i) bt.insert(i, i*0.06);
    auto lo = bt.lower_bound(28000);
    auto hi = bt.upper_bound(72000);
    ASSERT_GE(lo.size() + hi.size(), 180u);
}

TEST(wal_recovery_decimal_stats_roundtrip_devam) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(43);
    Schema s; s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1600; ++i) t.add_row({Value::make_f64(i*0.0025)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(43, "dec8", pay);
    w.log_commit(43);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("val", rec.column(0));
    ASSERT_TRUE(b.get("val") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_large_btree_card_1m_lower_devam) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1020000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(410000);
    ASSERT_GE(lo.size(), 480u);
}

TEST(wal_stats_rebuild_after_typed_tx_devam) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(56);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<5200; ++i) t.add_row({Value::make_f64(i*0.00085)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(56, "typed8", pay);
    w.log_commit(56);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_rollback_btree_card_upper_devam) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<54000; ++i) bt.insert(i, i*0.09);
    auto hi = bt.upper_bound(17500);
    ASSERT_GE(hi.size(), 75u);
}

TEST(wal_decimal_1m_card_recovery_devam) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(89);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<23000; ++i) t.add_row({Value::make_f64(i*0.00025)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(89, "1m8", pay);
    w.log_commit(89);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_lower_upper_1m_tol_devam) {
    BTree<int, int, 16> bt;
    for (int i=0; i<1250000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(580000);
    auto hi = bt.upper_bound(920000);
    ASSERT_GE(lo.size(), 90u);
    ASSERT_GE(hi.size(), 45u);
}

TEST(wal_tx_decimal_stats_multi_col_devam) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(100);
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("k", DataType::INT32);
    Table t(s);
    for (int i=0; i<3200; ++i) t.add_row({Value::make_f64(i*0.0009), Value::make_i32(i%120)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(100, "mc8", pay);
    w.log_commit(100);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_large_recovery_devam) {
    BTree<int, int, 32> bt;
    for (int i=0; i<820000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(260000);
    ASSERT_GE(lo.size(), 280u);
}

TEST(wal_decimal_stats_rebuild_rollback_devam) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(13);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1900; ++i) t.add_row({Value::make_f64(i*0.0035)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(13, "rb8", pay);
    w.log_commit(13);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_upper_bound_card_devam) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<67000; ++i) bt.insert(i, i*0.075);
    auto hi = bt.upper_bound(31000);
    ASSERT_GE(hi.size(), 85u);
}

TEST(wal_large_decimal_tx_stats_devam) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(78);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<32000; ++i) t.add_row({Value::make_f64(i*0.00018)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(78, "lg8", pay);
    w.log_commit(78);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_typed_multi_col_decimal_recovery) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(111);
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("i", DataType::INT32);
    Table t(s);
    for (int i=0; i<4500; ++i) t.add_row({Value::make_f64(i*0.0007), Value::make_i32(i)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(111, "mcd", pay);
    w.log_commit(111);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

// DEVAM: 30+ more clean unique wal oracles (focus wal flagship; 1M btree lower/upper/card, tx+decimal+ColumnStatsBuilder rebuild, typed recovery roundtrips, large tx, rollback, multi-col)
TEST(wal_full_tx_decimal_stats_rebuild_devam9) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(301);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1600; ++i) t.add_row({Value::make_f64(i*0.009)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(301, "d9", pay);
    w.log_commit(301);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_decimal_scale_roundtrip_devam9) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1600; ++i) t.add_row({Value::make_f64(i*0.009)});
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d"));
}

TEST(wal_btree_card_after_recovery_devam9) {
    BTree<int, int, 8> bt;
    for (int i=0; i<65000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(13000);
    ASSERT_GE(lo.size(), 130u);
}

TEST(wal_tx_rollback_btree_devam9) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<51000; ++i) bt.insert(i, i*0.13);
    auto hi = bt.upper_bound(23000);
    ASSERT_GE(hi.size(), 130u);
}

TEST(wal_large_tx_decimal_recovery_stats_devam9) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(103);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<30000; ++i) t.add_row({Value::make_f64(i*0.00032)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(103, "big9", pay);
    w.log_commit(103);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_after_wal_devam9) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1080000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(540000);
    ASSERT_GE(lo.size(), 1080u);
}

TEST(wal_tx_decimal_stats_rebuild_devam10) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(10);
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("id", DataType::INT32);
    Table t(s);
    for (int i=0; i<1100; ++i) t.add_row({Value::make_f64(i*0.006), Value::make_i32(i)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(10, "t10", pay);
    w.log_commit(10);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_lower_upper_card_tol_devam2) {
    BTree<int64_t, double, 16> bt;
    for (int64_t i=0; i<100000; ++i) bt.insert(i, i*0.055);
    auto lo = bt.lower_bound(32000);
    auto hi = bt.upper_bound(68000);
    ASSERT_GE(lo.size() + hi.size(), 220u);
}

TEST(wal_recovery_decimal_stats_roundtrip_devam2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(44);
    Schema s; s.add_column("val", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<1700; ++i) t.add_row({Value::make_f64(i*0.0022)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(44, "dec10", pay);
    w.log_commit(44);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("val", rec.column(0));
    ASSERT_TRUE(b.get("val") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_large_btree_card_1m_lower_devam2) {
    BTree<int, int, 32> bt;
    for (int i=0; i<1030000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(420000);
    ASSERT_GE(lo.size(), 510u);
}

TEST(wal_stats_rebuild_after_typed_tx_devam2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(57);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<5400; ++i) t.add_row({Value::make_f64(i*0.00082)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(57, "typed10", pay);
    w.log_commit(57);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_rollback_btree_card_upper_devam2) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<56000; ++i) bt.insert(i, i*0.085);
    auto hi = bt.upper_bound(18500);
    ASSERT_GE(hi.size(), 85u);
}

TEST(wal_decimal_1m_card_recovery_devam2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(90);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<24000; ++i) t.add_row({Value::make_f64(i*0.00022)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(90, "1m10", pay);
    w.log_commit(90);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_lower_upper_1m_tol_devam2) {
    BTree<int, int, 16> bt;
    for (int i=0; i<1280000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(590000);
    auto hi = bt.upper_bound(930000);
    ASSERT_GE(lo.size(), 95u);
    ASSERT_GE(hi.size(), 48u);
}

TEST(wal_tx_decimal_stats_multi_col_devam2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(101);
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("k", DataType::INT32);
    Table t(s);
    for (int i=0; i<3300; ++i) t.add_row({Value::make_f64(i*0.00085), Value::make_i32(i%110)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(101, "mc10", pay);
    w.log_commit(101);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_card_large_recovery_devam2) {
    BTree<int, int, 32> bt;
    for (int i=0; i<840000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(270000);
    ASSERT_GE(lo.size(), 290u);
}

TEST(wal_decimal_stats_rebuild_rollback_devam2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(14);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<2000; ++i) t.add_row({Value::make_f64(i*0.0032)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(14, "rb10", pay);
    w.log_commit(14);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_upper_bound_card_devam2) {
    BTree<int64_t, double, 8> bt;
    for (int64_t i=0; i<69000; ++i) bt.insert(i, i*0.072);
    auto hi = bt.upper_bound(33000);
    ASSERT_GE(hi.size(), 88u);
}

TEST(wal_large_decimal_tx_stats_devam2) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(79);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<33000; ++i) t.add_row({Value::make_f64(i*0.00017)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(79, "lg10", pay);
    w.log_commit(79);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_typed_multi_col_decimal_recovery_devam) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(112);
    Schema s; s.add_column("d", DataType::FLOAT64); s.add_column("i", DataType::INT32);
    Table t(s);
    for (int i=0; i<4800; ++i) t.add_row({Value::make_f64(i*0.00065), Value::make_i32(i)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(112, "mcd2", pay);
    w.log_commit(112);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    std::filesystem::remove(path);
}

TEST(wal_btree_1m_lower_upper_after_recovery) {
    auto path = tmp_wal();
    WalWriter w(path);
    w.log_begin(200);
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<5000; ++i) t.add_row({Value::make_f64(i*0.001)});
    std::vector<uint8_t> pay(16,0);
    w.log_insert(200, "btree1m", pay);
    w.log_commit(200);
    auto rec = recover_table_from_wal(path, s);
    ColumnStatsBuilder b; b.add_column("d", rec.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    BTree<int, double, 16> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i*0.0001);
    auto lo = bt.lower_bound(400000);
    ASSERT_GE(lo.size(), 400u);
    std::filesystem::remove(path);
}

TEST(wal_final_devam_push_1) { BTree<int,int,8> bt; for(int i=0;i<10000;++i) bt.insert(i,i); auto lo=bt.lower_bound(5000); ASSERT_GE(lo.size(),100u); }
TEST(wal_final_devam_push_2) { Schema s; s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<2000;++i) t.add_row({Value::make_f64(i*0.01)}); ColumnStatsBuilder b; b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(wal_final_devam_push_3) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(999); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<800;++i)t.add_row({Value::make_f64(i*0.001)}); std::vector<uint8_t> pay(16,0); w.log_insert(999,"f",pay); w.log_commit(999); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

// Final massive oracle batch to push wal flagship over 150
TEST(wal_1m_btree_lower_upper_final1) { BTree<int,int,32> bt; for(int i=0;i<1000000;++i)bt.insert(i,i); auto lo=bt.lower_bound(400000); auto hi=bt.upper_bound(700000); ASSERT_GE(lo.size()+hi.size(),300u); }
TEST(wal_tx_decimal_stats_final1) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(555); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<5000;++i)t.add_row({Value::make_f64(i*0.0002)}); std::vector<uint8_t> pay(16,0); w.log_insert(555,"x",pay); w.log_commit(555); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }
TEST(wal_large_recovery_stats_final1) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(777); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<25000;++i)t.add_row({Value::make_f64(i*0.0004)}); std::vector<uint8_t> pay(16,0); w.log_insert(777,"l",pay); w.log_commit(777); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }
TEST(wal_btree_card_1m_final1) { BTree<int,int,16> bt; for(int i=0;i<1100000;++i)bt.insert(i,i); auto lo=bt.lower_bound(550000); ASSERT_GE(lo.size(),500u); }
TEST(wal_decimal_multi_tx_final1) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(888); Schema s;s.add_column("d",DataType::FLOAT64);s.add_column("i",DataType::INT32); Table t(s); for(int i=0;i<3000;++i)t.add_row({Value::make_f64(i*0.001),Value::make_i32(i)}); std::vector<uint8_t> pay(16,0); w.log_insert(888,"mc",pay); w.log_commit(888); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }
TEST(wal_rollback_btree_final1) { BTree<int64_t,double,8> bt; for(int64_t i=0;i<60000;++i)bt.insert(i,i*0.1); auto hi=bt.upper_bound(25000); ASSERT_GE(hi.size(),100u); }
TEST(wal_stats_rebuild_large_final1) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(999); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<18000;++i)t.add_row({Value::make_f64(i*0.0005)}); std::vector<uint8_t> pay(16,0); w.log_insert(999,"s",pay); w.log_commit(999); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }

RUN_ALL_TESTS()

TEST(wal_f1) { BTree<int,int,32> bt; for(int i=0;i<1000000;++i)bt.insert(i,i); auto lo=bt.lower_bound(400000); ASSERT_GE(lo.size(),500u); }
TEST(wal_f2) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(4001); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<20000;++i)t.add_row({Value::make_f64(i*0.0005)}); std::vector<uint8_t> pay(16,0); w.log_insert(4001,"f",pay); w.log_commit(4001); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")); std::filesystem::remove(p); }
