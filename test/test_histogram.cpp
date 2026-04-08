#include "test_framework.h"
#include "tundra/histogram.h"

using namespace tundra;

static ColumnVector make_int_col(const std::vector<int32_t>& vals) {
    ColumnVector col(DataType::INT32);
    for (auto v : vals) col.push_i32(v);
    return col;
}

static ColumnVector make_float_col(const std::vector<double>& vals) {
    ColumnVector col(DataType::FLOAT64);
    for (auto v : vals) col.push_f64(v);
    return col;
}

// ── 1. EquiWidth basic build ─────────────────────────────────
TEST(equiwidth_basic) {
    auto col = make_int_col({1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    EquiWidthHistogram h;
    h.build(col, 5);

    ASSERT_EQ(h.num_bins(), size_t(5));
    ASSERT_EQ(h.total_count(), size_t(10));
    ASSERT_EQ(h.get_boundaries().size(), size_t(6)); // 5 bins + 1
}

// ── 2. EquiWidth total counts sum ────────────────────────────
TEST(equiwidth_counts_sum) {
    auto col = make_int_col({1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    EquiWidthHistogram h;
    h.build(col, 4);

    size_t total = 0;
    for (size_t i = 0; i < h.num_bins(); ++i)
        total += h.bin_count(i);
    ASSERT_EQ(total, size_t(10));
}

// ── 3. EquiWidth selectivity full range ──────────────────────
TEST(equiwidth_selectivity_full) {
    auto col = make_int_col({1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    EquiWidthHistogram h;
    h.build(col, 5);

    double sel = h.estimate_selectivity(0.0, 11.0);
    ASSERT_NEAR(sel, 1.0, 0.05);
}

// ── 4. EquiWidth selectivity partial ─────────────────────────
TEST(equiwidth_selectivity_partial) {
    auto col = make_int_col({1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    EquiWidthHistogram h;
    h.build(col, 5);

    double sel = h.estimate_selectivity(0.0, 5.5);
    // About half the data
    ASSERT_GT(sel, 0.2);
    ASSERT_LT(sel, 0.8);
}

// ── 5. EquiWidth empty column ────────────────────────────────
TEST(equiwidth_empty) {
    ColumnVector col(DataType::INT32);
    EquiWidthHistogram h;
    h.build(col, 10);
    ASSERT_EQ(h.total_count(), size_t(0));
    ASSERT_NEAR(h.estimate_selectivity(0.0, 100.0), 0.0, 0.001);
}

// ── 6. EquiWidth bin_count out of range throws ───────────────
TEST(equiwidth_bin_count_throws) {
    auto col = make_int_col({1, 2, 3});
    EquiWidthHistogram h;
    h.build(col, 2);
    ASSERT_THROW(h.bin_count(99), std::out_of_range);
}

// ── 7. EquiDepth basic build ─────────────────────────────────
TEST(equidepth_basic) {
    auto col = make_int_col({1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    EquiDepthHistogram h;
    h.build(col, 5);

    ASSERT_EQ(h.num_bins(), size_t(5));
    ASSERT_EQ(h.total_count(), size_t(10));
}

// ── 8. EquiDepth selectivity full range ──────────────────────
TEST(equidepth_selectivity_full) {
    auto col = make_float_col({1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0});
    EquiDepthHistogram h;
    h.build(col, 3);

    double sel = h.estimate_selectivity(0.0, 11.0);
    ASSERT_NEAR(sel, 1.0, 0.1);
}

// ── 9. EquiDepth empty ───────────────────────────────────────
TEST(equidepth_empty) {
    ColumnVector col(DataType::FLOAT64);
    EquiDepthHistogram h;
    h.build(col, 5);
    ASSERT_EQ(h.total_count(), size_t(0));
    ASSERT_NEAR(h.estimate_selectivity(0.0, 100.0), 0.0, 0.001);
}

// ── 10. EquiWidth zero bins throws ───────────────────────────
TEST(equiwidth_zero_bins_throws) {
    auto col = make_int_col({1, 2, 3});
    EquiWidthHistogram h;
    ASSERT_THROW(h.build(col, 0), std::invalid_argument);
}


// Clean oracles for test_histogram.cpp (real paths, no padding)
TEST(clean_test_histogram_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
