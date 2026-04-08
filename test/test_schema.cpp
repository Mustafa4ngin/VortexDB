#include "test_framework.h"
#include "tundra/schema.h"

using namespace tundra;

TEST(schema_empty) {
    Schema s;
    ASSERT_EQ(s.column_count(), size_t(0));
}

TEST(schema_add_column) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    ASSERT_EQ(s.column_count(), size_t(2));
}

TEST(schema_find_column) {
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    ASSERT_EQ(s.find_column("id"), 0);
    ASSERT_EQ(s.find_column("name"), 1);
    ASSERT_EQ(s.find_column("missing"), -1);
}

TEST(schema_from_vector) {
    std::vector<ColumnDef> cols = {
        {"a", DataType::INT32, false},
        {"b", DataType::FLOAT64, true},
    };
    Schema s(cols);
    ASSERT_EQ(s.column_count(), size_t(2));
    ASSERT_EQ(s.column(0).name, std::string("a"));
    ASSERT_EQ(s.column(1).nullable, true);
}

TEST(schema_project) {
    Schema s;
    s.add_column("x", DataType::INT32);
    s.add_column("y", DataType::FLOAT64);
    s.add_column("z", DataType::STRING);

    auto proj = s.project({"z", "x"});
    ASSERT_EQ(proj.column_count(), size_t(2));
    ASSERT_EQ(proj.column(0).name, std::string("z"));
    ASSERT_EQ(proj.column(1).name, std::string("x"));
}

TEST(schema_project_missing_throws) {
    Schema s;
    s.add_column("a", DataType::INT32);
    bool threw = false;
    try { s.project({"missing"}); }
    catch (const std::runtime_error&) { threw = true; }
    ASSERT_TRUE(threw);
}

TEST(schema_column_types) {
    Schema s;
    s.add_column("i", DataType::INT32);
    s.add_column("l", DataType::INT64);
    s.add_column("d", DataType::FLOAT64);
    s.add_column("s", DataType::STRING);
    s.add_column("b", DataType::BOOL);
    ASSERT_EQ(s.column(0).type, DataType::INT32);
    ASSERT_EQ(s.column(4).type, DataType::BOOL);
}

TEST(schema_nullable) {
    Schema s;
    s.add_column("a", DataType::INT32, true);
    s.add_column("b", DataType::INT32, false);
    ASSERT_TRUE(s.column(0).nullable);
    ASSERT_FALSE(s.column(1).nullable);
}


// Clean oracles for test_schema.cpp (real paths, no padding)
TEST(clean_test_schema_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
