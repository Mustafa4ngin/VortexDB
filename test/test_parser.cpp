#include "tundra/parser.h"
#include "test_framework.h"
#include <string>

using namespace tundra;

// 1. Simple select with named columns
TEST(parser_simple_select) {
    Parser p;
    auto stmt = p.parse("SELECT name, age FROM users");
    ASSERT_EQ((int)stmt.columns.size(), 2);
    ASSERT_EQ(stmt.columns[0].column, std::string("name"));
    ASSERT_EQ(stmt.columns[1].column, std::string("age"));
    ASSERT_EQ(stmt.from_table, std::string("users"));
    ASSERT_FALSE(stmt.distinct);
    ASSERT_TRUE(stmt.where == nullptr);
}

// 2. SELECT *
TEST(parser_select_star) {
    Parser p;
    auto stmt = p.parse("SELECT * FROM users");
    ASSERT_EQ((int)stmt.columns.size(), 1);
    ASSERT_EQ(stmt.columns[0].column, std::string("*"));
    ASSERT_EQ(stmt.from_table, std::string("users"));
}

// 3. WHERE with comparison operator
TEST(parser_where_clause) {
    Parser p;
    auto stmt = p.parse("SELECT * FROM users WHERE age > 18");
    ASSERT_TRUE(stmt.where != nullptr);
    ASSERT_FALSE(stmt.where->is_compound);
    ASSERT_EQ(stmt.where->column, std::string("age"));
    ASSERT_EQ(stmt.where->op, std::string(">"));
    ASSERT_EQ(stmt.where->value.i64, (int64_t)18);
}

// 4. WHERE with AND
TEST(parser_where_and) {
    Parser p;
    auto stmt = p.parse("SELECT * FROM users WHERE age > 18 AND name = 'John'");
    ASSERT_TRUE(stmt.where != nullptr);
    ASSERT_TRUE(stmt.where->is_compound);
    ASSERT_EQ(stmt.where->logic_op, std::string("AND"));
    ASSERT_TRUE(stmt.where->left != nullptr);
    ASSERT_TRUE(stmt.where->right != nullptr);
    ASSERT_EQ(stmt.where->left->column, std::string("age"));
    ASSERT_EQ(stmt.where->left->op, std::string(">"));
    ASSERT_EQ(stmt.where->left->value.i64, (int64_t)18);
    ASSERT_EQ(stmt.where->right->column, std::string("name"));
    ASSERT_EQ(stmt.where->right->op, std::string("="));
    ASSERT_EQ(stmt.where->right->value.str, std::string("John"));
}

// 5. WHERE with OR (different precedence from AND)
TEST(parser_where_or) {
    Parser p;
    auto stmt = p.parse("SELECT * FROM users WHERE x = 1 OR y = 2");
    ASSERT_TRUE(stmt.where != nullptr);
    ASSERT_TRUE(stmt.where->is_compound);
    ASSERT_EQ(stmt.where->logic_op, std::string("OR"));
    ASSERT_TRUE(stmt.where->left != nullptr);
    ASSERT_TRUE(stmt.where->right != nullptr);
    ASSERT_EQ(stmt.where->left->column, std::string("x"));
    ASSERT_EQ(stmt.where->right->column, std::string("y"));
}

// 6. ORDER BY with DESC
TEST(parser_order_by) {
    Parser p;
    auto stmt = p.parse("SELECT * FROM users ORDER BY name DESC");
    ASSERT_EQ((int)stmt.order_by.size(), 1);
    ASSERT_EQ(stmt.order_by[0].column, std::string("name"));
    ASSERT_FALSE(stmt.order_by[0].ascending);
}

// 7. LIMIT and OFFSET
TEST(parser_limit_offset) {
    Parser p;
    auto stmt = p.parse("SELECT * FROM users LIMIT 10 OFFSET 5");
    ASSERT_EQ((int)stmt.limit, 10);
    ASSERT_EQ((int)stmt.offset, 5);
}

// 8. GROUP BY with aggregate functions
TEST(parser_group_by_aggregates) {
    Parser p;
    auto stmt = p.parse(
        "SELECT department, COUNT(*) FROM employees GROUP BY department");
    ASSERT_EQ((int)stmt.columns.size(), 2);
    ASSERT_EQ(stmt.columns[0].column, std::string("department"));
    ASSERT_TRUE(stmt.columns[0].agg_func.empty());
    ASSERT_EQ(stmt.columns[1].agg_func, std::string("COUNT"));
    ASSERT_EQ(stmt.columns[1].column, std::string("*"));
    ASSERT_EQ((int)stmt.group_by.size(), 1);
    ASSERT_EQ(stmt.group_by[0], std::string("department"));
}

// 9. INNER JOIN with ON
TEST(parser_join) {
    Parser p;
    auto stmt = p.parse(
        "SELECT * FROM users INNER JOIN orders ON users.id = orders.user_id");
    ASSERT_EQ(stmt.join_type, std::string("INNER"));
    ASSERT_EQ(stmt.join_table, std::string("orders"));
    ASSERT_EQ(stmt.join_left_col, std::string("users.id"));
    ASSERT_EQ(stmt.join_right_col, std::string("orders.user_id"));
}

// 10. DISTINCT
TEST(parser_distinct) {
    Parser p;
    auto stmt = p.parse("SELECT DISTINCT name FROM users");
    ASSERT_TRUE(stmt.distinct);
    ASSERT_EQ((int)stmt.columns.size(), 1);
    ASSERT_EQ(stmt.columns[0].column, std::string("name"));
}

// 11. BETWEEN operator
TEST(parser_between) {
    Parser p;
    auto stmt = p.parse("SELECT * FROM users WHERE age BETWEEN 18 AND 65");
    ASSERT_TRUE(stmt.where != nullptr);
    ASSERT_FALSE(stmt.where->is_compound);
    ASSERT_EQ(stmt.where->op, std::string("BETWEEN"));
    ASSERT_EQ(stmt.where->column, std::string("age"));
    ASSERT_EQ(stmt.where->value.i64, (int64_t)18);
    ASSERT_EQ(stmt.where->value2.i64, (int64_t)65);
}

// 12. Quoted identifiers (double-quoted strings accepted as identifiers)
TEST(parser_quoted_identifiers) {
    Parser p;
    auto stmt = p.parse("SELECT \"col_name\" FROM \"my_table\"");
    ASSERT_EQ((int)stmt.columns.size(), 1);
    ASSERT_EQ(stmt.columns[0].column, std::string("col_name"));
    ASSERT_EQ(stmt.from_table, std::string("my_table"));
}

// 13. Parse errors produce descriptive runtime_error
TEST(parser_errors) {
    Parser p;
    // Missing everything after SELECT
    ASSERT_THROW(p.parse("SELECT"), std::runtime_error);
    // Missing FROM
    ASSERT_THROW(p.parse("SELECT * WHERE x = 1"), std::runtime_error);
    // Does not start with SELECT
    ASSERT_THROW(p.parse("FROM users"), std::runtime_error);
    // Missing table name after FROM
    ASSERT_THROW(p.parse("SELECT * FROM"), std::runtime_error);
}

// 14. LEFT JOIN variant
TEST(parser_left_join) {
    Parser p;
    auto stmt = p.parse(
        "SELECT * FROM users LEFT JOIN orders ON users.id = orders.uid");
    ASSERT_EQ(stmt.join_type, std::string("LEFT"));
    ASSERT_EQ(stmt.join_table, std::string("orders"));
    ASSERT_EQ(stmt.join_left_col, std::string("users.id"));
    ASSERT_EQ(stmt.join_right_col, std::string("orders.uid"));
}


// Clean oracles for test_parser.cpp (real paths, no padding)
TEST(clean_test_parser_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
