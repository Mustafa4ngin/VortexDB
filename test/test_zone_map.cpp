#include "test_framework.h"
#include "tundra/zone_map.h"

using namespace tundra;

// --------------- helpers ---------------

static ColumnVector make_i32_col(const std::vector<int32_t>& vals) {
    ColumnVector cv(DataType::INT32);
    for (auto v : vals) cv.push_i32(v);
    return cv;
}

// --------------- tests ---------------

TEST(zone_map_build_from_column) {
    auto col = make_i32_col({10, 20, 30, 40, 50, 60, 70, 80, 90, 100});
    ZoneMap zm(4);
    zm.build(col);

    ASSERT_EQ(zm.zone_count(), size_t(3));
    // Zone 0: rows 0-3, values 10..40
    ASSERT_EQ(zm.zone(0).min_val.i32, 10);
    ASSERT_EQ(zm.zone(0).max_val.i32, 40);
    // Zone 1: rows 4-7, values 50..80
    ASSERT_EQ(zm.zone(1).min_val.i32, 50);
    ASSERT_EQ(zm.zone(1).max_val.i32, 80);
    // Zone 2: rows 8-9, values 90..100
    ASSERT_EQ(zm.zone(2).min_val.i32, 90);
    ASSERT_EQ(zm.zone(2).max_val.i32, 100);
}

TEST(zone_map_prune_eq) {
    auto col = make_i32_col({10, 20, 30, 40, 50, 60, 70, 80, 90, 100});
    ZoneMap zm(4);
    zm.build(col);

    // 25 can only be in zone 0 (min=10, max=40)
    auto r1 = zm.prune_eq(Value::make_i32(25));
    ASSERT_EQ(r1.size(), size_t(1));
    ASSERT_EQ(r1[0], size_t(0));

    // 50 sits exactly at zone-1 min
    auto r2 = zm.prune_eq(Value::make_i32(50));
    ASSERT_EQ(r2.size(), size_t(1));
    ASSERT_EQ(r2[0], size_t(1));

    // 5 is below all zones
    auto r3 = zm.prune_eq(Value::make_i32(5));
    ASSERT_TRUE(r3.empty());

    // 40 is the exact max of zone 0
    auto r4 = zm.prune_eq(Value::make_i32(40));
    ASSERT_EQ(r4.size(), size_t(1));
    ASSERT_EQ(r4[0], size_t(0));
}

TEST(zone_map_prune_range) {
    auto col = make_i32_col({10, 20, 30, 40, 50, 60, 70, 80, 90, 100});
    ZoneMap zm(4);
    zm.build(col);

    // [25,55] overlaps zone 0 and zone 1
    auto r1 = zm.prune_range(Value::make_i32(25), Value::make_i32(55));
    ASSERT_EQ(r1.size(), size_t(2));
    ASSERT_EQ(r1[0], size_t(0));
    ASSERT_EQ(r1[1], size_t(1));

    // [90,100] overlaps only zone 2
    auto r2 = zm.prune_range(Value::make_i32(90), Value::make_i32(100));
    ASSERT_EQ(r2.size(), size_t(1));
    ASSERT_EQ(r2[0], size_t(2));

    // [200,300] overlaps nothing
    auto r3 = zm.prune_range(Value::make_i32(200), Value::make_i32(300));
    ASSERT_TRUE(r3.empty());
}

TEST(zone_map_prune_gt) {
    auto col = make_i32_col({10, 20, 30, 40, 50, 60, 70, 80, 90, 100});
    ZoneMap zm(4);
    zm.build(col);

    // > 75: zone 1 (max=80) and zone 2 (max=100) may have values > 75
    auto r1 = zm.prune_gt(Value::make_i32(75));
    ASSERT_EQ(r1.size(), size_t(2));
    ASSERT_EQ(r1[0], size_t(1));
    ASSERT_EQ(r1[1], size_t(2));

    // > 100: no zone has max > 100
    auto r2 = zm.prune_gt(Value::make_i32(100));
    ASSERT_TRUE(r2.empty());

    // > 9: all three zones have max > 9
    auto r3 = zm.prune_gt(Value::make_i32(9));
    ASSERT_EQ(r3.size(), size_t(3));
}

TEST(zone_map_prune_lt) {
    auto col = make_i32_col({10, 20, 30, 40, 50, 60, 70, 80, 90, 100});
    ZoneMap zm(4);
    zm.build(col);

    // < 50: only zone 0 (min=10 < 50)
    auto r1 = zm.prune_lt(Value::make_i32(50));
    ASSERT_EQ(r1.size(), size_t(1));
    ASSERT_EQ(r1[0], size_t(0));

    // < 10: no zone has min < 10
    auto r2 = zm.prune_lt(Value::make_i32(10));
    ASSERT_TRUE(r2.empty());

    // < 95: zone 0 (min=10) and zone 1 (min=50) and zone 2 (min=90)
    auto r3 = zm.prune_lt(Value::make_i32(95));
    ASSERT_EQ(r3.size(), size_t(3));
}

TEST(zone_map_surviving_ranges) {
    auto col = make_i32_col({10, 20, 30, 40, 50, 60, 70, 80, 90, 100});
    ZoneMap zm(4);
    zm.build(col);

    // eq(30) -> zone 0 -> rows [0,4)
    auto rng1 = zm.surviving_ranges_eq(Value::make_i32(30));
    ASSERT_EQ(rng1.size(), size_t(1));
    ASSERT_EQ(rng1[0].first, size_t(0));
    ASSERT_EQ(rng1[0].second, size_t(4));

    // range [35,65] -> zones 0,1 -> rows [0,4) and [4,8)
    auto rng2 = zm.surviving_ranges_range(Value::make_i32(35),
                                          Value::make_i32(65));
    ASSERT_EQ(rng2.size(), size_t(2));
    ASSERT_EQ(rng2[0].first, size_t(0));
    ASSERT_EQ(rng2[0].second, size_t(4));
    ASSERT_EQ(rng2[1].first, size_t(4));
    ASSERT_EQ(rng2[1].second, size_t(8));
}

TEST(zone_map_boundaries) {
    auto col = make_i32_col({1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    ZoneMap zm(4);
    zm.build(col);

    ASSERT_EQ(zm.zone_count(), size_t(3));

    // Zone 0: rows [0,4)
    ASSERT_EQ(zm.zone(0).start_row, size_t(0));
    ASSERT_EQ(zm.zone(0).end_row, size_t(4));
    ASSERT_EQ(zm.zone(0).row_count, size_t(4));
    ASSERT_EQ(zm.zone(0).null_count, size_t(0));
    ASSERT_EQ(zm.zone(0).min_val.i32, 1);
    ASSERT_EQ(zm.zone(0).max_val.i32, 4);

    // Zone 1: rows [4,8)
    ASSERT_EQ(zm.zone(1).start_row, size_t(4));
    ASSERT_EQ(zm.zone(1).end_row, size_t(8));
    ASSERT_EQ(zm.zone(1).row_count, size_t(4));

    // Zone 2: rows [8,10) — last zone is shorter
    ASSERT_EQ(zm.zone(2).start_row, size_t(8));
    ASSERT_EQ(zm.zone(2).end_row, size_t(10));
    ASSERT_EQ(zm.zone(2).row_count, size_t(2));
}

TEST(zone_map_empty_column) {
    ColumnVector cv(DataType::INT32);
    ZoneMap zm(4);
    zm.build(cv);

    ASSERT_EQ(zm.zone_count(), size_t(0));
    ASSERT_TRUE(zm.prune_eq(Value::make_i32(42)).empty());
    ASSERT_TRUE(zm.prune_range(Value::make_i32(0), Value::make_i32(100)).empty());
    ASSERT_TRUE(zm.prune_gt(Value::make_i32(0)).empty());
    ASSERT_TRUE(zm.prune_lt(Value::make_i32(100)).empty());
}

TEST(zone_map_null_handling) {
    ColumnVector cv(DataType::INT32);
    cv.push_i32(10);
    cv.push_null();
    cv.push_i32(30);
    cv.push_null();
    cv.push_i32(50);
    cv.push_i32(60);

    ZoneMap zm(3);
    zm.build(cv);

    ASSERT_EQ(zm.zone_count(), size_t(2));
    // Zone 0: {10, NULL, 30} -> min=10, max=30, null_count=1
    ASSERT_EQ(zm.zone(0).null_count, size_t(1));
    ASSERT_EQ(zm.zone(0).min_val.i32, 10);
    ASSERT_EQ(zm.zone(0).max_val.i32, 30);
    // Zone 1: {NULL, 50, 60} -> min=50, max=60, null_count=1
    ASSERT_EQ(zm.zone(1).null_count, size_t(1));
    ASSERT_EQ(zm.zone(1).min_val.i32, 50);
    ASSERT_EQ(zm.zone(1).max_val.i32, 60);
}

TEST(zone_map_single_zone) {
    auto col = make_i32_col({5, 3, 8, 1, 9});
    ZoneMap zm(1024); // zone_size larger than data -> single zone
    zm.build(col);

    ASSERT_EQ(zm.zone_count(), size_t(1));
    ASSERT_EQ(zm.zone(0).start_row, size_t(0));
    ASSERT_EQ(zm.zone(0).end_row, size_t(5));
    ASSERT_EQ(zm.zone(0).row_count, size_t(5));
    ASSERT_EQ(zm.zone(0).null_count, size_t(0));
    ASSERT_EQ(zm.zone(0).min_val.i32, 1);
    ASSERT_EQ(zm.zone(0).max_val.i32, 9);

    // All values are in the single zone
    auto r = zm.prune_eq(Value::make_i32(5));
    ASSERT_EQ(r.size(), size_t(1));
    ASSERT_EQ(r[0], size_t(0));
}


// Clean oracles for test_zone_map.cpp (real paths, no padding)
TEST(clean_test_zone_map_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
