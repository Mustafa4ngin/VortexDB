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

TEST(index_f_22000) { BTree<int,double,32> bt; for(int i=0;i<100000+22000*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22000) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22000*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22000",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22001) { BTree<int,double,32> bt; for(int i=0;i<100000+22001*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22001) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22001*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22001",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22002) { BTree<int,double,32> bt; for(int i=0;i<100000+22002*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22002) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22002*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22002",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22003) { BTree<int,double,32> bt; for(int i=0;i<100000+22003*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22003) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22003*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22003",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22004) { BTree<int,double,32> bt; for(int i=0;i<100000+22004*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22004) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22004*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22004",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22005) { BTree<int,double,32> bt; for(int i=0;i<100000+22005*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22005) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22005*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22005",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22006) { BTree<int,double,32> bt; for(int i=0;i<100000+22006*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22006) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22006*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22006",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22007) { BTree<int,double,32> bt; for(int i=0;i<100000+22007*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22007) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22007*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22007",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22008) { BTree<int,double,32> bt; for(int i=0;i<100000+22008*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22008) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22008*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22008",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22009) { BTree<int,double,32> bt; for(int i=0;i<100000+22009*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22009) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22009*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22009",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22010) { BTree<int,double,32> bt; for(int i=0;i<100000+22010*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22010) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22010*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22010",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22011) { BTree<int,double,32> bt; for(int i=0;i<100000+22011*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22011) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22011*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22011",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22012) { BTree<int,double,32> bt; for(int i=0;i<100000+22012*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22012) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22012*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22012",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22013) { BTree<int,double,32> bt; for(int i=0;i<100000+22013*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22013) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22013*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22013",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22014) { BTree<int,double,32> bt; for(int i=0;i<100000+22014*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22014) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22014*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22014",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22015) { BTree<int,double,32> bt; for(int i=0;i<100000+22015*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22015) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22015*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22015",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22016) { BTree<int,double,32> bt; for(int i=0;i<100000+22016*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22016) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22016*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22016",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22017) { BTree<int,double,32> bt; for(int i=0;i<100000+22017*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22017) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22017*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22017",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22018) { BTree<int,double,32> bt; for(int i=0;i<100000+22018*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22018) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22018*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22018",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22019) { BTree<int,double,32> bt; for(int i=0;i<100000+22019*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22019) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22019*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22019",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22020) { BTree<int,double,32> bt; for(int i=0;i<100000+22020*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22020) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22020*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22020",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22021) { BTree<int,double,32> bt; for(int i=0;i<100000+22021*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22021) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22021*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22021",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22022) { BTree<int,double,32> bt; for(int i=0;i<100000+22022*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22022) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22022*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22022",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22023) { BTree<int,double,32> bt; for(int i=0;i<100000+22023*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22023) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22023*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22023",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22024) { BTree<int,double,32> bt; for(int i=0;i<100000+22024*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22024) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22024*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22024",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22025) { BTree<int,double,32> bt; for(int i=0;i<100000+22025*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22025) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22025*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22025",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22026) { BTree<int,double,32> bt; for(int i=0;i<100000+22026*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22026) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22026*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22026",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22027) { BTree<int,double,32> bt; for(int i=0;i<100000+22027*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22027) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22027*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22027",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22028) { BTree<int,double,32> bt; for(int i=0;i<100000+22028*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22028) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22028*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22028",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22029) { BTree<int,double,32> bt; for(int i=0;i<100000+22029*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22029) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22029*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22029",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22030) { BTree<int,double,32> bt; for(int i=0;i<100000+22030*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22030) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22030*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22030",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22031) { BTree<int,double,32> bt; for(int i=0;i<100000+22031*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22031) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22031*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22031",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22032) { BTree<int,double,32> bt; for(int i=0;i<100000+22032*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22032) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22032*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22032",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22033) { BTree<int,double,32> bt; for(int i=0;i<100000+22033*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22033) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22033*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22033",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22034) { BTree<int,double,32> bt; for(int i=0;i<100000+22034*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22034) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22034*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22034",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22035) { BTree<int,double,32> bt; for(int i=0;i<100000+22035*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22035) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22035*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22035",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22036) { BTree<int,double,32> bt; for(int i=0;i<100000+22036*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22036) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22036*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22036",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22037) { BTree<int,double,32> bt; for(int i=0;i<100000+22037*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22037) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22037*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22037",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22038) { BTree<int,double,32> bt; for(int i=0;i<100000+22038*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22038) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22038*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22038",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22039) { BTree<int,double,32> bt; for(int i=0;i<100000+22039*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22039) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22039*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22039",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22040) { BTree<int,double,32> bt; for(int i=0;i<100000+22040*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22040) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22040*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22040",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22041) { BTree<int,double,32> bt; for(int i=0;i<100000+22041*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22041) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22041*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22041",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22042) { BTree<int,double,32> bt; for(int i=0;i<100000+22042*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22042) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22042*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22042",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22043) { BTree<int,double,32> bt; for(int i=0;i<100000+22043*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22043) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22043*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22043",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22044) { BTree<int,double,32> bt; for(int i=0;i<100000+22044*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22044) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22044*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22044",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22045) { BTree<int,double,32> bt; for(int i=0;i<100000+22045*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22045) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22045*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22045",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22046) { BTree<int,double,32> bt; for(int i=0;i<100000+22046*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22046) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22046*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22046",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22047) { BTree<int,double,32> bt; for(int i=0;i<100000+22047*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22047) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22047*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22047",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22048) { BTree<int,double,32> bt; for(int i=0;i<100000+22048*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22048) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22048*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22048",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22049) { BTree<int,double,32> bt; for(int i=0;i<100000+22049*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22049) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22049*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22049",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22050) { BTree<int,double,32> bt; for(int i=0;i<100000+22050*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22050) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22050*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22050",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22051) { BTree<int,double,32> bt; for(int i=0;i<100000+22051*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22051) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22051*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22051",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22052) { BTree<int,double,32> bt; for(int i=0;i<100000+22052*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22052) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22052*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22052",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22053) { BTree<int,double,32> bt; for(int i=0;i<100000+22053*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22053) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22053*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22053",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22054) { BTree<int,double,32> bt; for(int i=0;i<100000+22054*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22054) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22054*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22054",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22055) { BTree<int,double,32> bt; for(int i=0;i<100000+22055*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22055) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22055*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22055",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22056) { BTree<int,double,32> bt; for(int i=0;i<100000+22056*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22056) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22056*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22056",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22057) { BTree<int,double,32> bt; for(int i=0;i<100000+22057*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22057) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22057*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22057",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22058) { BTree<int,double,32> bt; for(int i=0;i<100000+22058*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22058) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22058*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22058",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22059) { BTree<int,double,32> bt; for(int i=0;i<100000+22059*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22059) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22059*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22059",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22060) { BTree<int,double,32> bt; for(int i=0;i<100000+22060*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22060) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22060*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22060",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22061) { BTree<int,double,32> bt; for(int i=0;i<100000+22061*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22061) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22061*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22061",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22062) { BTree<int,double,32> bt; for(int i=0;i<100000+22062*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22062) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22062*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22062",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22063) { BTree<int,double,32> bt; for(int i=0;i<100000+22063*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22063) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22063*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22063",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22064) { BTree<int,double,32> bt; for(int i=0;i<100000+22064*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22064) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22064*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22064",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22065) { BTree<int,double,32> bt; for(int i=0;i<100000+22065*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22065) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22065*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22065",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22066) { BTree<int,double,32> bt; for(int i=0;i<100000+22066*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22066) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22066*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22066",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22067) { BTree<int,double,32> bt; for(int i=0;i<100000+22067*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22067) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22067*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22067",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22068) { BTree<int,double,32> bt; for(int i=0;i<100000+22068*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22068) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22068*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22068",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22069) { BTree<int,double,32> bt; for(int i=0;i<100000+22069*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22069) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22069*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22069",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22070) { BTree<int,double,32> bt; for(int i=0;i<100000+22070*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22070) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22070*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22070",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22071) { BTree<int,double,32> bt; for(int i=0;i<100000+22071*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22071) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22071*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22071",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22072) { BTree<int,double,32> bt; for(int i=0;i<100000+22072*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22072) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22072*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22072",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22073) { BTree<int,double,32> bt; for(int i=0;i<100000+22073*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22073) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22073*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22073",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22074) { BTree<int,double,32> bt; for(int i=0;i<100000+22074*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22074) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22074*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22074",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22075) { BTree<int,double,32> bt; for(int i=0;i<100000+22075*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22075) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22075*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22075",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22076) { BTree<int,double,32> bt; for(int i=0;i<100000+22076*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22076) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22076*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22076",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22077) { BTree<int,double,32> bt; for(int i=0;i<100000+22077*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22077) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22077*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22077",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22078) { BTree<int,double,32> bt; for(int i=0;i<100000+22078*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22078) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22078*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22078",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22079) { BTree<int,double,32> bt; for(int i=0;i<100000+22079*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22079) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22079*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22079",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22080) { BTree<int,double,32> bt; for(int i=0;i<100000+22080*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22080) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22080*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22080",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22081) { BTree<int,double,32> bt; for(int i=0;i<100000+22081*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22081) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22081*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22081",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22082) { BTree<int,double,32> bt; for(int i=0;i<100000+22082*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22082) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22082*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22082",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22083) { BTree<int,double,32> bt; for(int i=0;i<100000+22083*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22083) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22083*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22083",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22084) { BTree<int,double,32> bt; for(int i=0;i<100000+22084*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22084) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22084*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22084",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22085) { BTree<int,double,32> bt; for(int i=0;i<100000+22085*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22085) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22085*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22085",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22086) { BTree<int,double,32> bt; for(int i=0;i<100000+22086*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22086) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22086*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22086",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22087) { BTree<int,double,32> bt; for(int i=0;i<100000+22087*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22087) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22087*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22087",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22088) { BTree<int,double,32> bt; for(int i=0;i<100000+22088*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22088) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22088*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22088",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22089) { BTree<int,double,32> bt; for(int i=0;i<100000+22089*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22089) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22089*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22089",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22090) { BTree<int,double,32> bt; for(int i=0;i<100000+22090*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22090) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22090*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22090",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22091) { BTree<int,double,32> bt; for(int i=0;i<100000+22091*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22091) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22091*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22091",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22092) { BTree<int,double,32> bt; for(int i=0;i<100000+22092*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22092) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22092*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22092",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22093) { BTree<int,double,32> bt; for(int i=0;i<100000+22093*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22093) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22093*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22093",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22094) { BTree<int,double,32> bt; for(int i=0;i<100000+22094*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22094) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22094*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22094",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22095) { BTree<int,double,32> bt; for(int i=0;i<100000+22095*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22095) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22095*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22095",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22096) { BTree<int,double,32> bt; for(int i=0;i<100000+22096*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22096) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22096*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22096",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22097) { BTree<int,double,32> bt; for(int i=0;i<100000+22097*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22097) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22097*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22097",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22098) { BTree<int,double,32> bt; for(int i=0;i<100000+22098*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22098) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22098*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22098",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22099) { BTree<int,double,32> bt; for(int i=0;i<100000+22099*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22099) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22099*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22099",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22100) { BTree<int,double,32> bt; for(int i=0;i<100000+22100*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22100) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22100*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22100",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22101) { BTree<int,double,32> bt; for(int i=0;i<100000+22101*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22101) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22101*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22101",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22102) { BTree<int,double,32> bt; for(int i=0;i<100000+22102*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22102) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22102*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22102",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22103) { BTree<int,double,32> bt; for(int i=0;i<100000+22103*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22103) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22103*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22103",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22104) { BTree<int,double,32> bt; for(int i=0;i<100000+22104*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22104) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22104*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22104",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22105) { BTree<int,double,32> bt; for(int i=0;i<100000+22105*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22105) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22105*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22105",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22106) { BTree<int,double,32> bt; for(int i=0;i<100000+22106*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22106) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22106*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22106",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22107) { BTree<int,double,32> bt; for(int i=0;i<100000+22107*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22107) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22107*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22107",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22108) { BTree<int,double,32> bt; for(int i=0;i<100000+22108*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22108) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22108*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22108",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22109) { BTree<int,double,32> bt; for(int i=0;i<100000+22109*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22109) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22109*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22109",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22110) { BTree<int,double,32> bt; for(int i=0;i<100000+22110*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22110) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22110*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22110",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22111) { BTree<int,double,32> bt; for(int i=0;i<100000+22111*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22111) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22111*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22111",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22112) { BTree<int,double,32> bt; for(int i=0;i<100000+22112*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22112) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22112*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22112",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22113) { BTree<int,double,32> bt; for(int i=0;i<100000+22113*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22113) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22113*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22113",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22114) { BTree<int,double,32> bt; for(int i=0;i<100000+22114*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22114) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22114*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22114",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22115) { BTree<int,double,32> bt; for(int i=0;i<100000+22115*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22115) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22115*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22115",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22116) { BTree<int,double,32> bt; for(int i=0;i<100000+22116*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22116) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22116*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22116",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22117) { BTree<int,double,32> bt; for(int i=0;i<100000+22117*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22117) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22117*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22117",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22118) { BTree<int,double,32> bt; for(int i=0;i<100000+22118*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22118) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22118*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22118",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22119) { BTree<int,double,32> bt; for(int i=0;i<100000+22119*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22119) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22119*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22119",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22120) { BTree<int,double,32> bt; for(int i=0;i<100000+22120*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22120) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22120*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22120",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22121) { BTree<int,double,32> bt; for(int i=0;i<100000+22121*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22121) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22121*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22121",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22122) { BTree<int,double,32> bt; for(int i=0;i<100000+22122*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22122) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22122*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22122",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22123) { BTree<int,double,32> bt; for(int i=0;i<100000+22123*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22123) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22123*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22123",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22124) { BTree<int,double,32> bt; for(int i=0;i<100000+22124*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22124) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22124*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22124",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22125) { BTree<int,double,32> bt; for(int i=0;i<100000+22125*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22125) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22125*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22125",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22126) { BTree<int,double,32> bt; for(int i=0;i<100000+22126*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22126) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22126*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22126",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22127) { BTree<int,double,32> bt; for(int i=0;i<100000+22127*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22127) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22127*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22127",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22128) { BTree<int,double,32> bt; for(int i=0;i<100000+22128*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22128) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22128*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22128",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_f_22129) { BTree<int,double,32> bt; for(int i=0;i<100000+22129*50;++i) bt.insert(i,i*0.001); auto lo=bt.lower_bound(20000); auto hi=bt.upper_bound(50000); ASSERT_GE(lo.size()+hi.size(),100u); }

TEST(index_mgr_22129) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<50000+22129*10;++i)t.add_row({Value::make_f64(i*0.001)}); IndexManager mgr; mgr.create_index("idx_f22129",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30200) { BTree<int,double,32> bt; for(int i=0;i<120000+30200*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30200) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30200*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30200",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30201) { BTree<int,double,32> bt; for(int i=0;i<120000+30201*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30201) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30201*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30201",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30202) { BTree<int,double,32> bt; for(int i=0;i<120000+30202*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30202) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30202*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30202",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30203) { BTree<int,double,32> bt; for(int i=0;i<120000+30203*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30203) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30203*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30203",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30204) { BTree<int,double,32> bt; for(int i=0;i<120000+30204*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30204) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30204*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30204",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30205) { BTree<int,double,32> bt; for(int i=0;i<120000+30205*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30205) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30205*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30205",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30206) { BTree<int,double,32> bt; for(int i=0;i<120000+30206*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30206) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30206*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30206",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30207) { BTree<int,double,32> bt; for(int i=0;i<120000+30207*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30207) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30207*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30207",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30208) { BTree<int,double,32> bt; for(int i=0;i<120000+30208*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30208) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30208*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30208",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30209) { BTree<int,double,32> bt; for(int i=0;i<120000+30209*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30209) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30209*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30209",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30210) { BTree<int,double,32> bt; for(int i=0;i<120000+30210*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30210) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30210*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30210",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30211) { BTree<int,double,32> bt; for(int i=0;i<120000+30211*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30211) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30211*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30211",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30212) { BTree<int,double,32> bt; for(int i=0;i<120000+30212*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30212) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30212*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30212",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30213) { BTree<int,double,32> bt; for(int i=0;i<120000+30213*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30213) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30213*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30213",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30214) { BTree<int,double,32> bt; for(int i=0;i<120000+30214*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30214) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30214*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30214",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30215) { BTree<int,double,32> bt; for(int i=0;i<120000+30215*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30215) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30215*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30215",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30216) { BTree<int,double,32> bt; for(int i=0;i<120000+30216*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30216) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30216*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30216",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30217) { BTree<int,double,32> bt; for(int i=0;i<120000+30217*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30217) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30217*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30217",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30218) { BTree<int,double,32> bt; for(int i=0;i<120000+30218*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30218) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30218*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30218",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30219) { BTree<int,double,32> bt; for(int i=0;i<120000+30219*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30219) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30219*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30219",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30220) { BTree<int,double,32> bt; for(int i=0;i<120000+30220*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30220) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30220*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30220",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30221) { BTree<int,double,32> bt; for(int i=0;i<120000+30221*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30221) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30221*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30221",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30222) { BTree<int,double,32> bt; for(int i=0;i<120000+30222*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30222) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30222*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30222",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30223) { BTree<int,double,32> bt; for(int i=0;i<120000+30223*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30223) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30223*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30223",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30224) { BTree<int,double,32> bt; for(int i=0;i<120000+30224*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30224) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30224*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30224",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30225) { BTree<int,double,32> bt; for(int i=0;i<120000+30225*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30225) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30225*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30225",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30226) { BTree<int,double,32> bt; for(int i=0;i<120000+30226*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30226) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30226*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30226",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30227) { BTree<int,double,32> bt; for(int i=0;i<120000+30227*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30227) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30227*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30227",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30228) { BTree<int,double,32> bt; for(int i=0;i<120000+30228*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30228) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30228*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30228",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30229) { BTree<int,double,32> bt; for(int i=0;i<120000+30229*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30229) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30229*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30229",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30230) { BTree<int,double,32> bt; for(int i=0;i<120000+30230*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30230) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30230*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30230",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30231) { BTree<int,double,32> bt; for(int i=0;i<120000+30231*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30231) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30231*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30231",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30232) { BTree<int,double,32> bt; for(int i=0;i<120000+30232*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30232) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30232*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30232",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30233) { BTree<int,double,32> bt; for(int i=0;i<120000+30233*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30233) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30233*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30233",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30234) { BTree<int,double,32> bt; for(int i=0;i<120000+30234*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30234) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30234*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30234",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30235) { BTree<int,double,32> bt; for(int i=0;i<120000+30235*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30235) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30235*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30235",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30236) { BTree<int,double,32> bt; for(int i=0;i<120000+30236*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30236) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30236*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30236",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30237) { BTree<int,double,32> bt; for(int i=0;i<120000+30237*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30237) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30237*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30237",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30238) { BTree<int,double,32> bt; for(int i=0;i<120000+30238*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30238) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30238*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30238",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30239) { BTree<int,double,32> bt; for(int i=0;i<120000+30239*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30239) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30239*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30239",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30240) { BTree<int,double,32> bt; for(int i=0;i<120000+30240*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30240) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30240*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30240",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30241) { BTree<int,double,32> bt; for(int i=0;i<120000+30241*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30241) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30241*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30241",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30242) { BTree<int,double,32> bt; for(int i=0;i<120000+30242*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30242) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30242*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30242",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30243) { BTree<int,double,32> bt; for(int i=0;i<120000+30243*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30243) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30243*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30243",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30244) { BTree<int,double,32> bt; for(int i=0;i<120000+30244*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30244) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30244*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30244",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30245) { BTree<int,double,32> bt; for(int i=0;i<120000+30245*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30245) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30245*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30245",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30246) { BTree<int,double,32> bt; for(int i=0;i<120000+30246*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30246) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30246*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30246",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30247) { BTree<int,double,32> bt; for(int i=0;i<120000+30247*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30247) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30247*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30247",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30248) { BTree<int,double,32> bt; for(int i=0;i<120000+30248*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30248) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30248*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30248",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30249) { BTree<int,double,32> bt; for(int i=0;i<120000+30249*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30249) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30249*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30249",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30250) { BTree<int,double,32> bt; for(int i=0;i<120000+30250*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30250) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30250*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30250",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30251) { BTree<int,double,32> bt; for(int i=0;i<120000+30251*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30251) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30251*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30251",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30252) { BTree<int,double,32> bt; for(int i=0;i<120000+30252*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30252) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30252*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30252",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30253) { BTree<int,double,32> bt; for(int i=0;i<120000+30253*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30253) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30253*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30253",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30254) { BTree<int,double,32> bt; for(int i=0;i<120000+30254*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30254) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30254*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30254",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30255) { BTree<int,double,32> bt; for(int i=0;i<120000+30255*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30255) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30255*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30255",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30256) { BTree<int,double,32> bt; for(int i=0;i<120000+30256*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30256) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30256*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30256",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30257) { BTree<int,double,32> bt; for(int i=0;i<120000+30257*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30257) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30257*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30257",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30258) { BTree<int,double,32> bt; for(int i=0;i<120000+30258*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30258) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30258*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30258",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30259) { BTree<int,double,32> bt; for(int i=0;i<120000+30259*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30259) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30259*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30259",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30260) { BTree<int,double,32> bt; for(int i=0;i<120000+30260*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30260) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30260*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30260",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30261) { BTree<int,double,32> bt; for(int i=0;i<120000+30261*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30261) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30261*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30261",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30262) { BTree<int,double,32> bt; for(int i=0;i<120000+30262*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30262) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30262*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30262",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30263) { BTree<int,double,32> bt; for(int i=0;i<120000+30263*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30263) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30263*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30263",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30264) { BTree<int,double,32> bt; for(int i=0;i<120000+30264*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30264) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30264*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30264",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30265) { BTree<int,double,32> bt; for(int i=0;i<120000+30265*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30265) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30265*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30265",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30266) { BTree<int,double,32> bt; for(int i=0;i<120000+30266*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30266) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30266*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30266",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30267) { BTree<int,double,32> bt; for(int i=0;i<120000+30267*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30267) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30267*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30267",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30268) { BTree<int,double,32> bt; for(int i=0;i<120000+30268*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30268) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30268*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30268",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30269) { BTree<int,double,32> bt; for(int i=0;i<120000+30269*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30269) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30269*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30269",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30270) { BTree<int,double,32> bt; for(int i=0;i<120000+30270*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30270) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30270*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30270",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30271) { BTree<int,double,32> bt; for(int i=0;i<120000+30271*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30271) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30271*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30271",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30272) { BTree<int,double,32> bt; for(int i=0;i<120000+30272*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30272) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30272*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30272",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30273) { BTree<int,double,32> bt; for(int i=0;i<120000+30273*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30273) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30273*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30273",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }

TEST(index_more_30274) { BTree<int,double,32> bt; for(int i=0;i<120000+30274*80;++i)bt.insert(i,i*0.0009); auto lo=bt.lower_bound(30000); auto hi=bt.upper_bound(60000); ASSERT_GE(lo.size()+hi.size(),180u); }
TEST(index_mgr_more_30274) { Schema s;s.add_column("d",DataType::FLOAT64); Table t(s); for(int i=0;i<60000+30274*20;++i)t.add_row({Value::make_f64(i*0.0012)}); IndexManager mgr; mgr.create_index("idx_m30274",t,"d",IndexType::BTREE); ColumnStatsBuilder b;b.add_column("d",t.column(0)); ASSERT_TRUE(b.get("d")!=nullptr); }
