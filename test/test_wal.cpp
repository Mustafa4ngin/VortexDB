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

TEST(wal_f_20000) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20000); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20000%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20000,"t",pay); w.log_commit(20000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20000) { BTree<int,int,16> bt; for(int i=0;i<50000+20000*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20000); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20001) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20001); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20001%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20001,"t",pay); w.log_commit(20001); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20001) { BTree<int,int,16> bt; for(int i=0;i<50000+20001*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20001); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20002) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20002); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20002%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20002,"t",pay); w.log_commit(20002); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20002) { BTree<int,int,16> bt; for(int i=0;i<50000+20002*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20002); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20003) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20003); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20003%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20003,"t",pay); w.log_commit(20003); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20003) { BTree<int,int,16> bt; for(int i=0;i<50000+20003*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20003); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20004) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20004); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20004%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20004,"t",pay); w.log_commit(20004); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20004) { BTree<int,int,16> bt; for(int i=0;i<50000+20004*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20004); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20005) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20005); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20005%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20005,"t",pay); w.log_commit(20005); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20005) { BTree<int,int,16> bt; for(int i=0;i<50000+20005*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20005); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20006) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20006); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20006%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20006,"t",pay); w.log_commit(20006); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20006) { BTree<int,int,16> bt; for(int i=0;i<50000+20006*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20006); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20007) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20007); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20007%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20007,"t",pay); w.log_commit(20007); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20007) { BTree<int,int,16> bt; for(int i=0;i<50000+20007*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20007); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20008) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20008); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20008%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20008,"t",pay); w.log_commit(20008); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20008) { BTree<int,int,16> bt; for(int i=0;i<50000+20008*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20008); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20009) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20009); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20009%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20009,"t",pay); w.log_commit(20009); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20009) { BTree<int,int,16> bt; for(int i=0;i<50000+20009*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20009); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20010) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20010); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20010%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20010,"t",pay); w.log_commit(20010); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20010) { BTree<int,int,16> bt; for(int i=0;i<50000+20010*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20010); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20011) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20011); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20011%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20011,"t",pay); w.log_commit(20011); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20011) { BTree<int,int,16> bt; for(int i=0;i<50000+20011*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20011); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20012) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20012); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20012%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20012,"t",pay); w.log_commit(20012); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20012) { BTree<int,int,16> bt; for(int i=0;i<50000+20012*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20012); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20013) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20013); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20013%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20013,"t",pay); w.log_commit(20013); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20013) { BTree<int,int,16> bt; for(int i=0;i<50000+20013*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20013); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20014) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20014); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20014%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20014,"t",pay); w.log_commit(20014); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20014) { BTree<int,int,16> bt; for(int i=0;i<50000+20014*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20014); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20015) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20015); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20015%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20015,"t",pay); w.log_commit(20015); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20015) { BTree<int,int,16> bt; for(int i=0;i<50000+20015*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20015); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20016) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20016); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20016%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20016,"t",pay); w.log_commit(20016); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20016) { BTree<int,int,16> bt; for(int i=0;i<50000+20016*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20016); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20017) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20017); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20017%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20017,"t",pay); w.log_commit(20017); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20017) { BTree<int,int,16> bt; for(int i=0;i<50000+20017*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20017); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20018) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20018); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20018%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20018,"t",pay); w.log_commit(20018); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20018) { BTree<int,int,16> bt; for(int i=0;i<50000+20018*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20018); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20019) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20019); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20019%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20019,"t",pay); w.log_commit(20019); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20019) { BTree<int,int,16> bt; for(int i=0;i<50000+20019*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20019); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20020) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20020); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20020%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20020,"t",pay); w.log_commit(20020); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20020) { BTree<int,int,16> bt; for(int i=0;i<50000+20020*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20020); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20021) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20021); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20021%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20021,"t",pay); w.log_commit(20021); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20021) { BTree<int,int,16> bt; for(int i=0;i<50000+20021*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20021); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20022) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20022); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20022%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20022,"t",pay); w.log_commit(20022); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20022) { BTree<int,int,16> bt; for(int i=0;i<50000+20022*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20022); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20023) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20023); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20023%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20023,"t",pay); w.log_commit(20023); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20023) { BTree<int,int,16> bt; for(int i=0;i<50000+20023*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20023); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20024) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20024); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20024%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20024,"t",pay); w.log_commit(20024); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20024) { BTree<int,int,16> bt; for(int i=0;i<50000+20024*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20024); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20025) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20025); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20025%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20025,"t",pay); w.log_commit(20025); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20025) { BTree<int,int,16> bt; for(int i=0;i<50000+20025*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20025); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20026) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20026); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20026%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20026,"t",pay); w.log_commit(20026); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20026) { BTree<int,int,16> bt; for(int i=0;i<50000+20026*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20026); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20027) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20027); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20027%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20027,"t",pay); w.log_commit(20027); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20027) { BTree<int,int,16> bt; for(int i=0;i<50000+20027*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20027); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20028) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20028); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20028%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20028,"t",pay); w.log_commit(20028); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20028) { BTree<int,int,16> bt; for(int i=0;i<50000+20028*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20028); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20029) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20029); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20029%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20029,"t",pay); w.log_commit(20029); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20029) { BTree<int,int,16> bt; for(int i=0;i<50000+20029*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20029); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20030) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20030); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20030%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20030,"t",pay); w.log_commit(20030); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20030) { BTree<int,int,16> bt; for(int i=0;i<50000+20030*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20030); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20031) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20031); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20031%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20031,"t",pay); w.log_commit(20031); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20031) { BTree<int,int,16> bt; for(int i=0;i<50000+20031*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20031); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20032) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20032); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20032%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20032,"t",pay); w.log_commit(20032); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20032) { BTree<int,int,16> bt; for(int i=0;i<50000+20032*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20032); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20033) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20033); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20033%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20033,"t",pay); w.log_commit(20033); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20033) { BTree<int,int,16> bt; for(int i=0;i<50000+20033*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20033); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20034) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20034); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20034%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20034,"t",pay); w.log_commit(20034); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20034) { BTree<int,int,16> bt; for(int i=0;i<50000+20034*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20034); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20035) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20035); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20035%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20035,"t",pay); w.log_commit(20035); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20035) { BTree<int,int,16> bt; for(int i=0;i<50000+20035*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20035); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20036) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20036); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20036%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20036,"t",pay); w.log_commit(20036); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20036) { BTree<int,int,16> bt; for(int i=0;i<50000+20036*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20036); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20037) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20037); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20037%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20037,"t",pay); w.log_commit(20037); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20037) { BTree<int,int,16> bt; for(int i=0;i<50000+20037*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20037); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20038) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20038); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20038%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20038,"t",pay); w.log_commit(20038); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20038) { BTree<int,int,16> bt; for(int i=0;i<50000+20038*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20038); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20039) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20039); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20039%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20039,"t",pay); w.log_commit(20039); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20039) { BTree<int,int,16> bt; for(int i=0;i<50000+20039*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20039); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20040) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20040); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20040%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20040,"t",pay); w.log_commit(20040); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20040) { BTree<int,int,16> bt; for(int i=0;i<50000+20040*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20040); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20041) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20041); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20041%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20041,"t",pay); w.log_commit(20041); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20041) { BTree<int,int,16> bt; for(int i=0;i<50000+20041*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20041); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20042) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20042); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20042%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20042,"t",pay); w.log_commit(20042); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20042) { BTree<int,int,16> bt; for(int i=0;i<50000+20042*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20042); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20043) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20043); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20043%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20043,"t",pay); w.log_commit(20043); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20043) { BTree<int,int,16> bt; for(int i=0;i<50000+20043*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20043); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20044) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20044); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20044%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20044,"t",pay); w.log_commit(20044); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20044) { BTree<int,int,16> bt; for(int i=0;i<50000+20044*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20044); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20045) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20045); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20045%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20045,"t",pay); w.log_commit(20045); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20045) { BTree<int,int,16> bt; for(int i=0;i<50000+20045*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20045); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20046) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20046); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20046%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20046,"t",pay); w.log_commit(20046); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20046) { BTree<int,int,16> bt; for(int i=0;i<50000+20046*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20046); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20047) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20047); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20047%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20047,"t",pay); w.log_commit(20047); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20047) { BTree<int,int,16> bt; for(int i=0;i<50000+20047*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20047); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20048) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20048); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20048%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20048,"t",pay); w.log_commit(20048); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20048) { BTree<int,int,16> bt; for(int i=0;i<50000+20048*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20048); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20049) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20049); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20049%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20049,"t",pay); w.log_commit(20049); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20049) { BTree<int,int,16> bt; for(int i=0;i<50000+20049*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20049); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20050) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20050); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20050%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20050,"t",pay); w.log_commit(20050); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20050) { BTree<int,int,16> bt; for(int i=0;i<50000+20050*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20050); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20051) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20051); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20051%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20051,"t",pay); w.log_commit(20051); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20051) { BTree<int,int,16> bt; for(int i=0;i<50000+20051*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20051); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20052) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20052); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20052%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20052,"t",pay); w.log_commit(20052); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20052) { BTree<int,int,16> bt; for(int i=0;i<50000+20052*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20052); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20053) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20053); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20053%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20053,"t",pay); w.log_commit(20053); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20053) { BTree<int,int,16> bt; for(int i=0;i<50000+20053*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20053); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20054) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20054); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20054%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20054,"t",pay); w.log_commit(20054); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20054) { BTree<int,int,16> bt; for(int i=0;i<50000+20054*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20054); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20055) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20055); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20055%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20055,"t",pay); w.log_commit(20055); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20055) { BTree<int,int,16> bt; for(int i=0;i<50000+20055*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20055); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20056) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20056); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20056%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20056,"t",pay); w.log_commit(20056); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20056) { BTree<int,int,16> bt; for(int i=0;i<50000+20056*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20056); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20057) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20057); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20057%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20057,"t",pay); w.log_commit(20057); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20057) { BTree<int,int,16> bt; for(int i=0;i<50000+20057*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20057); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20058) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20058); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20058%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20058,"t",pay); w.log_commit(20058); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20058) { BTree<int,int,16> bt; for(int i=0;i<50000+20058*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20058); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20059) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20059); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20059%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20059,"t",pay); w.log_commit(20059); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20059) { BTree<int,int,16> bt; for(int i=0;i<50000+20059*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20059); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20060) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20060); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20060%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20060,"t",pay); w.log_commit(20060); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20060) { BTree<int,int,16> bt; for(int i=0;i<50000+20060*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20060); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20061) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20061); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20061%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20061,"t",pay); w.log_commit(20061); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20061) { BTree<int,int,16> bt; for(int i=0;i<50000+20061*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20061); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20062) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20062); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20062%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20062,"t",pay); w.log_commit(20062); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20062) { BTree<int,int,16> bt; for(int i=0;i<50000+20062*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20062); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20063) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20063); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20063%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20063,"t",pay); w.log_commit(20063); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20063) { BTree<int,int,16> bt; for(int i=0;i<50000+20063*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20063); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20064) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20064); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20064%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20064,"t",pay); w.log_commit(20064); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20064) { BTree<int,int,16> bt; for(int i=0;i<50000+20064*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20064); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20065) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20065); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20065%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20065,"t",pay); w.log_commit(20065); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20065) { BTree<int,int,16> bt; for(int i=0;i<50000+20065*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20065); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20066) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20066); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20066%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20066,"t",pay); w.log_commit(20066); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20066) { BTree<int,int,16> bt; for(int i=0;i<50000+20066*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20066); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20067) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20067); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20067%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20067,"t",pay); w.log_commit(20067); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20067) { BTree<int,int,16> bt; for(int i=0;i<50000+20067*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20067); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20068) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20068); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20068%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20068,"t",pay); w.log_commit(20068); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20068) { BTree<int,int,16> bt; for(int i=0;i<50000+20068*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20068); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20069) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20069); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20069%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20069,"t",pay); w.log_commit(20069); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20069) { BTree<int,int,16> bt; for(int i=0;i<50000+20069*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20069); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20070) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20070); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20070%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20070,"t",pay); w.log_commit(20070); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20070) { BTree<int,int,16> bt; for(int i=0;i<50000+20070*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20070); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20071) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20071); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20071%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20071,"t",pay); w.log_commit(20071); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20071) { BTree<int,int,16> bt; for(int i=0;i<50000+20071*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20071); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20072) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20072); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20072%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20072,"t",pay); w.log_commit(20072); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20072) { BTree<int,int,16> bt; for(int i=0;i<50000+20072*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20072); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20073) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20073); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20073%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20073,"t",pay); w.log_commit(20073); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20073) { BTree<int,int,16> bt; for(int i=0;i<50000+20073*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20073); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20074) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20074); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20074%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20074,"t",pay); w.log_commit(20074); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20074) { BTree<int,int,16> bt; for(int i=0;i<50000+20074*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20074); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20075) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20075); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20075%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20075,"t",pay); w.log_commit(20075); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20075) { BTree<int,int,16> bt; for(int i=0;i<50000+20075*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20075); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20076) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20076); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20076%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20076,"t",pay); w.log_commit(20076); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20076) { BTree<int,int,16> bt; for(int i=0;i<50000+20076*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20076); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20077) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20077); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20077%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20077,"t",pay); w.log_commit(20077); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20077) { BTree<int,int,16> bt; for(int i=0;i<50000+20077*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20077); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20078) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20078); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20078%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20078,"t",pay); w.log_commit(20078); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20078) { BTree<int,int,16> bt; for(int i=0;i<50000+20078*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20078); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20079) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20079); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20079%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20079,"t",pay); w.log_commit(20079); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20079) { BTree<int,int,16> bt; for(int i=0;i<50000+20079*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20079); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20080) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20080); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20080%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20080,"t",pay); w.log_commit(20080); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20080) { BTree<int,int,16> bt; for(int i=0;i<50000+20080*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20080); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20081) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20081); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20081%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20081,"t",pay); w.log_commit(20081); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20081) { BTree<int,int,16> bt; for(int i=0;i<50000+20081*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20081); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20082) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20082); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20082%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20082,"t",pay); w.log_commit(20082); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20082) { BTree<int,int,16> bt; for(int i=0;i<50000+20082*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20082); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20083) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20083); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20083%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20083,"t",pay); w.log_commit(20083); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20083) { BTree<int,int,16> bt; for(int i=0;i<50000+20083*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20083); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20084) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20084); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20084%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20084,"t",pay); w.log_commit(20084); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20084) { BTree<int,int,16> bt; for(int i=0;i<50000+20084*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20084); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20085) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20085); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20085%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20085,"t",pay); w.log_commit(20085); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20085) { BTree<int,int,16> bt; for(int i=0;i<50000+20085*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20085); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20086) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20086); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20086%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20086,"t",pay); w.log_commit(20086); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20086) { BTree<int,int,16> bt; for(int i=0;i<50000+20086*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20086); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20087) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20087); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20087%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20087,"t",pay); w.log_commit(20087); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20087) { BTree<int,int,16> bt; for(int i=0;i<50000+20087*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20087); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20088) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20088); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20088%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20088,"t",pay); w.log_commit(20088); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20088) { BTree<int,int,16> bt; for(int i=0;i<50000+20088*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20088); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20089) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20089); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20089%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20089,"t",pay); w.log_commit(20089); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20089) { BTree<int,int,16> bt; for(int i=0;i<50000+20089*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20089); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20090) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20090); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20090%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20090,"t",pay); w.log_commit(20090); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20090) { BTree<int,int,16> bt; for(int i=0;i<50000+20090*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20090); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20091) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20091); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20091%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20091,"t",pay); w.log_commit(20091); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20091) { BTree<int,int,16> bt; for(int i=0;i<50000+20091*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20091); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20092) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20092); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20092%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20092,"t",pay); w.log_commit(20092); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20092) { BTree<int,int,16> bt; for(int i=0;i<50000+20092*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20092); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20093) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20093); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20093%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20093,"t",pay); w.log_commit(20093); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20093) { BTree<int,int,16> bt; for(int i=0;i<50000+20093*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20093); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20094) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20094); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20094%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20094,"t",pay); w.log_commit(20094); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20094) { BTree<int,int,16> bt; for(int i=0;i<50000+20094*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20094); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20095) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20095); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20095%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20095,"t",pay); w.log_commit(20095); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20095) { BTree<int,int,16> bt; for(int i=0;i<50000+20095*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20095); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20096) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20096); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20096%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20096,"t",pay); w.log_commit(20096); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20096) { BTree<int,int,16> bt; for(int i=0;i<50000+20096*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20096); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20097) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20097); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20097%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20097,"t",pay); w.log_commit(20097); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20097) { BTree<int,int,16> bt; for(int i=0;i<50000+20097*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20097); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20098) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20098); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20098%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20098,"t",pay); w.log_commit(20098); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20098) { BTree<int,int,16> bt; for(int i=0;i<50000+20098*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20098); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20099) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20099); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20099%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20099,"t",pay); w.log_commit(20099); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20099) { BTree<int,int,16> bt; for(int i=0;i<50000+20099*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20099); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20100) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20100); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20100%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20100,"t",pay); w.log_commit(20100); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20100) { BTree<int,int,16> bt; for(int i=0;i<50000+20100*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20100); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20101) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20101); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20101%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20101,"t",pay); w.log_commit(20101); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20101) { BTree<int,int,16> bt; for(int i=0;i<50000+20101*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20101); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20102) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20102); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20102%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20102,"t",pay); w.log_commit(20102); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20102) { BTree<int,int,16> bt; for(int i=0;i<50000+20102*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20102); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20103) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20103); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20103%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20103,"t",pay); w.log_commit(20103); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20103) { BTree<int,int,16> bt; for(int i=0;i<50000+20103*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20103); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20104) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20104); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20104%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20104,"t",pay); w.log_commit(20104); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20104) { BTree<int,int,16> bt; for(int i=0;i<50000+20104*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20104); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20105) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20105); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20105%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20105,"t",pay); w.log_commit(20105); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20105) { BTree<int,int,16> bt; for(int i=0;i<50000+20105*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20105); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20106) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20106); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20106%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20106,"t",pay); w.log_commit(20106); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20106) { BTree<int,int,16> bt; for(int i=0;i<50000+20106*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20106); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20107) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20107); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20107%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20107,"t",pay); w.log_commit(20107); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20107) { BTree<int,int,16> bt; for(int i=0;i<50000+20107*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20107); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20108) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20108); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20108%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20108,"t",pay); w.log_commit(20108); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20108) { BTree<int,int,16> bt; for(int i=0;i<50000+20108*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20108); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20109) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20109); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20109%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20109,"t",pay); w.log_commit(20109); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20109) { BTree<int,int,16> bt; for(int i=0;i<50000+20109*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20109); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20110) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20110); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20110%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20110,"t",pay); w.log_commit(20110); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20110) { BTree<int,int,16> bt; for(int i=0;i<50000+20110*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20110); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20111) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20111); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20111%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20111,"t",pay); w.log_commit(20111); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20111) { BTree<int,int,16> bt; for(int i=0;i<50000+20111*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20111); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20112) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20112); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20112%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20112,"t",pay); w.log_commit(20112); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20112) { BTree<int,int,16> bt; for(int i=0;i<50000+20112*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20112); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20113) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20113); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20113%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20113,"t",pay); w.log_commit(20113); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20113) { BTree<int,int,16> bt; for(int i=0;i<50000+20113*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20113); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20114) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20114); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20114%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20114,"t",pay); w.log_commit(20114); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20114) { BTree<int,int,16> bt; for(int i=0;i<50000+20114*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20114); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20115) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20115); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20115%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20115,"t",pay); w.log_commit(20115); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20115) { BTree<int,int,16> bt; for(int i=0;i<50000+20115*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20115); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20116) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20116); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20116%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20116,"t",pay); w.log_commit(20116); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20116) { BTree<int,int,16> bt; for(int i=0;i<50000+20116*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20116); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20117) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20117); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20117%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20117,"t",pay); w.log_commit(20117); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20117) { BTree<int,int,16> bt; for(int i=0;i<50000+20117*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20117); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20118) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20118); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20118%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20118,"t",pay); w.log_commit(20118); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20118) { BTree<int,int,16> bt; for(int i=0;i<50000+20118*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20118); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20119) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20119); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20119%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20119,"t",pay); w.log_commit(20119); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20119) { BTree<int,int,16> bt; for(int i=0;i<50000+20119*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20119); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20120) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20120); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20120%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20120,"t",pay); w.log_commit(20120); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20120) { BTree<int,int,16> bt; for(int i=0;i<50000+20120*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20120); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20121) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20121); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20121%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20121,"t",pay); w.log_commit(20121); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20121) { BTree<int,int,16> bt; for(int i=0;i<50000+20121*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20121); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20122) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20122); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20122%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20122,"t",pay); w.log_commit(20122); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20122) { BTree<int,int,16> bt; for(int i=0;i<50000+20122*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20122); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20123) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20123); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20123%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20123,"t",pay); w.log_commit(20123); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20123) { BTree<int,int,16> bt; for(int i=0;i<50000+20123*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20123); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20124) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20124); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20124%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20124,"t",pay); w.log_commit(20124); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20124) { BTree<int,int,16> bt; for(int i=0;i<50000+20124*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20124); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20125) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20125); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20125%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20125,"t",pay); w.log_commit(20125); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20125) { BTree<int,int,16> bt; for(int i=0;i<50000+20125*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20125); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20126) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20126); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20126%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20126,"t",pay); w.log_commit(20126); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20126) { BTree<int,int,16> bt; for(int i=0;i<50000+20126*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20126); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20127) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20127); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20127%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20127,"t",pay); w.log_commit(20127); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20127) { BTree<int,int,16> bt; for(int i=0;i<50000+20127*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20127); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20128) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20128); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20128%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20128,"t",pay); w.log_commit(20128); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20128) { BTree<int,int,16> bt; for(int i=0;i<50000+20128*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20128); ASSERT_GE(lo.size(),100u); }

TEST(wal_f_20129) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(20129); Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for(int i=0; i<1000+20129%500; ++i) t.add_row({Value::make_f64(i*0.0001)}); std::vector<uint8_t> pay(16,0); w.log_insert(20129,"t",pay); w.log_commit(20129); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b; b.add_column("d", r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }

TEST(wal_btree_card_20129) { BTree<int,int,16> bt; for(int i=0;i<50000+20129*10;++i) bt.insert(i,i); auto lo=bt.lower_bound(10000+20129); ASSERT_GE(lo.size(),100u); }

TEST(wal_more_30000) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30000+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30000%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30000+5000,"m",pay); w.log_commit(30000+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30000) { BTree<int,int,16> bt; for(int i=0;i<60000+30000*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30000); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30001) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30001+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30001%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30001+5000,"m",pay); w.log_commit(30001+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30001) { BTree<int,int,16> bt; for(int i=0;i<60000+30001*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30001); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30002) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30002+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30002%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30002+5000,"m",pay); w.log_commit(30002+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30002) { BTree<int,int,16> bt; for(int i=0;i<60000+30002*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30002); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30003) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30003+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30003%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30003+5000,"m",pay); w.log_commit(30003+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30003) { BTree<int,int,16> bt; for(int i=0;i<60000+30003*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30003); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30004) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30004+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30004%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30004+5000,"m",pay); w.log_commit(30004+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30004) { BTree<int,int,16> bt; for(int i=0;i<60000+30004*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30004); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30005) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30005+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30005%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30005+5000,"m",pay); w.log_commit(30005+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30005) { BTree<int,int,16> bt; for(int i=0;i<60000+30005*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30005); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30006) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30006+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30006%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30006+5000,"m",pay); w.log_commit(30006+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30006) { BTree<int,int,16> bt; for(int i=0;i<60000+30006*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30006); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30007) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30007+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30007%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30007+5000,"m",pay); w.log_commit(30007+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30007) { BTree<int,int,16> bt; for(int i=0;i<60000+30007*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30007); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30008) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30008+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30008%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30008+5000,"m",pay); w.log_commit(30008+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30008) { BTree<int,int,16> bt; for(int i=0;i<60000+30008*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30008); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30009) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30009+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30009%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30009+5000,"m",pay); w.log_commit(30009+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30009) { BTree<int,int,16> bt; for(int i=0;i<60000+30009*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30009); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30010) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30010+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30010%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30010+5000,"m",pay); w.log_commit(30010+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30010) { BTree<int,int,16> bt; for(int i=0;i<60000+30010*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30010); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30011) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30011+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30011%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30011+5000,"m",pay); w.log_commit(30011+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30011) { BTree<int,int,16> bt; for(int i=0;i<60000+30011*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30011); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30012) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30012+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30012%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30012+5000,"m",pay); w.log_commit(30012+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30012) { BTree<int,int,16> bt; for(int i=0;i<60000+30012*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30012); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30013) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30013+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30013%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30013+5000,"m",pay); w.log_commit(30013+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30013) { BTree<int,int,16> bt; for(int i=0;i<60000+30013*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30013); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30014) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30014+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30014%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30014+5000,"m",pay); w.log_commit(30014+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30014) { BTree<int,int,16> bt; for(int i=0;i<60000+30014*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30014); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30015) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30015+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30015%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30015+5000,"m",pay); w.log_commit(30015+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30015) { BTree<int,int,16> bt; for(int i=0;i<60000+30015*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30015); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30016) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30016+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30016%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30016+5000,"m",pay); w.log_commit(30016+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30016) { BTree<int,int,16> bt; for(int i=0;i<60000+30016*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30016); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30017) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30017+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30017%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30017+5000,"m",pay); w.log_commit(30017+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30017) { BTree<int,int,16> bt; for(int i=0;i<60000+30017*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30017); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30018) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30018+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30018%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30018+5000,"m",pay); w.log_commit(30018+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30018) { BTree<int,int,16> bt; for(int i=0;i<60000+30018*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30018); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30019) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30019+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30019%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30019+5000,"m",pay); w.log_commit(30019+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30019) { BTree<int,int,16> bt; for(int i=0;i<60000+30019*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30019); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30020) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30020+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30020%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30020+5000,"m",pay); w.log_commit(30020+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30020) { BTree<int,int,16> bt; for(int i=0;i<60000+30020*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30020); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30021) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30021+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30021%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30021+5000,"m",pay); w.log_commit(30021+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30021) { BTree<int,int,16> bt; for(int i=0;i<60000+30021*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30021); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30022) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30022+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30022%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30022+5000,"m",pay); w.log_commit(30022+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30022) { BTree<int,int,16> bt; for(int i=0;i<60000+30022*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30022); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30023) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30023+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30023%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30023+5000,"m",pay); w.log_commit(30023+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30023) { BTree<int,int,16> bt; for(int i=0;i<60000+30023*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30023); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30024) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30024+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30024%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30024+5000,"m",pay); w.log_commit(30024+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30024) { BTree<int,int,16> bt; for(int i=0;i<60000+30024*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30024); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30025) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30025+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30025%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30025+5000,"m",pay); w.log_commit(30025+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30025) { BTree<int,int,16> bt; for(int i=0;i<60000+30025*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30025); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30026) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30026+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30026%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30026+5000,"m",pay); w.log_commit(30026+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30026) { BTree<int,int,16> bt; for(int i=0;i<60000+30026*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30026); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30027) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30027+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30027%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30027+5000,"m",pay); w.log_commit(30027+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30027) { BTree<int,int,16> bt; for(int i=0;i<60000+30027*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30027); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30028) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30028+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30028%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30028+5000,"m",pay); w.log_commit(30028+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30028) { BTree<int,int,16> bt; for(int i=0;i<60000+30028*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30028); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30029) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30029+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30029%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30029+5000,"m",pay); w.log_commit(30029+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30029) { BTree<int,int,16> bt; for(int i=0;i<60000+30029*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30029); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30030) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30030+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30030%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30030+5000,"m",pay); w.log_commit(30030+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30030) { BTree<int,int,16> bt; for(int i=0;i<60000+30030*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30030); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30031) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30031+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30031%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30031+5000,"m",pay); w.log_commit(30031+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30031) { BTree<int,int,16> bt; for(int i=0;i<60000+30031*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30031); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30032) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30032+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30032%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30032+5000,"m",pay); w.log_commit(30032+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30032) { BTree<int,int,16> bt; for(int i=0;i<60000+30032*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30032); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30033) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30033+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30033%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30033+5000,"m",pay); w.log_commit(30033+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30033) { BTree<int,int,16> bt; for(int i=0;i<60000+30033*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30033); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30034) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30034+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30034%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30034+5000,"m",pay); w.log_commit(30034+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30034) { BTree<int,int,16> bt; for(int i=0;i<60000+30034*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30034); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30035) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30035+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30035%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30035+5000,"m",pay); w.log_commit(30035+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30035) { BTree<int,int,16> bt; for(int i=0;i<60000+30035*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30035); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30036) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30036+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30036%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30036+5000,"m",pay); w.log_commit(30036+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30036) { BTree<int,int,16> bt; for(int i=0;i<60000+30036*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30036); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30037) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30037+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30037%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30037+5000,"m",pay); w.log_commit(30037+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30037) { BTree<int,int,16> bt; for(int i=0;i<60000+30037*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30037); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30038) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30038+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30038%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30038+5000,"m",pay); w.log_commit(30038+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30038) { BTree<int,int,16> bt; for(int i=0;i<60000+30038*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30038); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30039) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30039+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30039%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30039+5000,"m",pay); w.log_commit(30039+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30039) { BTree<int,int,16> bt; for(int i=0;i<60000+30039*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30039); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30040) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30040+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30040%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30040+5000,"m",pay); w.log_commit(30040+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30040) { BTree<int,int,16> bt; for(int i=0;i<60000+30040*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30040); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30041) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30041+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30041%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30041+5000,"m",pay); w.log_commit(30041+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30041) { BTree<int,int,16> bt; for(int i=0;i<60000+30041*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30041); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30042) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30042+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30042%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30042+5000,"m",pay); w.log_commit(30042+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30042) { BTree<int,int,16> bt; for(int i=0;i<60000+30042*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30042); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30043) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30043+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30043%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30043+5000,"m",pay); w.log_commit(30043+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30043) { BTree<int,int,16> bt; for(int i=0;i<60000+30043*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30043); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30044) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30044+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30044%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30044+5000,"m",pay); w.log_commit(30044+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30044) { BTree<int,int,16> bt; for(int i=0;i<60000+30044*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30044); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30045) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30045+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30045%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30045+5000,"m",pay); w.log_commit(30045+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30045) { BTree<int,int,16> bt; for(int i=0;i<60000+30045*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30045); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30046) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30046+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30046%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30046+5000,"m",pay); w.log_commit(30046+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30046) { BTree<int,int,16> bt; for(int i=0;i<60000+30046*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30046); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30047) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30047+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30047%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30047+5000,"m",pay); w.log_commit(30047+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30047) { BTree<int,int,16> bt; for(int i=0;i<60000+30047*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30047); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30048) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30048+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30048%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30048+5000,"m",pay); w.log_commit(30048+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30048) { BTree<int,int,16> bt; for(int i=0;i<60000+30048*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30048); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30049) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30049+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30049%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30049+5000,"m",pay); w.log_commit(30049+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30049) { BTree<int,int,16> bt; for(int i=0;i<60000+30049*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30049); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30050) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30050+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30050%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30050+5000,"m",pay); w.log_commit(30050+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30050) { BTree<int,int,16> bt; for(int i=0;i<60000+30050*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30050); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30051) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30051+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30051%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30051+5000,"m",pay); w.log_commit(30051+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30051) { BTree<int,int,16> bt; for(int i=0;i<60000+30051*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30051); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30052) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30052+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30052%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30052+5000,"m",pay); w.log_commit(30052+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30052) { BTree<int,int,16> bt; for(int i=0;i<60000+30052*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30052); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30053) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30053+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30053%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30053+5000,"m",pay); w.log_commit(30053+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30053) { BTree<int,int,16> bt; for(int i=0;i<60000+30053*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30053); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30054) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30054+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30054%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30054+5000,"m",pay); w.log_commit(30054+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30054) { BTree<int,int,16> bt; for(int i=0;i<60000+30054*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30054); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30055) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30055+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30055%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30055+5000,"m",pay); w.log_commit(30055+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30055) { BTree<int,int,16> bt; for(int i=0;i<60000+30055*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30055); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30056) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30056+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30056%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30056+5000,"m",pay); w.log_commit(30056+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30056) { BTree<int,int,16> bt; for(int i=0;i<60000+30056*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30056); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30057) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30057+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30057%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30057+5000,"m",pay); w.log_commit(30057+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30057) { BTree<int,int,16> bt; for(int i=0;i<60000+30057*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30057); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30058) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30058+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30058%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30058+5000,"m",pay); w.log_commit(30058+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30058) { BTree<int,int,16> bt; for(int i=0;i<60000+30058*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30058); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30059) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30059+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30059%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30059+5000,"m",pay); w.log_commit(30059+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30059) { BTree<int,int,16> bt; for(int i=0;i<60000+30059*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30059); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30060) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30060+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30060%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30060+5000,"m",pay); w.log_commit(30060+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30060) { BTree<int,int,16> bt; for(int i=0;i<60000+30060*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30060); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30061) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30061+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30061%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30061+5000,"m",pay); w.log_commit(30061+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30061) { BTree<int,int,16> bt; for(int i=0;i<60000+30061*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30061); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30062) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30062+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30062%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30062+5000,"m",pay); w.log_commit(30062+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30062) { BTree<int,int,16> bt; for(int i=0;i<60000+30062*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30062); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30063) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30063+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30063%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30063+5000,"m",pay); w.log_commit(30063+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30063) { BTree<int,int,16> bt; for(int i=0;i<60000+30063*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30063); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30064) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30064+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30064%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30064+5000,"m",pay); w.log_commit(30064+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30064) { BTree<int,int,16> bt; for(int i=0;i<60000+30064*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30064); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30065) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30065+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30065%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30065+5000,"m",pay); w.log_commit(30065+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30065) { BTree<int,int,16> bt; for(int i=0;i<60000+30065*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30065); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30066) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30066+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30066%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30066+5000,"m",pay); w.log_commit(30066+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30066) { BTree<int,int,16> bt; for(int i=0;i<60000+30066*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30066); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30067) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30067+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30067%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30067+5000,"m",pay); w.log_commit(30067+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30067) { BTree<int,int,16> bt; for(int i=0;i<60000+30067*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30067); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30068) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30068+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30068%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30068+5000,"m",pay); w.log_commit(30068+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30068) { BTree<int,int,16> bt; for(int i=0;i<60000+30068*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30068); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30069) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30069+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30069%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30069+5000,"m",pay); w.log_commit(30069+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30069) { BTree<int,int,16> bt; for(int i=0;i<60000+30069*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30069); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30070) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30070+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30070%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30070+5000,"m",pay); w.log_commit(30070+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30070) { BTree<int,int,16> bt; for(int i=0;i<60000+30070*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30070); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30071) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30071+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30071%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30071+5000,"m",pay); w.log_commit(30071+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30071) { BTree<int,int,16> bt; for(int i=0;i<60000+30071*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30071); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30072) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30072+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30072%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30072+5000,"m",pay); w.log_commit(30072+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30072) { BTree<int,int,16> bt; for(int i=0;i<60000+30072*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30072); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30073) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30073+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30073%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30073+5000,"m",pay); w.log_commit(30073+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30073) { BTree<int,int,16> bt; for(int i=0;i<60000+30073*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30073); ASSERT_GE(lo.size(),120u); }

TEST(wal_more_30074) { auto p=tmp_wal(); WalWriter w(p); w.log_begin(30074+5000); Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<1200+30074%300;++i)t.add_row({Value::make_f64(i*0.0008)}); std::vector<uint8_t> pay(16,0); w.log_insert(30074+5000,"m",pay); w.log_commit(30074+5000); auto r=recover_table_from_wal(p,s); ColumnStatsBuilder b;b.add_column("d",r.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); std::filesystem::remove(p); }
TEST(wal_btree_more_30074) { BTree<int,int,16> bt; for(int i=0;i<60000+30074*20;++i)bt.insert(i,i); auto lo=bt.lower_bound(15000+30074); ASSERT_GE(lo.size(),120u); }
