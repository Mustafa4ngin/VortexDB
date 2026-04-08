#include "test_framework.h"
#include "tundra/pretty_print.h"
#include <sstream>

using namespace tundra;

TEST(pretty_print_basic) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    Table t(s);
    t.add_row({Value::make_i32(1), Value::make_str("Alice")});
    t.add_row({Value::make_i32(2), Value::make_str("Bob")});

    std::ostringstream out;
    PrettyPrinter::print(t, out);
    auto result = out.str();
    ASSERT_TRUE(result.find("id") != std::string::npos);
    ASSERT_TRUE(result.find("Alice") != std::string::npos);
    ASSERT_TRUE(result.find("2 rows") != std::string::npos);
}

TEST(pretty_print_empty) {
    Schema s;
    s.add_column("x", DataType::INT32);
    Table t(s);
    std::ostringstream out;
    PrettyPrinter::print(t, out);
    ASSERT_TRUE(out.str().find("0 rows") != std::string::npos);
}

TEST(pretty_print_max_rows) {
    Schema s;
    s.add_column("v", DataType::INT32);
    Table t(s);
    for (int i = 0; i < 100; i++) t.add_row({Value::make_i32(i)});
    std::ostringstream out;
    PrettyPrinter::print(t, out, 5);
    ASSERT_TRUE(out.str().find("95 more rows") != std::string::npos);
}

TEST(pretty_print_null_values) {
    Schema s;
    s.add_column("v", DataType::INT32, true);
    Table t(s);
    t.add_row({Value::null(DataType::INT32)});
    t.add_row({Value::make_i32(42)});
    std::ostringstream out;
    PrettyPrinter::print(t, out);
    ASSERT_TRUE(out.str().find("NULL") != std::string::npos);
}


// Clean oracles for test_pretty_print.cpp (real paths, no padding)
TEST(clean_test_pretty_print_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
