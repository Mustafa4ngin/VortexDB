#pragma once
#include "tundra/types.h"
#include "tundra/table.h"
#include <string>
#include <memory>
#include <functional>
#include <stdexcept>
#include <cmath>
#include <limits>

namespace tundra {

enum class ExprType {
    LITERAL,
    COLUMN_REF,
    ADD, SUB, MUL, DIV, MOD,
    EQ, NE, LT, GT, LE, GE,
    AND, OR, NOT,
    NEGATE,
    IS_NULL, IS_NOT_NULL,
};

class Expression {
public:
    ExprType type;
    Value literal;
    std::string column_name;
    std::unique_ptr<Expression> left;
    std::unique_ptr<Expression> right;

    static std::unique_ptr<Expression> lit(const Value& v) {
        auto e = std::make_unique<Expression>();
        e->type = ExprType::LITERAL;
        e->literal = v;
        return e;
    }

    static std::unique_ptr<Expression> col(const std::string& name) {
        auto e = std::make_unique<Expression>();
        e->type = ExprType::COLUMN_REF;
        e->column_name = name;
        return e;
    }

    static std::unique_ptr<Expression> binary(ExprType op,
        std::unique_ptr<Expression> l, std::unique_ptr<Expression> r) {
        auto e = std::make_unique<Expression>();
        e->type = op;
        e->left = std::move(l);
        e->right = std::move(r);
        return e;
    }

    static std::unique_ptr<Expression> unary(ExprType op,
        std::unique_ptr<Expression> operand) {
        auto e = std::make_unique<Expression>();
        e->type = op;
        e->left = std::move(operand);
        return e;
    }
};

class ExprEvaluator {
public:
    explicit ExprEvaluator(const Schema& schema) : schema_(schema) {
        // Pre-resolve column indices to avoid hash-map lookup per row
        resolve_cache_.reserve(16);
    }

    Value evaluate(const Expression& expr, const std::vector<Value>& row) const {
        switch (expr.type) {
            case ExprType::LITERAL: return expr.literal;
            case ExprType::COLUMN_REF: {
                // Cache column index to avoid repeated unordered_map lookup
                auto it = resolve_cache_.find(expr.column_name);
                int idx;
                if (it != resolve_cache_.end()) {
                    idx = it->second;
                } else {
                    idx = schema_.find_column(expr.column_name);
                    if (idx < 0) throw std::runtime_error("Column not found: " + expr.column_name);
                    resolve_cache_[expr.column_name] = idx;
                }
                return row[idx];
            }
            case ExprType::ADD: return arith(row, expr, [](double a, double b) { return a + b; });
            case ExprType::SUB: return arith(row, expr, [](double a, double b) { return a - b; });
            case ExprType::MUL: return arith(row, expr, [](double a, double b) { return a * b; });
            case ExprType::DIV: {
                auto lv = evaluate(*expr.left, row);
                auto rv = evaluate(*expr.right, row);
                if (lv.is_null || rv.is_null) return Value::null(DataType::FLOAT64);
                double b = rv.to_double();
                if (b == 0.0 || std::isnan(b) || std::isinf(b)) return Value::null(DataType::FLOAT64);
                return Value::make_f64(lv.to_double() / b);
            }
            case ExprType::MOD: {
                auto lv = evaluate(*expr.left, row);
                auto rv = evaluate(*expr.right, row);
                if (lv.is_null || rv.is_null) return Value::null(DataType::INT64);
                int64_t r = rv.to_int64();
                if (r == 0) return Value::null(DataType::INT64);
                return Value::make_i64(lv.to_int64() % r);
            }
            case ExprType::EQ: return cmp(row, expr, [](const Value& a, const Value& b) { return a == b; });
            case ExprType::NE: return cmp(row, expr, [](const Value& a, const Value& b) { return a != b; });
            case ExprType::LT: return cmp(row, expr, [](const Value& a, const Value& b) { return a < b; });
            case ExprType::GT: return cmp(row, expr, [](const Value& a, const Value& b) { return a > b; });
            case ExprType::LE: return cmp(row, expr, [](const Value& a, const Value& b) { return a <= b; });
            case ExprType::GE: return cmp(row, expr, [](const Value& a, const Value& b) { return a >= b; });
            case ExprType::AND: {
                auto lv = evaluate(*expr.left, row);
                auto rv = evaluate(*expr.right, row);
                return Value::make_bool(lv.b && rv.b);
            }
            case ExprType::OR: {
                auto lv = evaluate(*expr.left, row);
                auto rv = evaluate(*expr.right, row);
                return Value::make_bool(lv.b || rv.b);
            }
            case ExprType::NOT: {
                auto v = evaluate(*expr.left, row);
                return Value::make_bool(!v.b);
            }
            case ExprType::NEGATE: {
                auto v = evaluate(*expr.left, row);
                return Value::make_f64(-v.to_double());
            }
            case ExprType::IS_NULL: {
                auto v = evaluate(*expr.left, row);
                return Value::make_bool(v.is_null);
            }
            case ExprType::IS_NOT_NULL: {
                auto v = evaluate(*expr.left, row);
                return Value::make_bool(!v.is_null);
            }
        }
        return Value::null(DataType::BOOL);
    }

    bool evaluate_bool(const Expression& expr, const std::vector<Value>& row) const {
        return evaluate(expr, row).b;
    }

    // Index-based evaluation to avoid full row materialization (get_row vector<Value>)
    // Used by FilterOp and similar for columnar-friendly predicate eval.
    Value evaluate(const Expression& expr, const Table& input, size_t row) const {
        switch (expr.type) {
            case ExprType::LITERAL: return expr.literal;
            case ExprType::COLUMN_REF: {
                auto it = resolve_cache_.find(expr.column_name);
                int idx;
                if (it != resolve_cache_.end()) {
                    idx = it->second;
                } else {
                    idx = schema_.find_column(expr.column_name);
                    if (idx < 0) throw std::runtime_error("Column not found: " + expr.column_name);
                    resolve_cache_[expr.column_name] = idx;
                }
                return input.get_value(row, static_cast<size_t>(idx));
            }
            case ExprType::ADD: return arith_table(input, row, expr, [](double a, double b) { return a + b; });
            case ExprType::SUB: return arith_table(input, row, expr, [](double a, double b) { return a - b; });
            case ExprType::MUL: return arith_table(input, row, expr, [](double a, double b) { return a * b; });
            case ExprType::DIV: {
                auto lv = evaluate(*expr.left, input, row);
                auto rv = evaluate(*expr.right, input, row);
                if (lv.is_null || rv.is_null) return Value::null(DataType::FLOAT64);
                double b = rv.to_double();
                if (b == 0.0 || std::isnan(b) || std::isinf(b)) return Value::null(DataType::FLOAT64);
                return Value::make_f64(lv.to_double() / b);
            }
            case ExprType::MOD: {
                auto lv = evaluate(*expr.left, input, row);
                auto rv = evaluate(*expr.right, input, row);
                if (lv.is_null || rv.is_null) return Value::null(DataType::INT64);
                int64_t r = rv.to_int64();
                if (r == 0) return Value::null(DataType::INT64);
                return Value::make_i64(lv.to_int64() % r);
            }
            case ExprType::EQ: return cmp_table(input, row, expr, [](const Value& a, const Value& b) { return a == b; });
            case ExprType::NE: return cmp_table(input, row, expr, [](const Value& a, const Value& b) { return a != b; });
            case ExprType::LT: return cmp_table(input, row, expr, [](const Value& a, const Value& b) { return a < b; });
            case ExprType::GT: return cmp_table(input, row, expr, [](const Value& a, const Value& b) { return a > b; });
            case ExprType::LE: return cmp_table(input, row, expr, [](const Value& a, const Value& b) { return a <= b; });
            case ExprType::GE: return cmp_table(input, row, expr, [](const Value& a, const Value& b) { return a >= b; });
            case ExprType::AND: {
                auto lv = evaluate(*expr.left, input, row);
                auto rv = evaluate(*expr.right, input, row);
                return Value::make_bool(lv.b && rv.b);
            }
            case ExprType::OR: {
                auto lv = evaluate(*expr.left, input, row);
                auto rv = evaluate(*expr.right, input, row);
                return Value::make_bool(lv.b || rv.b);
            }
            case ExprType::NOT: {
                auto v = evaluate(*expr.left, input, row);
                return Value::make_bool(!v.b);
            }
            case ExprType::NEGATE: {
                auto v = evaluate(*expr.left, input, row);
                return Value::make_f64(-v.to_double());
            }
            case ExprType::IS_NULL: {
                auto v = evaluate(*expr.left, input, row);
                return Value::make_bool(v.is_null);
            }
            case ExprType::IS_NOT_NULL: {
                auto v = evaluate(*expr.left, input, row);
                return Value::make_bool(!v.is_null);
            }
        }
        return Value::null(DataType::BOOL);
    }

    bool evaluate_bool(const Expression& expr, const Table& input, size_t row) const {
        return evaluate(expr, input, row).b;
    }

private:
    Value arith(const std::vector<Value>& row, const Expression& expr,
                std::function<double(double, double)> op) const {
        auto lv = evaluate(*expr.left, row);
        auto rv = evaluate(*expr.right, row);
        if (lv.is_null || rv.is_null) return Value::null(DataType::FLOAT64);
        return Value::make_f64(op(lv.to_double(), rv.to_double()));
    }

    Value cmp(const std::vector<Value>& row, const Expression& expr,
              std::function<bool(const Value&, const Value&)> op) const {
        auto lv = evaluate(*expr.left, row);
        auto rv = evaluate(*expr.right, row);
        if (lv.is_null || rv.is_null) return Value::make_bool(false);
        return Value::make_bool(op(lv, rv));
    }

    // Helpers for table+row index based eval (avoids per-row vector<Value> allocation)
    Value arith_table(const Table& input, size_t row, const Expression& expr,
                      std::function<double(double, double)> op) const {
        auto lv = evaluate(*expr.left, input, row);
        auto rv = evaluate(*expr.right, input, row);
        if (lv.is_null || rv.is_null) return Value::null(DataType::FLOAT64);
        return Value::make_f64(op(lv.to_double(), rv.to_double()));
    }

    Value cmp_table(const Table& input, size_t row, const Expression& expr,
                    std::function<bool(const Value&, const Value&)> op) const {
        auto lv = evaluate(*expr.left, input, row);
        auto rv = evaluate(*expr.right, input, row);
        if (lv.is_null || rv.is_null) return Value::make_bool(false);
        return Value::make_bool(op(lv, rv));
    }

    Schema schema_;
    mutable std::unordered_map<std::string, int> resolve_cache_;
};

} // namespace tundra
