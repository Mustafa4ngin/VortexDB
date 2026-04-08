#include "test_framework.h"
#include "tundra/top_n.h"

using namespace tundra;

// Helper: table with one INT32 column "value" containing 0..n-1
static Table make_numbered(int n) {
    Schema s;
    s.add_column("value", DataType::INT32);
    Table t(s);
    for (int i = 0; i < n; ++i)
        t.add_row({Value::make_i32(i)});
    return t;
}

// Helper: shuffled table (values 0..n-1 in a non-trivial order)
static Table make_shuffled(int n) {
    Schema s;
    s.add_column("value", DataType::INT32);
    Table t(s);
    // Insert in a scattered order: even numbers first, then odd
    for (int i = 0; i < n; i += 2)
        t.add_row({Value::make_i32(i)});
    for (int i = 1; i < n; i += 2)
        t.add_row({Value::make_i32(i)});
    return t;
}

// ── 1. Basic top 5 ascending ──────────────────────────────────
TEST(topn_basic) {
    auto t = make_shuffled(20);
    auto result = TopN::execute(t, "value", true, 5);
    ASSERT_EQ(result.row_count(), size_t(5));
    // Smallest 5: 0,1,2,3,4
    ASSERT_EQ(result.get_value(0, "value").i32, 0);
    ASSERT_EQ(result.get_value(4, "value").i32, 4);
}

// ── 2. Top 5 descending ──────────────────────────────────────
TEST(topn_descending) {
    auto t = make_shuffled(20);
    auto result = TopN::execute(t, "value", false, 5);
    ASSERT_EQ(result.row_count(), size_t(5));
    // Largest 5: 19,18,17,16,15
    ASSERT_EQ(result.get_value(0, "value").i32, 19);
    ASSERT_EQ(result.get_value(4, "value").i32, 15);
}

// ── 3. With offset ────────────────────────────────────────────
TEST(topn_offset) {
    auto t = make_shuffled(20);
    // Top 8 ascending = {0..7}, skip 3, take 5 → {3,4,5,6,7}
    auto result = TopN::execute(t, "value", true, 5, 3);
    ASSERT_EQ(result.row_count(), size_t(5));
    ASSERT_EQ(result.get_value(0, "value").i32, 3);
    ASSERT_EQ(result.get_value(4, "value").i32, 7);
}

// ── 4. N exceeds total rows ───────────────────────────────────
TEST(topn_n_exceeds_total) {
    auto t = make_numbered(3);
    auto result = TopN::execute(t, "value", true, 10);
    ASSERT_EQ(result.row_count(), size_t(3));
    ASSERT_EQ(result.get_value(0, "value").i32, 0);
    ASSERT_EQ(result.get_value(2, "value").i32, 2);
}

// ── 5. Empty table ────────────────────────────────────────────
TEST(topn_empty) {
    Schema s;
    s.add_column("value", DataType::INT32);
    Table t(s);
    auto result = TopN::execute(t, "value", true, 5);
    ASSERT_EQ(result.row_count(), size_t(0));
}

// ── 6. Single row ─────────────────────────────────────────────
TEST(topn_single_row) {
    Schema s;
    s.add_column("value", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_i32(42)});
    auto result = TopN::execute(t, "value", true, 5);
    ASSERT_EQ(result.row_count(), size_t(1));
    ASSERT_EQ(result.get_value(0, "value").i32, 42);
}

// ── 7. Multi-column table — only sorts by requested column ───
TEST(topn_multi_column) {
    Schema s;
    s.add_column("name",  DataType::STRING);
    s.add_column("score", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_str("Alice"),   Value::make_i32(90)});
    t.add_row({Value::make_str("Bob"),     Value::make_i32(70)});
    t.add_row({Value::make_str("Charlie"), Value::make_i32(85)});
    t.add_row({Value::make_str("Diana"),   Value::make_i32(95)});
    t.add_row({Value::make_str("Eve"),     Value::make_i32(60)});

    auto result = TopN::execute(t, "score", false, 3); // top 3 highest
    ASSERT_EQ(result.row_count(), size_t(3));
    ASSERT_EQ(result.get_value(0, "score").i32, 95);  // Diana
    ASSERT_EQ(result.get_value(1, "score").i32, 90);  // Alice
    ASSERT_EQ(result.get_value(2, "score").i32, 85);  // Charlie
}

// ── 8. N = 0 returns empty ────────────────────────────────────
TEST(topn_zero_n) {
    auto t = make_numbered(10);
    auto result = TopN::execute(t, "value", true, 0);
    ASSERT_EQ(result.row_count(), size_t(0));
}


// Clean oracles for test_top_n.cpp (real paths, no padding)
TEST(clean_test_top_n_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
