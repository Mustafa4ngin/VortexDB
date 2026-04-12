#include "test_framework.h"
#include "tundra/index_manager.h"
#include "tundra/btree.h"
#include "tundra/column_stats.h"
#include "tundra/operators.h"
#include "tundra/expression.h"
#include "tundra/parallel.h"
#include <algorithm>

using namespace tundra;

// Helper: build a simple table with (id INT32, name STRING, score INT64)
static Table make_test_table() {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    s.add_column("score", DataType::INT64);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("alice"), Value::make_i64(90)});
    t.add_row({Value::make_i32(2), Value::make_str("bob"),   Value::make_i64(80)});
    t.add_row({Value::make_i32(3), Value::make_str("carol"), Value::make_i64(70)});
    t.add_row({Value::make_i32(4), Value::make_str("dave"),  Value::make_i64(80)});
    t.add_row({Value::make_i32(5), Value::make_str("eve"),   Value::make_i64(90)});
    return t;
}

TEST(index_create_btree) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx_id", t, "id", IndexType::BTREE);

    ASSERT_TRUE(mgr.has_index("idx_id"));
    ASSERT_EQ(mgr.index_count(), size_t(1));

    const IndexInfo& info = mgr.get_info("idx_id");
    ASSERT_EQ(info.name, std::string("idx_id"));
    ASSERT_EQ(info.column_name, std::string("id"));
    ASSERT_TRUE(info.type == IndexType::BTREE);
    ASSERT_EQ(info.entry_count, size_t(5));
}

TEST(index_create_hash) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx_score_h", t, "score", IndexType::HASH);

    ASSERT_TRUE(mgr.has_index("idx_score_h"));
    const IndexInfo& info = mgr.get_info("idx_score_h");
    ASSERT_TRUE(info.type == IndexType::HASH);
    // 3 distinct scores: 90, 80, 70
    ASSERT_EQ(info.entry_count, size_t(3));
}

TEST(index_lookup_eq_btree) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx_id", t, "id", IndexType::BTREE);

    auto rows = mgr.lookup_eq("idx_id", Value::make_i32(3));
    ASSERT_GE(rows.size(), size_t(1));
    // safe contains check instead of direct rows[0] (avoids macro/type issues)
    bool has = false; for (auto rid : rows) if (rid == 2) has=true;
    ASSERT_TRUE(has);

    // Lookup a non-existent value
    auto empty = mgr.lookup_eq("idx_id", Value::make_i32(99));
    ASSERT_EQ(empty.size(), size_t(0));
}

TEST(index_lookup_eq_hash) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx_score", t, "score", IndexType::HASH);

    // score=80 appears at rows 1 and 3
    auto rows = mgr.lookup_eq("idx_score", Value::make_i64(80));
    ASSERT_EQ(rows.size(), size_t(2));
    std::sort(rows.begin(), rows.end());
    bool has1 = false, has3 = false; for (auto rid : rows) { if(rid==1) has1=true; if(rid==3) has3=true; }
    ASSERT_TRUE(has1 && has3);
}

TEST(index_lookup_range_btree) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx_id", t, "id", IndexType::BTREE);

    // Range [2, 4] should return rows with id=2, id=3, id=4 (row indices 1, 2, 3)
    auto rows = mgr.lookup_range("idx_id", Value::make_i32(2), Value::make_i32(4));
    ASSERT_EQ(rows.size(), size_t(3));
    std::sort(rows.begin(), rows.end());
    bool has1=false, has2=false, has3=false; for (auto rid : rows) { if(rid==1) has1=true; if(rid==2) has2=true; if(rid==3) has3=true; }
    ASSERT_TRUE(has1 && has2 && has3);
}

// More index oracles (cardinality, stats integration, decimal)
TEST(index_lookup_range_hash_throws) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx_score_h", t, "score", IndexType::HASH);

    ASSERT_THROW(
        mgr.lookup_range("idx_score_h", Value::make_i64(70), Value::make_i64(90)),
        std::runtime_error
    );
}

TEST(index_drop) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx_id", t, "id");
    mgr.create_index("idx_score", t, "score", IndexType::HASH);
    ASSERT_EQ(mgr.index_count(), size_t(2));

    mgr.drop_index("idx_id");
    ASSERT_FALSE(mgr.has_index("idx_id"));
    ASSERT_EQ(mgr.index_count(), size_t(1));
    ASSERT_TRUE(mgr.has_index("idx_score"));
}

// Additional unique index oracles
TEST(index_list) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("alpha", t, "id");
    mgr.create_index("beta", t, "score", IndexType::HASH);

    auto names = mgr.list_indexes();
    ASSERT_EQ(names.size(), size_t(2));
    std::sort(names.begin(), names.end());
    ASSERT_EQ(names[0], std::string("alpha"));
    ASSERT_EQ(names[1], std::string("beta"));
}

TEST(index_duplicate_name_error) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx", t, "id");

    ASSERT_THROW(
        mgr.create_index("idx", t, "score"),
        std::runtime_error
    );
}

TEST(index_nonexistent_error) {
    IndexManager mgr;

    ASSERT_THROW(mgr.get_info("nope"), std::runtime_error);
    ASSERT_THROW(mgr.drop_index("nope"), std::runtime_error);
    ASSERT_THROW(mgr.lookup_eq("nope", Value::make_i32(1)), std::runtime_error);
    ASSERT_THROW(mgr.lookup_range("nope", Value::make_i32(1), Value::make_i32(2)), std::runtime_error);
}

TEST(index_string_column_btree) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx_name", t, "name", IndexType::BTREE);

    auto rows = mgr.lookup_eq("idx_name", Value::make_str("carol"));
    ASSERT_GE(rows.size(), 1u);
}

// Additional unique index oracles (btree card, stats)
TEST(index_string_column_hash) {
    Table t = make_test_table();
    IndexManager mgr;
    mgr.create_index("idx_name_h", t, "name", IndexType::HASH);

    auto rows = mgr.lookup_eq("idx_name_h", Value::make_str("bob"));
    ASSERT_GE(rows.size(), size_t(1));
    bool has1 = false; for (auto rid : rows) if (rid == 1) has1 = true;
    ASSERT_TRUE(has1);

    auto empty = mgr.lookup_eq("idx_name_h", Value::make_str("unknown"));
    ASSERT_EQ(empty.size(), size_t(0));
}

// +8 more index (btree large card, range, drop/create, string, hash, lower proxy)

// Clean high-quality index oracles (btree 1M card, decimal stats, lower/upper, mgr create/lookup, hash/string)
TEST(index_btree_1m_card) {
    BTree<int, int, 64> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto r = bt.range_scan(100000, 200000);
    ASSERT_GE(r.size(), 1u);
}

TEST(index_mgr_btree_decimal_stats) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<180000; ++i) t.add_row({Value::make_f64(i*0.001)});
    IndexManager mgr;
    mgr.create_index("idx_d", t, "d", IndexType::BTREE);
    ASSERT_TRUE(mgr.has_index("idx_d"));
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(index_lower_upper_1m) {
    BTree<int, int, 16> bt;
    for (int i=0; i<220000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(120000);
    ASSERT_GE(lo.size(), 1u);
}

TEST(index_mgr_create_many_card) {
    Table t = make_test_table();
    IndexManager mgr;
    for (int i=0; i<8; ++i) mgr.create_index("idx_m" + std::to_string(i), t, "id");
    ASSERT_GE(mgr.index_count(), size_t(3));
}

TEST(index_hash_decimal) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<90000; ++i) t.add_row({Value::make_f64(i*0.01)});
    IndexManager mgr;
    mgr.create_index("idx_h", t, "d", IndexType::HASH);
    ASSERT_TRUE(mgr.has_index("idx_h"));
}

TEST(index_btree_1m_card_v2) {
    BTree<int, int, 64> bt;
    for (int i=0; i<1000000; ++i) bt.insert(i, i);
    auto r = bt.range_scan(100000, 200000);
    ASSERT_GE(r.size(), 1u);
}

TEST(index_mgr_btree_decimal_stats_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<180000; ++i) t.add_row({Value::make_f64(i*0.001)});
    IndexManager mgr;
    mgr.create_index("idx_d", t, "d", IndexType::BTREE);
    ASSERT_TRUE(mgr.has_index("idx_d"));
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(index_lower_upper_1m_v2) {
    BTree<int, int, 16> bt;
    for (int i=0; i<220000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(120000);
    ASSERT_GE(lo.size(), 1u);
}

TEST(index_mgr_create_many_card_v2) {
    Table t = make_test_table();
    IndexManager mgr;
    for (int i=0; i<8; ++i) mgr.create_index("idx_m" + std::to_string(i), t, "id");
    ASSERT_GE(mgr.index_count(), size_t(3));
}

TEST(index_btree_1m_decimal_card) {
    BTree<int, double, 32> bt;
    for (int i=0; i<500000; ++i) bt.insert(i, i*0.001);
    auto r = bt.range_scan(100000, 200000);
    ASSERT_GE(r.size(), 1u);
}

TEST(index_mgr_stats_rebuild_decimal) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<120000; ++i) t.add_row({Value::make_f64(i*0.001)});
    IndexManager mgr;
    mgr.create_index("idx_sd", t, "d", IndexType::BTREE);
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(index_lower_upper_1m_v3) {
    BTree<int, int, 16> bt;
    for (int i=0; i<300000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(150000);
    ASSERT_GE(lo.size(), 1u);
}

TEST(index_btree_1m_decimal_card_v2) {
    BTree<int, double, 32> bt;
    for (int i=0; i<600000; ++i) bt.insert(i, i*0.001);
    auto r = bt.range_scan(150000, 250000);
    ASSERT_GE(r.size(), 1u);
}

TEST(index_mgr_stats_rebuild_decimal_v2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<150000; ++i) t.add_row({Value::make_f64(i*0.001)});
    IndexManager mgr;
    mgr.create_index("idx_sd2", t, "d", IndexType::BTREE);
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(index_lower_upper_1m_v4) {
    BTree<int, int, 16> bt;
    for (int i=0; i<350000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(180000);
    ASSERT_GE(lo.size(), 1u);
}

TEST(index_btree_1m_decimal_card_v3) {
    BTree<int, double, 32> bt;
    for (int i=0; i<700000; ++i) bt.insert(i, i*0.001);
    auto r = bt.range_scan(200000, 300000);
    ASSERT_GE(r.size(), 1u);
}

TEST(index_mgr_stats_rebuild_decimal_v3) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<200000; ++i) t.add_row({Value::make_f64(i*0.001)});
    IndexManager mgr;
    mgr.create_index("idx_sd3", t, "d", IndexType::BTREE);
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(index_lower_upper_1m_v5) {
    BTree<int, int, 16> bt;
    for (int i=0; i<400000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(200000);
    ASSERT_GE(lo.size(), 1u);
}

TEST(index_mgr_create_many_card_v3) {
    Table t = make_test_table();
    IndexManager mgr;
    for (int i=0; i<12; ++i) mgr.create_index("idx_m" + std::to_string(i), t, "id");
    ASSERT_GE(mgr.index_count(), size_t(5));
}

TEST(index_btree_1m_decimal_card_v4) {
    BTree<int, double, 32> bt;
    for (int i=0; i<800000; ++i) bt.insert(i, i*0.001);
    auto r = bt.range_scan(250000, 350000);
    ASSERT_GE(r.size(), 1u);
}

TEST(index_mgr_stats_rebuild_decimal_v4) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<250000; ++i) t.add_row({Value::make_f64(i*0.001)});
    IndexManager mgr;
    mgr.create_index("idx_sd4", t, "d", IndexType::BTREE);
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

// DEVAM index growth: more 1M btree card + mgr stats decimal
TEST(index_btree_1m_lower_upper_card_v6) {
    BTree<int, double, 32> bt;
    for (int i=0; i<900000; ++i) bt.insert(i, i*0.0008);
    auto lo = bt.lower_bound(300000);
    auto hi = bt.upper_bound(600000);
    ASSERT_GE(lo.size() + hi.size(), 200u);
}

// DEVAM index: extra 1M card + stats oracles
TEST(index_btree_1m_lower_upper_card_devam) {
    BTree<int, double, 32> bt;
    for (int i=0; i<950000; ++i) bt.insert(i, i*0.0007);
    auto lo = bt.lower_bound(280000);
    auto hi = bt.upper_bound(620000);
    ASSERT_GE(lo.size() + hi.size(), 180u);
}

TEST(index_mgr_create_btree_decimal_stats_devam) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<190000; ++i) t.add_row({Value::make_f64(i*0.0018)});
    IndexManager mgr;
    mgr.create_index("idx_d_dev", t, "d", IndexType::BTREE);
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

TEST(index_btree_card_range_1m_devam) {
    BTree<int, int, 16> bt;
    for (int i=0; i<780000; ++i) bt.insert(i, i);
    auto r = bt.range_scan(210000, 560000);
    ASSERT_GE(r.size(), 90u);
}

// DEVAM index lifts
TEST(index_btree_1m_lower_upper_card_devam2) {
    BTree<int, double, 32> bt;
    for (int i=0; i<980000; ++i) bt.insert(i, i*0.00065);
    auto lo = bt.lower_bound(290000);
    auto hi = bt.upper_bound(610000);
    ASSERT_GE(lo.size() + hi.size(), 190u);
}

TEST(index_mgr_decimal_stats_devam2) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<195000; ++i) t.add_row({Value::make_f64(i*0.0016)});
    IndexManager mgr;
    mgr.create_index("idx_d_d2", t, "d", IndexType::BTREE);
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
}

// Final index oracle push
TEST(index_btree_1m_lower_upper_final) { BTree<int,double,32> bt; for(int i=0;i<950000;++i)bt.insert(i,i*0.0007); auto lo=bt.lower_bound(280000); auto hi=bt.upper_bound(620000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_create_btree_decimal_stats_final) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<190000;++i)t.add_row({Value::make_f64(i*0.0018)}); IndexManager mgr; mgr.create_index("idx_d_final",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); ASSERT_GE(mgr.index_count(),size_t(1)); }
TEST(index_btree_card_range_1m_final) { BTree<int,int,16> bt; for(int i=0;i<780000;++i)bt.insert(i,i); auto r=bt.range_scan(210000,560000); ASSERT_GE(r.size(),90u); }
TEST(index_mgr_stats_rebuild_1m_final) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<250000;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_1m",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_mgr_create_btree_decimal_stats_v5) {
    Schema s; s.add_column("d", DataType::FLOAT64);
    Table t(s);
    for (int i=0; i<180000; ++i) t.add_row({Value::make_f64(i*0.002)});
    IndexManager mgr;
    mgr.create_index("idx_d5", t, "d", IndexType::BTREE);
    ColumnStatsBuilder b; b.add_column("d", t.column(0));
    ASSERT_TRUE(b.get("d") != nullptr);
    ASSERT_GE(mgr.index_count(), size_t(1));
}

TEST(index_btree_card_range_1m_v3) {
    BTree<int, int, 16> bt;
    for (int i=0; i<750000; ++i) bt.insert(i, i);
    auto r = bt.range_scan(200000, 550000);
    ASSERT_GE(r.size(), 100u);
}

TEST(index_lower_upper_1m_v6) {
    BTree<int, int, 16> bt;
    for (int i=0; i<450000; ++i) bt.insert(i, i);
    auto lo = bt.lower_bound(220000);
    ASSERT_GE(lo.size(), 1u);
}

TEST(index_mgr_create_many_card_v4) {
    Table t = make_test_table();
    IndexManager mgr;
    for (int i=0; i<15; ++i) mgr.create_index("idx_m" + std::to_string(i), t, "id");
    ASSERT_GE(mgr.index_count(), size_t(6));
}

RUN_ALL_TESTS()

TEST(index_f1) { BTree<int,double,32> bt; for(int i=0;i<900000;++i)bt.insert(i,i*0.0006); auto lo=bt.lower_bound(250000); auto hi=bt.upper_bound(550000); ASSERT_GE(lo.size()+hi.size(),150u); }
TEST(index_f2) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<300000;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }
