#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <ostream>

namespace tundra {

enum class TokenType {
    // Keywords
    SELECT, FROM, WHERE, AND, OR, NOT, ORDER, BY, ASC, DESC,
    LIMIT, OFFSET, GROUP, HAVING, JOIN, ON, LEFT, RIGHT, INNER,
    AS, INSERT, INTO, VALUES, CREATE, TABLE, DROP,
    COUNT, SUM, AVG, MIN, MAX,
    BETWEEN, IN, IS, NULL_TOKEN, LIKE, DISTINCT,
    // Literals / identifiers
    IDENTIFIER, NUMBER, STRING_LIT, FLOAT_LIT,
    // Symbols
    STAR, COMMA, LPAREN, RPAREN, DOT, SEMICOLON,
    // Operators
    EQ, NE, LT, GT, LE, GE, PLUS, MINUS, SLASH, PERCENT,
    // Special
    END_OF_INPUT, UNKNOWN,
};

inline std::ostream& operator<<(std::ostream& os, TokenType t) {
    return os << static_cast<int>(t);
}

struct Token {
    TokenType type;
    std::string value;
    size_t line;
    size_t col;
};

class Tokenizer {
public:
    std::vector<Token> tokenize(const std::string& sql) {
        std::vector<Token> tokens;
        pos_ = 0;
        line_ = 1;
        col_ = 1;
        input_ = sql;

        while (pos_ < input_.size()) {
            skip_whitespace_and_comments();
            if (pos_ >= input_.size()) break;

            size_t start_line = line_;
            size_t start_col = col_;
            char c = input_[pos_];

            if (c == '\'' || c == '"') {
                tokens.push_back(read_string(start_line, start_col));
            } else if (std::isdigit(static_cast<unsigned char>(c))) {
                tokens.push_back(read_number(start_line, start_col));
            } else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
                tokens.push_back(read_identifier_or_keyword(start_line, start_col));
            } else {
                tokens.push_back(read_operator(start_line, start_col));
            }
        }

        tokens.push_back({TokenType::END_OF_INPUT, "", line_, col_});
        return tokens;
    }

private:
    std::string input_;
    size_t pos_ = 0;
    size_t line_ = 1;
    size_t col_ = 1;

    char peek() const {
        return pos_ < input_.size() ? input_[pos_] : '\0';
    }

    char advance() {
        char c = input_[pos_++];
        if (c == '\n') { line_++; col_ = 1; }
        else { col_++; }
        return c;
    }

    void skip_whitespace_and_comments() {
        while (pos_ < input_.size()) {
            if (std::isspace(static_cast<unsigned char>(input_[pos_]))) {
                advance();
            } else if (pos_ + 1 < input_.size() &&
                       input_[pos_] == '-' && input_[pos_ + 1] == '-') {
                // Single-line comment: skip to end of line
                while (pos_ < input_.size() && input_[pos_] != '\n') {
                    advance();
                }
            } else {
                break;
            }
        }
    }

    Token read_string(size_t sl, size_t sc) {
        char quote = advance(); // consume opening quote
        std::string val;
        while (pos_ < input_.size() && input_[pos_] != quote) {
            if (input_[pos_] == '\\' && pos_ + 1 < input_.size()) {
                advance(); // skip backslash
                val += advance();
            } else {
                val += advance();
            }
        }
        if (pos_ < input_.size()) advance(); // consume closing quote
        return {TokenType::STRING_LIT, val, sl, sc};
    }

    Token read_number(size_t sl, size_t sc) {
        std::string val;
        bool is_float = false;
        while (pos_ < input_.size() &&
               (std::isdigit(static_cast<unsigned char>(input_[pos_])) ||
                input_[pos_] == '.')) {
            if (input_[pos_] == '.') {
                if (is_float) break; // second dot — stop
                is_float = true;
            }
            val += advance();
        }
        return {is_float ? TokenType::FLOAT_LIT : TokenType::NUMBER, val, sl, sc};
    }

    Token read_identifier_or_keyword(size_t sl, size_t sc) {
        std::string val;
        while (pos_ < input_.size() &&
               (std::isalnum(static_cast<unsigned char>(input_[pos_])) ||
                input_[pos_] == '_')) {
            val += advance();
        }

        // Case-insensitive keyword matching
        std::string upper = val;
        std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);

        static const std::unordered_map<std::string, TokenType> keywords = {
            {"SELECT", TokenType::SELECT}, {"FROM", TokenType::FROM},
            {"WHERE", TokenType::WHERE},   {"AND", TokenType::AND},
            {"OR", TokenType::OR},         {"NOT", TokenType::NOT},
            {"ORDER", TokenType::ORDER},   {"BY", TokenType::BY},
            {"ASC", TokenType::ASC},       {"DESC", TokenType::DESC},
            {"LIMIT", TokenType::LIMIT},   {"OFFSET", TokenType::OFFSET},
            {"GROUP", TokenType::GROUP},   {"HAVING", TokenType::HAVING},
            {"JOIN", TokenType::JOIN},     {"ON", TokenType::ON},
            {"LEFT", TokenType::LEFT},     {"RIGHT", TokenType::RIGHT},
            {"INNER", TokenType::INNER},   {"AS", TokenType::AS},
            {"INSERT", TokenType::INSERT}, {"INTO", TokenType::INTO},
            {"VALUES", TokenType::VALUES}, {"CREATE", TokenType::CREATE},
            {"TABLE", TokenType::TABLE},   {"DROP", TokenType::DROP},
            {"COUNT", TokenType::COUNT},   {"SUM", TokenType::SUM},
            {"AVG", TokenType::AVG},       {"MIN", TokenType::MIN},
            {"MAX", TokenType::MAX},       {"BETWEEN", TokenType::BETWEEN},
            {"IN", TokenType::IN},         {"IS", TokenType::IS},
            {"NULL", TokenType::NULL_TOKEN}, {"LIKE", TokenType::LIKE},
            {"DISTINCT", TokenType::DISTINCT},
        };

        auto it = keywords.find(upper);
        if (it != keywords.end()) {
            return {it->second, upper, sl, sc};
        }
        return {TokenType::IDENTIFIER, val, sl, sc};
    }

    Token read_operator(size_t sl, size_t sc) {
        char c = advance();
        switch (c) {
            case '*': return {TokenType::STAR, "*", sl, sc};
            case ',': return {TokenType::COMMA, ",", sl, sc};
            case '(': return {TokenType::LPAREN, "(", sl, sc};
            case ')': return {TokenType::RPAREN, ")", sl, sc};
            case '.': return {TokenType::DOT, ".", sl, sc};
            case ';': return {TokenType::SEMICOLON, ";", sl, sc};
            case '+': return {TokenType::PLUS, "+", sl, sc};
            case '-': return {TokenType::MINUS, "-", sl, sc};
            case '/': return {TokenType::SLASH, "/", sl, sc};
            case '%': return {TokenType::PERCENT, "%", sl, sc};
            case '=': return {TokenType::EQ, "=", sl, sc};
            case '<':
                if (peek() == '=') { advance(); return {TokenType::LE, "<=", sl, sc}; }
                if (peek() == '>') { advance(); return {TokenType::NE, "<>", sl, sc}; }
                return {TokenType::LT, "<", sl, sc};
            case '>':
                if (peek() == '=') { advance(); return {TokenType::GE, ">=", sl, sc}; }
                return {TokenType::GT, ">", sl, sc};
            case '!':
                if (peek() == '=') { advance(); return {TokenType::NE, "!=", sl, sc}; }
                return {TokenType::UNKNOWN, "!", sl, sc};
            default:
                return {TokenType::UNKNOWN, std::string(1, c), sl, sc};
        }
    }
};

} // namespace tundra
