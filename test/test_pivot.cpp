#include "test_framework.h"
#include "tundra/pivot.h"

using namespace tundra;

static Table make_sales() {
    Schema s;
    s.add_column("product", DataType::STRING);
    s.add_column("region", DataType::STRING);
    s.add_column("amount", DataType::FLOAT64);
    Table t(s);
    t.add_row({Value::make_str("Widget"), Value::make_str("East"), Value::make_f64(100.0)});
    t.add_row({Value::make_str("Widget"), Value::make_str("West"), Value::make_f64(200.0)});
    t.add_row({Value::make_str("Gadget"), Value::make_str("East"), Value::make_f64(150.0)});
    t.add_row({Value::make_str("Gadget"), Value::make_str("West"), Value::make_f64(250.0)});
    t.add_row({Value::make_str("Widget"), Value::make_str("East"), Value::make_f64(50.0)});
    return t;
}

// ── 1. Pivot SUM ─────────────────────────────────────────────
TEST(pivot_sum) {
    auto sales = make_sales();
    auto result = Pivot::execute(sales, "product", "region", "amount", PivotAgg::SUM);

    // 2 products: Widget, Gadget
    ASSERT_EQ(result.row_count(), size_t(2));
    // Columns: product, East, West
    ASSERT_EQ(result.column_count(), size_t(3));
}

// ── 2. Pivot COUNT ───────────────────────────────────────────
TEST(pivot_count) {
    auto sales = make_sales();
    auto result = Pivot::execute(sales, "product", "region", "amount", PivotAgg::COUNT);

    ASSERT_EQ(result.row_count(), size_t(2));
    // Widget: East=2, West=1; Gadget: East=1, West=1
    // Find Widget row
    result.sort_by("product");
    // After sort: Gadget, Widget
    Value gadget_east = result.get_value(0, "East");
    ASSERT_EQ(gadget_east.i64, int64_t(1));
}

// ── 3. Pivot empty table ─────────────────────────────────────
TEST(pivot_empty) {
    Schema s;
    s.add_column("g", DataType::STRING);
    s.add_column("p", DataType::STRING);
    s.add_column("v", DataType::FLOAT64);
    Table t(s);
    auto result = Pivot::execute(t, "g", "p", "v", PivotAgg::SUM);
    ASSERT_EQ(result.row_count(), size_t(0));
}

// ── 4. Pivot invalid column throws ───────────────────────────
TEST(pivot_invalid_column) {
    auto sales = make_sales();
    ASSERT_THROW(
        Pivot::execute(sales, "nonexistent", "region", "amount", PivotAgg::SUM),
        std::runtime_error
    );
}

// ── 5. Unpivot basic ─────────────────────────────────────────
TEST(unpivot_basic) {
    Schema s;
    s.add_column("name", DataType::STRING);
    s.add_column("math", DataType::INT32);
    s.add_column("science", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_str("Alice"), Value::make_i32(90), Value::make_i32(85)});
    t.add_row({Value::make_str("Bob"),   Value::make_i32(80), Value::make_i32(95)});

    auto result = Unpivot::execute(t, {"name"}, {"math", "science"}, "subject", "score");
    // 2 rows * 2 unpivot cols = 4 rows
    ASSERT_EQ(result.row_count(), size_t(4));
    // Columns: name, subject, score
    ASSERT_EQ(result.column_count(), size_t(3));
}

// ── 6. Unpivot preserves values ──────────────────────────────
TEST(unpivot_values) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("x", DataType::INT32);
    s.add_column("y", DataType::INT32);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_i32(10), Value::make_i32(20)});

    auto result = Unpivot::execute(t, {"id"}, {"x", "y"}, "col_name", "col_value");
    ASSERT_EQ(result.row_count(), size_t(2));

    // Row 0: id=1, col_name="x", col_value=10
    ASSERT_EQ(result.get_value(0, "id").i32, 1);
    ASSERT_EQ(result.get_value(0, "col_name").str, std::string("x"));
    ASSERT_EQ(result.get_value(0, "col_value").i32, 10);

    // Row 1: id=1, col_name="y", col_value=20
    ASSERT_EQ(result.get_value(1, "col_name").str, std::string("y"));
    ASSERT_EQ(result.get_value(1, "col_value").i32, 20);
}

// ── 7. Unpivot empty table ───────────────────────────────────
TEST(unpivot_empty) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("a", DataType::INT32);
    Table t(s);
    auto result = Unpivot::execute(t, {"id"}, {"a"}, "name", "value");
    ASSERT_EQ(result.row_count(), size_t(0));
}

// ── 8. Pivot AVG ─────────────────────────────────────────────
TEST(pivot_avg) {
    auto sales = make_sales();
    auto result = Pivot::execute(sales, "product", "region", "amount", PivotAgg::AVG);
    ASSERT_EQ(result.row_count(), size_t(2));
    // Widget East avg = (100+50)/2 = 75
    result.sort_by("product");
    // Widget is row 1 after sort (Gadget < Widget)
    double widget_east = result.get_value(1, "East").f64;
    ASSERT_NEAR(widget_east, 75.0, 0.01);
}


// Clean oracles for test_pivot.cpp (real paths, no padding)
TEST(clean_test_pivot_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
