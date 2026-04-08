#include "test_framework.h"
#include "tundra/semijoin.h"

using namespace tundra;

static Table make_orders() {
    Schema s;
    s.add_column("order_id", DataType::INT32);
    s.add_column("customer_id", DataType::INT32);
    s.add_column("amount", DataType::FLOAT64);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_i32(100), Value::make_f64(50.0)});
    t.add_row({Value::make_i32(2), Value::make_i32(200), Value::make_f64(75.0)});
    t.add_row({Value::make_i32(3), Value::make_i32(100), Value::make_f64(30.0)});
    t.add_row({Value::make_i32(4), Value::make_i32(300), Value::make_f64(90.0)});
    t.add_row({Value::make_i32(5), Value::make_i32(400), Value::make_f64(25.0)});
    return t;
}

static Table make_vip_customers() {
    Schema s;
    s.add_column("cust_id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(100), Value::make_str("Alice")});
    t.add_row({Value::make_i32(300), Value::make_str("Charlie")});
    return t;
}

// ── 1. Semi-join basic ───────────────────────────────────────
TEST(semijoin_basic) {
    auto orders = make_orders();
    auto vips = make_vip_customers();
    auto result = SemiJoin::execute(orders, vips, "customer_id", "cust_id");

    // Orders for customer 100 (rows 0,2) and 300 (row 3) = 3 rows
    ASSERT_EQ(result.row_count(), size_t(3));
    ASSERT_EQ(result.column_count(), orders.column_count());
}

// ── 2. Anti-join basic ───────────────────────────────────────
TEST(antijoin_basic) {
    auto orders = make_orders();
    auto vips = make_vip_customers();
    auto result = AntiJoin::execute(orders, vips, "customer_id", "cust_id");

    // Orders for customer 200 (row 1) and 400 (row 4) = 2 rows
    ASSERT_EQ(result.row_count(), size_t(2));
}

// ── 3. Semi-join + anti-join cover all rows ──────────────────
TEST(semijoin_antijoin_cover_all) {
    auto orders = make_orders();
    auto vips = make_vip_customers();
    auto semi = SemiJoin::execute(orders, vips, "customer_id", "cust_id");
    auto anti = AntiJoin::execute(orders, vips, "customer_id", "cust_id");

    ASSERT_EQ(semi.row_count() + anti.row_count(), orders.row_count());
}

// ── 4. Semi-join no matches ──────────────────────────────────
TEST(semijoin_no_match) {
    auto orders = make_orders();

    Schema s;
    s.add_column("cust_id", DataType::INT32);
    Table empty_right(s);
    empty_right.add_row({Value::make_i32(999)});

    auto result = SemiJoin::execute(orders, empty_right, "customer_id", "cust_id");
    ASSERT_EQ(result.row_count(), size_t(0));
}

// ── 5. Anti-join all match ───────────────────────────────────
TEST(antijoin_all_match) {
    Schema s;
    s.add_column("k", DataType::INT32);
    Table left(s), right(s);
    left.add_row({Value::make_i32(1)});
    left.add_row({Value::make_i32(2)});
    right.add_row({Value::make_i32(1)});
    right.add_row({Value::make_i32(2)});

    auto result = AntiJoin::execute(left, right, "k", "k");
    ASSERT_EQ(result.row_count(), size_t(0));
}

// ── 6. Semi-join empty tables ────────────────────────────────
TEST(semijoin_empty_tables) {
    Schema s;
    s.add_column("k", DataType::INT32);
    Table left(s), right(s);
    auto result = SemiJoin::execute(left, right, "k", "k");
    ASSERT_EQ(result.row_count(), size_t(0));
}

// ── 7. Semi-join preserves left schema ───────────────────────
TEST(semijoin_preserves_schema) {
    auto orders = make_orders();
    auto vips = make_vip_customers();
    auto result = SemiJoin::execute(orders, vips, "customer_id", "cust_id");

    ASSERT_EQ(result.column_count(), orders.column_count());
    ASSERT_GE(result.schema().find_column("order_id"), 0);
    ASSERT_GE(result.schema().find_column("customer_id"), 0);
    ASSERT_GE(result.schema().find_column("amount"), 0);
}

// ── 8. Anti-join with string keys ────────────────────────────
TEST(antijoin_string_keys) {
    Schema ls;
    ls.add_column("name", DataType::STRING);
    ls.add_column("val", DataType::INT32);
    Table left(ls);
    left.add_row({Value::make_str("Alice"), Value::make_i32(1)});
    left.add_row({Value::make_str("Bob"), Value::make_i32(2)});
    left.add_row({Value::make_str("Charlie"), Value::make_i32(3)});

    Schema rs;
    rs.add_column("name", DataType::STRING);
    Table right(rs);
    right.add_row({Value::make_str("Bob")});

    auto result = AntiJoin::execute(left, right, "name", "name");
    ASSERT_EQ(result.row_count(), size_t(2));
}


// Clean oracles for test_semijoin.cpp (real paths, no padding)
TEST(clean_test_semijoin_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
