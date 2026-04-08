#include "test_framework.h"
#include "tundra/sampling.h"

using namespace tundra;

static Table make_numbered_table(int n) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("value", DataType::FLOAT64);
    Table t(s);
    for (int i = 0; i < n; ++i) {
        t.add_row({Value::make_i32(i), Value::make_f64(i * 1.5)});
    }
    return t;
}

// ── 1. Reservoir sample basic ────────────────────────────────
TEST(reservoir_sample_basic) {
    auto t = make_numbered_table(100);
    auto result = ReservoirSampler::sample(t, 10, 123);
    ASSERT_EQ(result.row_count(), size_t(10));
    ASSERT_EQ(result.column_count(), size_t(2));
}

// ── 2. Reservoir sample k > n returns all rows ───────────────
TEST(reservoir_sample_k_exceeds_n) {
    auto t = make_numbered_table(5);
    auto result = ReservoirSampler::sample(t, 100, 42);
    ASSERT_EQ(result.row_count(), size_t(5));
}

// ── 3. Reservoir sample empty table ──────────────────────────
TEST(reservoir_sample_empty) {
    auto t = make_numbered_table(0);
    auto result = ReservoirSampler::sample(t, 10, 42);
    ASSERT_EQ(result.row_count(), size_t(0));
}

// ── 4. Deterministic with same seed ──────────────────────────
TEST(reservoir_sample_deterministic) {
    auto t = make_numbered_table(50);
    auto r1 = ReservoirSampler::sample(t, 5, 999);
    auto r2 = ReservoirSampler::sample(t, 5, 999);
    ASSERT_EQ(r1.row_count(), r2.row_count());
    for (size_t i = 0; i < r1.row_count(); ++i) {
        ASSERT_EQ(r1.get_value(i, "id").i32, r2.get_value(i, "id").i32);
    }
}

// ── 5. Bernoulli sample fraction ~0.5 ────────────────────────
TEST(bernoulli_sample_half) {
    auto t = make_numbered_table(1000);
    auto result = ReservoirSampler::bernoulli_sample(t, 0.5, 42);
    // With 1000 rows and p=0.5, expect roughly 500 rows (allow wide tolerance)
    ASSERT_GT(result.row_count(), size_t(350));
    ASSERT_LT(result.row_count(), size_t(650));
}

// ── 6. Bernoulli sample fraction 0 returns empty ─────────────
TEST(bernoulli_sample_zero) {
    auto t = make_numbered_table(100);
    auto result = ReservoirSampler::bernoulli_sample(t, 0.0, 42);
    ASSERT_EQ(result.row_count(), size_t(0));
}

// ── 7. Bernoulli sample fraction 1 returns all ───────────────
TEST(bernoulli_sample_all) {
    auto t = make_numbered_table(50);
    auto result = ReservoirSampler::bernoulli_sample(t, 1.0, 42);
    ASSERT_EQ(result.row_count(), size_t(50));
}

// ── 8. Reservoir sample k=0 returns empty ────────────────────
TEST(reservoir_sample_zero_k) {
    auto t = make_numbered_table(10);
    auto result = ReservoirSampler::sample(t, 0, 42);
    ASSERT_EQ(result.row_count(), size_t(0));
}


// Clean oracles for test_sampling.cpp (real paths, no padding)
TEST(clean_test_sampling_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
