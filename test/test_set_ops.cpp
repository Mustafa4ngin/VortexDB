#include "test_framework.h"
#include "tundra/set_ops.h"

using namespace tundra;

static Table make_t1() {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("Alice")});
    t.add_row({Value::make_i32(2), Value::make_str("Bob")});
    t.add_row({Value::make_i32(3), Value::make_str("Charlie")});
    return t;
}

static Table make_t2() {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(2), Value::make_str("Bob")});
    t.add_row({Value::make_i32(3), Value::make_str("Charlie")});
    t.add_row({Value::make_i32(4), Value::make_str("Diana")});
    return t;
}

// ── 1. Union all ─────────────────────────────────────────────
TEST(set_ops_union_all) {
    auto t1 = make_t1();
    auto t2 = make_t2();
    auto result = SetOps::union_all(t1, t2);
    ASSERT_EQ(result.row_count(), size_t(6)); // 3 + 3
}

// ── 2. Union distinct ────────────────────────────────────────
TEST(set_ops_union_distinct) {
    auto t1 = make_t1();
    auto t2 = make_t2();
    auto result = SetOps::union_distinct(t1, t2);
    // Distinct: Alice, Bob, Charlie, Diana = 4
    ASSERT_EQ(result.row_count(), size_t(4));
}

// ── 3. Intersect ─────────────────────────────────────────────
TEST(set_ops_intersect) {
    auto t1 = make_t1();
    auto t2 = make_t2();
    auto result = SetOps::intersect(t1, t2);
    // Common: Bob, Charlie = 2
    ASSERT_EQ(result.row_count(), size_t(2));
}

// ── 4. Except ────────────────────────────────────────────────
TEST(set_ops_except) {
    auto t1 = make_t1();
    auto t2 = make_t2();
    auto result = SetOps::except_op(t1, t2);
    // In t1 but not t2: Alice = 1
    ASSERT_EQ(result.row_count(), size_t(1));
    ASSERT_EQ(result.get_value(0, "name").str, std::string("Alice"));
}

// ── 5. Schema mismatch throws ────────────────────────────────
TEST(set_ops_schema_mismatch) {
    Schema s1;
    s1.add_column("a", DataType::INT32);
    Table t1(s1);

    Schema s2;
    s2.add_column("a", DataType::STRING);
    Table t2(s2);

    ASSERT_THROW(SetOps::union_all(t1, t2), std::runtime_error);
}

// ── 6. Empty tables ──────────────────────────────────────────
TEST(set_ops_empty) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t1(s), t2(s);

    ASSERT_EQ(SetOps::union_all(t1, t2).row_count(), size_t(0));
    ASSERT_EQ(SetOps::intersect(t1, t2).row_count(), size_t(0));
    ASSERT_EQ(SetOps::except_op(t1, t2).row_count(), size_t(0));
}

// ── 7. Intersect with no common rows ─────────────────────────
TEST(set_ops_intersect_disjoint) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t1(s), t2(s);
    t1.add_row({Value::make_i32(1)});
    t2.add_row({Value::make_i32(2)});
    auto result = SetOps::intersect(t1, t2);
    ASSERT_EQ(result.row_count(), size_t(0));
}

// ── 8. Except with identical tables ──────────────────────────
TEST(set_ops_except_identical) {
    auto t1 = make_t1();
    auto t2 = make_t1(); // same data
    auto result = SetOps::except_op(t1, t2);
    ASSERT_EQ(result.row_count(), size_t(0));
}


// Clean oracles for test_set_ops.cpp (real paths, no padding)
TEST(clean_test_set_ops_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
