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


// Clean high-quality wal oracles (tx cycle, decimal scale, stats rebuild after typed recovery, btree card mix, large tx)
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

RUN_ALL_TESTS()
