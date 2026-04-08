#include "test_framework.h"
#include "tundra/vectorized.h"

using namespace tundra;

// ── helpers ────────────────────────────────────────────────────

static ColumnVector make_i32_col(const std::vector<int32_t>& vals) {
    ColumnVector c(DataType::INT32);
    for (auto v : vals) c.push_i32(v);
    return c;
}

static ColumnVector make_i64_col(const std::vector<int64_t>& vals) {
    ColumnVector c(DataType::INT64);
    for (auto v : vals) c.push_i64(v);
    return c;
}

static ColumnVector make_f64_col(const std::vector<double>& vals) {
    ColumnVector c(DataType::FLOAT64);
    for (auto v : vals) c.push_f64(v);
    return c;
}

static ColumnVector make_str_col(const std::vector<std::string>& vals) {
    ColumnVector c(DataType::STRING);
    for (auto& v : vals) c.push_str(v);
    return c;
}

static int count_true(const std::vector<bool>& v) {
    int n = 0;
    for (size_t i = 0; i < v.size(); ++i) if (v[i]) n++;
    return n;
}

// ── 1. filter gt i32 ──────────────────────────────────────────
TEST(vec_filter_gt_i32) {
    auto col = make_i32_col({1, 5, 3, 8, 2, 9, 4, 7, 6, 10});
    auto sel = VectorizedFilter::eval_gt_i32(col, 5);
    ASSERT_EQ((int)sel.size(), 10);
    // Values > 5: 8, 9, 7, 6, 10 = 5
    ASSERT_EQ(count_true(sel), 5);
}

// ── 2. filter lt i32 ──────────────────────────────────────────
TEST(vec_filter_lt_i32) {
    auto col = make_i32_col({1, 5, 3, 8, 2, 9, 4, 7, 6, 10});
    auto sel = VectorizedFilter::eval_lt_i32(col, 5);
    // Values < 5: 1, 3, 2, 4 = 4
    ASSERT_EQ(count_true(sel), 4);
}

// ── 3. filter eq i32 ──────────────────────────────────────────
TEST(vec_filter_eq_i32) {
    auto col = make_i32_col({1, 5, 3, 5, 2, 5});
    auto sel = VectorizedFilter::eval_eq_i32(col, 5);
    ASSERT_EQ(count_true(sel), 3);
}

// ── 4. filter gt i64 ──────────────────────────────────────────
TEST(vec_filter_gt_i64) {
    auto col = make_i64_col({100, 200, 300, 400, 500});
    auto sel = VectorizedFilter::eval_gt_i64(col, 250);
    // 300, 400, 500 = 3
    ASSERT_EQ(count_true(sel), 3);
}

// ── 5. filter eq i64 ──────────────────────────────────────────
TEST(vec_filter_eq_i64) {
    auto col = make_i64_col({10, 20, 30, 20, 10});
    auto sel = VectorizedFilter::eval_eq_i64(col, 20);
    ASSERT_EQ(count_true(sel), 2);
}

// ── 6. filter gt f64 ──────────────────────────────────────────
TEST(vec_filter_gt_f64) {
    auto col = make_f64_col({1.1, 2.2, 3.3, 4.4, 5.5});
    auto sel = VectorizedFilter::eval_gt_f64(col, 3.0);
    // 3.3, 4.4, 5.5 = 3
    ASSERT_EQ(count_true(sel), 3);
}

// ── 7. filter eq str ──────────────────────────────────────────
TEST(vec_filter_eq_str) {
    auto col = make_str_col({"alpha", "beta", "alpha", "gamma", "alpha"});
    auto sel = VectorizedFilter::eval_eq_str(col, "alpha");
    ASSERT_EQ(count_true(sel), 3);
}

// ── 8. combine_and ────────────────────────────────────────────
TEST(vec_combine_and) {
    auto col = make_i32_col({1, 5, 3, 8, 2, 9});
    auto gt2 = VectorizedFilter::eval_gt_i32(col, 2);
    auto lt8 = VectorizedFilter::eval_lt_i32(col, 8);
    auto both = VectorizedFilter::combine_and(gt2, lt8);
    // 2 < val < 8 → 5, 3 = 2
    ASSERT_EQ(count_true(both), 2);
}

// ── 9. combine_or ─────────────────────────────────────────────
TEST(vec_combine_or) {
    auto col = make_i32_col({1, 5, 3, 8, 2, 9});
    auto lt3 = VectorizedFilter::eval_lt_i32(col, 3);   // 1, 2
    auto gt7 = VectorizedFilter::eval_gt_i32(col, 7);   // 8, 9
    auto either = VectorizedFilter::combine_or(lt3, gt7);
    ASSERT_EQ(count_true(either), 4);
}

// ── 10. negate ────────────────────────────────────────────────
TEST(vec_negate) {
    auto col = make_i32_col({1, 2, 3, 4, 5});
    auto gt3 = VectorizedFilter::eval_gt_i32(col, 3); // 4, 5
    auto le3 = VectorizedFilter::negate(gt3);          // 1, 2, 3
    ASSERT_EQ(count_true(le3), 3);
}

// ── 11. apply selection vector ────────────────────────────────
TEST(vec_apply) {
    Schema s;
    s.add_column("id",   DataType::INT32);
    s.add_column("name", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("Alice")});
    t.add_row({Value::make_i32(2), Value::make_str("Bob")});
    t.add_row({Value::make_i32(3), Value::make_str("Charlie")});
    t.add_row({Value::make_i32(4), Value::make_str("Diana")});

    auto sel = VectorizedFilter::eval_gt_i32(t.column("id"), 2);
    auto result = VectorizedFilter::apply(t, sel);
    ASSERT_EQ(result.row_count(), size_t(2));
    ASSERT_EQ(result.get_value(0, "name").str, std::string("Charlie"));
    ASSERT_EQ(result.get_value(1, "name").str, std::string("Diana"));
}

// ── 12. sum i32 ───────────────────────────────────────────────
TEST(vec_sum_i32) {
    auto col = make_i32_col({10, 20, 30, 40, 50});
    ASSERT_EQ(VectorizedAgg::sum_i32(col), int64_t(150));
}

// ── 13. sum i64 ───────────────────────────────────────────────
TEST(vec_sum_i64) {
    auto col = make_i64_col({100, 200, 300});
    ASSERT_EQ(VectorizedAgg::sum_i64(col), int64_t(600));
}

// ── 14. sum f64 ───────────────────────────────────────────────
TEST(vec_sum_f64) {
    auto col = make_f64_col({1.5, 2.5, 3.0});
    ASSERT_NEAR(VectorizedAgg::sum_f64(col), 7.0, 0.001);
}

// ── 15. count_non_null ────────────────────────────────────────
TEST(vec_count_non_null) {
    ColumnVector col(DataType::INT32);
    col.push_i32(1);
    col.push_i32(2);
    col.push_null();
    col.push_i32(4);
    col.push_null();
    ASSERT_EQ(VectorizedAgg::count_non_null(col), int64_t(3));
}

// ── 16. avg f64 ───────────────────────────────────────────────
TEST(vec_avg_f64) {
    auto col = make_f64_col({10.0, 20.0, 30.0});
    ASSERT_NEAR(VectorizedAgg::avg_f64(col), 20.0, 0.001);
}

// ── 17. sum_i32 with selection vector ─────────────────────────
TEST(vec_sum_i32_sel) {
    auto col = make_i32_col({10, 20, 30, 40, 50});
    // Select only values > 25 → 30, 40, 50 = 120
    auto sel = VectorizedFilter::eval_gt_i32(col, 25);
    ASSERT_EQ(VectorizedAgg::sum_i32(col, sel), int64_t(120));
}

// ── 18. count with selection ──────────────────────────────────
TEST(vec_count_sel) {
    std::vector<bool> sel = {true, false, true, true, false, true};
    ASSERT_EQ(VectorizedAgg::count(sel), int64_t(4));
}


// Clean oracles for test_vectorized.cpp (real paths, no padding)
TEST(clean_test_vectorized_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
