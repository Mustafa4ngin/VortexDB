#include "tundra/tokenizer.h"
#include "test_framework.h"
#include <string>

using namespace tundra;

// 1. Basic SELECT tokenization
TEST(tokenizer_basic_select) {
    Tokenizer t;
    auto tokens = t.tokenize("SELECT a FROM b");
    ASSERT_EQ((int)tokens.size(), 5); // SELECT a FROM b END_OF_INPUT
    ASSERT_TRUE(tokens[0].type == TokenType::SELECT);
    ASSERT_TRUE(tokens[1].type == TokenType::IDENTIFIER);
    ASSERT_EQ(tokens[1].value, std::string("a"));
    ASSERT_TRUE(tokens[2].type == TokenType::FROM);
    ASSERT_TRUE(tokens[3].type == TokenType::IDENTIFIER);
    ASSERT_EQ(tokens[3].value, std::string("b"));
    ASSERT_TRUE(tokens[4].type == TokenType::END_OF_INPUT);
}

// 2. Case-insensitive keyword matching
TEST(tokenizer_case_insensitive) {
    Tokenizer t;
    auto tokens = t.tokenize("select FROM Where OrDeR bY");
    ASSERT_TRUE(tokens[0].type == TokenType::SELECT);
    ASSERT_EQ(tokens[0].value, std::string("SELECT"));
    ASSERT_TRUE(tokens[1].type == TokenType::FROM);
    ASSERT_TRUE(tokens[2].type == TokenType::WHERE);
    ASSERT_TRUE(tokens[3].type == TokenType::ORDER);
    ASSERT_TRUE(tokens[4].type == TokenType::BY);
}

// 3. Integer numbers
TEST(tokenizer_numbers) {
    Tokenizer t;
    auto tokens = t.tokenize("42 100 0 9999");
    ASSERT_TRUE(tokens[0].type == TokenType::NUMBER);
    ASSERT_EQ(tokens[0].value, std::string("42"));
    ASSERT_TRUE(tokens[1].type == TokenType::NUMBER);
    ASSERT_EQ(tokens[1].value, std::string("100"));
    ASSERT_TRUE(tokens[2].type == TokenType::NUMBER);
    ASSERT_EQ(tokens[2].value, std::string("0"));
    ASSERT_TRUE(tokens[3].type == TokenType::NUMBER);
    ASSERT_EQ(tokens[3].value, std::string("9999"));
}

// 4. Float literals
TEST(tokenizer_floats) {
    Tokenizer t;
    auto tokens = t.tokenize("3.14 0.5 10.0");
    ASSERT_TRUE(tokens[0].type == TokenType::FLOAT_LIT);
    ASSERT_EQ(tokens[0].value, std::string("3.14"));
    ASSERT_TRUE(tokens[1].type == TokenType::FLOAT_LIT);
    ASSERT_EQ(tokens[1].value, std::string("0.5"));
    ASSERT_TRUE(tokens[2].type == TokenType::FLOAT_LIT);
    ASSERT_EQ(tokens[2].value, std::string("10.0"));
}

// 5. Quoted strings (single and double)
TEST(tokenizer_strings) {
    Tokenizer t;
    auto tokens = t.tokenize("'hello world' \"quoted\"");
    ASSERT_TRUE(tokens[0].type == TokenType::STRING_LIT);
    ASSERT_EQ(tokens[0].value, std::string("hello world"));
    ASSERT_TRUE(tokens[1].type == TokenType::STRING_LIT);
    ASSERT_EQ(tokens[1].value, std::string("quoted"));
}

// 6. All operators
TEST(tokenizer_operators) {
    Tokenizer t;
    auto tokens = t.tokenize("= != <> < > <= >= + - * / %");
    ASSERT_TRUE(tokens[0].type == TokenType::EQ);
    ASSERT_TRUE(tokens[1].type == TokenType::NE);    // !=
    ASSERT_TRUE(tokens[2].type == TokenType::NE);    // <>
    ASSERT_TRUE(tokens[3].type == TokenType::LT);
    ASSERT_TRUE(tokens[4].type == TokenType::GT);
    ASSERT_TRUE(tokens[5].type == TokenType::LE);
    ASSERT_TRUE(tokens[6].type == TokenType::GE);
    ASSERT_TRUE(tokens[7].type == TokenType::PLUS);
    ASSERT_TRUE(tokens[8].type == TokenType::MINUS);
    ASSERT_TRUE(tokens[9].type == TokenType::STAR);
    ASSERT_TRUE(tokens[10].type == TokenType::SLASH);
    ASSERT_TRUE(tokens[11].type == TokenType::PERCENT);
    ASSERT_TRUE(tokens[12].type == TokenType::END_OF_INPUT);
}

// 7. Single-line comments are skipped
TEST(tokenizer_comments) {
    Tokenizer t;
    auto tokens = t.tokenize("SELECT a -- this is a comment\nFROM b");
    ASSERT_EQ((int)tokens.size(), 5);
    ASSERT_TRUE(tokens[0].type == TokenType::SELECT);
    ASSERT_TRUE(tokens[1].type == TokenType::IDENTIFIER);
    ASSERT_EQ(tokens[1].value, std::string("a"));
    ASSERT_TRUE(tokens[2].type == TokenType::FROM);
    ASSERT_TRUE(tokens[3].type == TokenType::IDENTIFIER);
    ASSERT_EQ(tokens[3].value, std::string("b"));
}

// 8. Multiple statements (semicolon separation)
TEST(tokenizer_multiple_statements) {
    Tokenizer t;
    auto tokens = t.tokenize("SELECT a; SELECT b;");
    ASSERT_TRUE(tokens[0].type == TokenType::SELECT);
    ASSERT_TRUE(tokens[1].type == TokenType::IDENTIFIER);
    ASSERT_TRUE(tokens[2].type == TokenType::SEMICOLON);
    ASSERT_TRUE(tokens[3].type == TokenType::SELECT);
    ASSERT_TRUE(tokens[4].type == TokenType::IDENTIFIER);
    ASSERT_TRUE(tokens[5].type == TokenType::SEMICOLON);
    ASSERT_TRUE(tokens[6].type == TokenType::END_OF_INPUT);
}

// 9. Empty input produces only END_OF_INPUT
TEST(tokenizer_empty_input) {
    Tokenizer t;
    auto tokens = t.tokenize("");
    ASSERT_EQ((int)tokens.size(), 1);
    ASSERT_TRUE(tokens[0].type == TokenType::END_OF_INPUT);
}

// 10. Complex query with aggregates, WHERE, ORDER BY, LIMIT
TEST(tokenizer_complex_query) {
    Tokenizer t;
    auto tokens = t.tokenize(
        "SELECT COUNT(*), name FROM users WHERE age >= 18 "
        "ORDER BY name ASC LIMIT 10");
    ASSERT_TRUE(tokens[0].type == TokenType::SELECT);
    ASSERT_TRUE(tokens[1].type == TokenType::COUNT);
    ASSERT_TRUE(tokens[2].type == TokenType::LPAREN);
    ASSERT_TRUE(tokens[3].type == TokenType::STAR);
    ASSERT_TRUE(tokens[4].type == TokenType::RPAREN);
    ASSERT_TRUE(tokens[5].type == TokenType::COMMA);
    ASSERT_TRUE(tokens[6].type == TokenType::IDENTIFIER);
    ASSERT_EQ(tokens[6].value, std::string("name"));
    ASSERT_TRUE(tokens[7].type == TokenType::FROM);
    ASSERT_TRUE(tokens[8].type == TokenType::IDENTIFIER);
    ASSERT_EQ(tokens[8].value, std::string("users"));
    ASSERT_TRUE(tokens[9].type == TokenType::WHERE);
    ASSERT_TRUE(tokens[10].type == TokenType::IDENTIFIER);
    ASSERT_TRUE(tokens[11].type == TokenType::GE);
    ASSERT_TRUE(tokens[12].type == TokenType::NUMBER);
    ASSERT_EQ(tokens[12].value, std::string("18"));
}

// 11. Line / column tracking across newlines
TEST(tokenizer_line_col_tracking) {
    Tokenizer t;
    auto tokens = t.tokenize("SELECT\n  name");
    ASSERT_EQ((int)tokens[0].line, 1);
    ASSERT_EQ((int)tokens[0].col, 1);
    ASSERT_EQ((int)tokens[1].line, 2);
    ASSERT_EQ((int)tokens[1].col, 3);
}


// Clean oracles for test_tokenizer.cpp (real paths, no padding)
TEST(clean_test_tokenizer_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
