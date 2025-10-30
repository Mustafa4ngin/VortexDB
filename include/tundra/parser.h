#pragma once
#include "tundra/tokenizer.h"
#include "tundra/types.h"
#include <memory>
#include <string>
#include <vector>
#include <stdexcept>

namespace tundra {

struct SelectItem {
    std::string column;   // "*" for all
    std::string alias;
    std::string agg_func; // "COUNT", "SUM", etc. or empty
};

struct WhereClause {
    std::string column;
    std::string op; // "=", "!=", "<", ">", "<=", ">=", "BETWEEN", "IN",
                    // "IS NULL", "IS NOT NULL", "LIKE"
    Value value;
    Value value2;  // for BETWEEN

    // compound
    std::string logic_op; // "AND", "OR"
    std::unique_ptr<WhereClause> left;
    std::unique_ptr<WhereClause> right;
    bool is_compound = false;

    WhereClause() : value(Value::make_i32(0)), value2(Value::make_i32(0)) {}
};

struct OrderByItem {
    std::string column;
    bool ascending = true;
};

struct SelectStmt {
    bool distinct = false;
    std::vector<SelectItem> columns; // column name or * or expr
    std::string from_table;
    std::unique_ptr<WhereClause> where;
    std::vector<std::string> group_by;
    std::vector<OrderByItem> order_by;
    size_t limit = 0;
    size_t offset = 0;
    // Optional join
    std::string join_table;
    std::string join_type; // "INNER", "LEFT", etc.
    std::string join_left_col;
    std::string join_right_col;
};

class Parser {
public:
    SelectStmt parse(const std::string& sql) {
        Tokenizer tokenizer;
        tokens_ = tokenizer.tokenize(sql);
        pos_ = 0;
        return parse_select();
    }

private:
    std::vector<Token> tokens_;
    size_t pos_ = 0;

    // ── helpers ────────────────────────────────────────────────
    const Token& current() const { return tokens_[pos_]; }

    bool check(TokenType type) const { return current().type == type; }

    bool match(TokenType type) {
        if (check(type)) { pos_++; return true; }
        return false;
    }

    const Token& expect(TokenType type) {
        if (!check(type)) {
            throw std::runtime_error(
                "Expected " + token_type_name(type) +
                " but got '" + current().value + "' at line " +
                std::to_string(current().line) + ", col " +
                std::to_string(current().col));
        }
        return tokens_[pos_++];
    }

    static std::string token_type_name(TokenType t) {
        switch (t) {
            case TokenType::SELECT:      return "SELECT";
            case TokenType::FROM:        return "FROM";
            case TokenType::WHERE:       return "WHERE";
            case TokenType::AND:         return "AND";
            case TokenType::OR:          return "OR";
            case TokenType::ORDER:       return "ORDER";
            case TokenType::BY:          return "BY";
            case TokenType::ON:          return "ON";
            case TokenType::JOIN:        return "JOIN";
            case TokenType::IDENTIFIER:  return "identifier";
            case TokenType::NUMBER:      return "number";
            case TokenType::STRING_LIT:  return "string";
            case TokenType::FLOAT_LIT:   return "float";
            case TokenType::COMMA:       return ",";
            case TokenType::LPAREN:      return "(";
            case TokenType::RPAREN:      return ")";
            case TokenType::EQ:          return "=";
            case TokenType::NULL_TOKEN:  return "NULL";
            case TokenType::END_OF_INPUT:return "end of input";
            default:                     return "token";
        }
    }

    // ── SELECT statement ──────────────────────────────────────
    SelectStmt parse_select() {
        SelectStmt stmt;
        expect(TokenType::SELECT);

        // DISTINCT?
        if (match(TokenType::DISTINCT)) {
            stmt.distinct = true;
        }

        // Column list
        parse_select_list(stmt);

        // FROM table
        expect(TokenType::FROM);
        stmt.from_table = parse_table_name();

        // Optional JOIN
        parse_join(stmt);

        // Optional WHERE
        if (match(TokenType::WHERE)) {
            stmt.where = parse_where_expr();
        }

        // Optional GROUP BY
        if (match(TokenType::GROUP)) {
            expect(TokenType::BY);
            do {
                stmt.group_by.push_back(parse_column_ref());
            } while (match(TokenType::COMMA));
        }

        // Optional ORDER BY
        if (match(TokenType::ORDER)) {
            expect(TokenType::BY);
            do {
                OrderByItem item;
                item.column = parse_column_ref();
                if (match(TokenType::DESC)) {
                    item.ascending = false;
                } else {
                    match(TokenType::ASC); // optional
                }
                stmt.order_by.push_back(item);
            } while (match(TokenType::COMMA));
        }

        // Optional LIMIT
        if (match(TokenType::LIMIT)) {
            stmt.limit = std::stoull(expect(TokenType::NUMBER).value);
        }

        // Optional OFFSET
        if (match(TokenType::OFFSET)) {
            stmt.offset = std::stoull(expect(TokenType::NUMBER).value);
        }

        // Optional trailing semicolon
        match(TokenType::SEMICOLON);

        return stmt;
    }

    // ── select list (columns / aggregates / *) ────────────────
    void parse_select_list(SelectStmt& stmt) {
        do {
            SelectItem item;

            if (is_aggregate_function(current().type)) {
                item.agg_func = current().value;
                pos_++;
                expect(TokenType::LPAREN);
                if (check(TokenType::STAR)) {
                    item.column = "*";
                    pos_++;
                } else {
                    item.column = parse_column_ref();
                }
                expect(TokenType::RPAREN);
            } else if (check(TokenType::STAR)) {
                item.column = "*";
                pos_++;
            } else {
                item.column = parse_column_ref();
            }

            // Optional alias  (AS alias)
            if (match(TokenType::AS)) {
                item.alias = expect(TokenType::IDENTIFIER).value;
            }

            stmt.columns.push_back(std::move(item));
        } while (match(TokenType::COMMA));
    }

    // ── table / column references (accept STRING_LIT as quoted id) ─
    std::string parse_table_name() {
        if (check(TokenType::STRING_LIT)) {
            return tokens_[pos_++].value;
        }
        return expect(TokenType::IDENTIFIER).value;
    }

    std::string parse_column_ref() {
        std::string name;
        if (check(TokenType::STRING_LIT)) {
            name = tokens_[pos_++].value;
        } else {
            name = expect(TokenType::IDENTIFIER).value;
        }
        // table.column notation
        if (match(TokenType::DOT)) {
            if (check(TokenType::STRING_LIT)) {
                name += "." + tokens_[pos_++].value;
            } else {
                name += "." + expect(TokenType::IDENTIFIER).value;
            }
        }
        return name;
    }

    // ── JOIN ──────────────────────────────────────────────────
    void parse_join(SelectStmt& stmt) {
        std::string join_type;

        // Look-ahead: INNER/LEFT/RIGHT followed by JOIN
        if ((check(TokenType::INNER) || check(TokenType::LEFT) ||
             check(TokenType::RIGHT)) &&
            pos_ + 1 < tokens_.size() &&
            tokens_[pos_ + 1].type == TokenType::JOIN) {
            if (check(TokenType::INNER))     join_type = "INNER";
            else if (check(TokenType::LEFT)) join_type = "LEFT";
            else                             join_type = "RIGHT";
            pos_++; // consume INNER/LEFT/RIGHT
        }

        if (match(TokenType::JOIN)) {
            if (join_type.empty()) join_type = "INNER"; // bare JOIN = INNER
            stmt.join_type = join_type;
            stmt.join_table = parse_table_name();
            expect(TokenType::ON);
            stmt.join_left_col = parse_column_ref();
            expect(TokenType::EQ);
            stmt.join_right_col = parse_column_ref();
        }
    }

    // ── WHERE expression (AND/OR precedence) ──────────────────
    std::unique_ptr<WhereClause> parse_where_expr() {
        return parse_or_expr();
    }

    std::unique_ptr<WhereClause> parse_or_expr() {
        auto left = parse_and_expr();
        while (check(TokenType::OR)) {
            pos_++;
            auto right = parse_and_expr();
            auto compound = std::make_unique<WhereClause>();
            compound->is_compound = true;
            compound->logic_op = "OR";
            compound->left = std::move(left);
            compound->right = std::move(right);
            left = std::move(compound);
        }
        return left;
    }

    std::unique_ptr<WhereClause> parse_and_expr() {
        auto left = parse_where_primary();
        while (check(TokenType::AND)) {
            pos_++;
            auto right = parse_where_primary();
            auto compound = std::make_unique<WhereClause>();
            compound->is_compound = true;
            compound->logic_op = "AND";
            compound->left = std::move(left);
            compound->right = std::move(right);
            left = std::move(compound);
        }
        return left;
    }

    std::unique_ptr<WhereClause> parse_where_primary() {
        // Parenthesized sub-expression
        if (match(TokenType::LPAREN)) {
            auto expr = parse_where_expr();
            expect(TokenType::RPAREN);
            return expr;
        }

        auto clause = std::make_unique<WhereClause>();
        clause->column = parse_column_ref();

        // ── special operators ──
        if (check(TokenType::IS)) {
            pos_++;
            if (match(TokenType::NOT)) {
                expect(TokenType::NULL_TOKEN);
                clause->op = "IS NOT NULL";
            } else {
                expect(TokenType::NULL_TOKEN);
                clause->op = "IS NULL";
            }
        } else if (check(TokenType::BETWEEN)) {
            pos_++;
            clause->op = "BETWEEN";
            clause->value = parse_value();
            expect(TokenType::AND);
            clause->value2 = parse_value();
        } else if (check(TokenType::IN)) {
            pos_++;
            clause->op = "IN";
            expect(TokenType::LPAREN);
            clause->value = parse_value();
            expect(TokenType::RPAREN);
        } else if (check(TokenType::LIKE)) {
            pos_++;
            clause->op = "LIKE";
            clause->value = parse_value();
        } else {
            // Comparison operators
            if      (match(TokenType::EQ)) clause->op = "=";
            else if (match(TokenType::NE)) clause->op = "!=";
            else if (match(TokenType::LT)) clause->op = "<";
            else if (match(TokenType::GT)) clause->op = ">";
            else if (match(TokenType::LE)) clause->op = "<=";
            else if (match(TokenType::GE)) clause->op = ">=";
            else {
                throw std::runtime_error(
                    "Expected comparison operator but got '" +
                    current().value + "' at line " +
                    std::to_string(current().line) + ", col " +
                    std::to_string(current().col));
            }
            clause->value = parse_value();
        }

        return clause;
    }

    // ── value literal ─────────────────────────────────────────
    Value parse_value() {
        // Handle optional leading minus for negative numbers
        bool negative = false;
        if (check(TokenType::MINUS)) {
            negative = true;
            pos_++;
        }

        if (check(TokenType::NUMBER)) {
            int64_t n = std::stoll(current().value);
            if (negative) n = -n;
            pos_++;
            return Value::make_i64(n);
        }
        if (check(TokenType::FLOAT_LIT)) {
            double d = std::stod(current().value);
            if (negative) d = -d;
            pos_++;
            return Value::make_f64(d);
        }
        if (negative) {
            throw std::runtime_error(
                "Expected number after '-' at line " +
                std::to_string(current().line) + ", col " +
                std::to_string(current().col));
        }

        if (check(TokenType::STRING_LIT)) {
            std::string s = current().value;
            pos_++;
            return Value::make_str(s);
        }
        if (check(TokenType::NULL_TOKEN)) {
            pos_++;
            return Value::null(DataType::INT32);
        }
        throw std::runtime_error(
            "Expected value but got '" + current().value +
            "' at line " + std::to_string(current().line) +
            ", col " + std::to_string(current().col));
    }

    bool is_aggregate_function(TokenType t) const {
        return t == TokenType::COUNT || t == TokenType::SUM ||
               t == TokenType::AVG   || t == TokenType::MIN ||
               t == TokenType::MAX;
    }
};

} // namespace tundra
