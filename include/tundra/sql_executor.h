#pragma once
#include "tundra/parser.h"
#include "tundra/table.h"
#include "tundra/expression.h"
#include "tundra/operators.h"
#include "tundra/aggregator.h"
#include "tundra/join.h"
#include <unordered_map>
#include <algorithm>
#include <stdexcept>
#include <string>

namespace tundra {

class SqlExecutor {
    std::unordered_map<std::string, Table> tables_;

    // ── helpers ─────────────────────────────────────────────────

    // Strip "table." prefix from qualified column reference
    static std::string strip_prefix(const std::string& col) {
        auto dot = col.find('.');
        if (dot != std::string::npos) return col.substr(dot + 1);
        return col;
    }

    // Coerce parser-produced value to the column's actual type so that
    // Value::operator== / operator< work correctly (they require matching types).
    static Value coerce_value(const Value& v, DataType target) {
        if (v.type == target) return v;
        switch (target) {
            case DataType::INT32:   return Value::make_i32(static_cast<int32_t>(v.to_int64()));
            case DataType::INT64:   return Value::make_i64(v.to_int64());
            case DataType::FLOAT64: return Value::make_f64(v.to_double());
            default: return v; // STRING / BOOL — no coercion
        }
    }

    // Convert a WhereClause AST node into an Expression tree.
    // Recursively handles AND / OR compounds and simple comparisons.
    std::unique_ptr<Expression> where_to_expr(const WhereClause& w,
                                               const Schema& schema) const {
        if (w.is_compound) {
            ExprType logic = (w.logic_op == "AND") ? ExprType::AND : ExprType::OR;
            return Expression::binary(logic,
                where_to_expr(*w.left, schema),
                where_to_expr(*w.right, schema));
        }

        std::string col_name = strip_prefix(w.column);
        int col_idx = schema.find_column(col_name);
        DataType col_type = (col_idx >= 0)
            ? schema.column(static_cast<size_t>(col_idx)).type
            : w.value.type;

        // IS NULL / IS NOT NULL — unary, no value operand
        if (w.op == "IS NULL")
            return Expression::unary(ExprType::IS_NULL, Expression::col(col_name));
        if (w.op == "IS NOT NULL")
            return Expression::unary(ExprType::IS_NOT_NULL, Expression::col(col_name));

        Value coerced = coerce_value(w.value, col_type);

        // BETWEEN → AND(GE, LE)
        if (w.op == "BETWEEN") {
            Value coerced2 = coerce_value(w.value2, col_type);
            return Expression::binary(ExprType::AND,
                Expression::binary(ExprType::GE,
                    Expression::col(col_name), Expression::lit(coerced)),
                Expression::binary(ExprType::LE,
                    Expression::col(col_name), Expression::lit(coerced2)));
        }

        // Standard comparison operators
        ExprType op;
        if      (w.op == "=")  op = ExprType::EQ;
        else if (w.op == "!=") op = ExprType::NE;
        else if (w.op == "<")  op = ExprType::LT;
        else if (w.op == ">")  op = ExprType::GT;
        else if (w.op == "<=") op = ExprType::LE;
        else if (w.op == ">=") op = ExprType::GE;
        else throw std::runtime_error("Unsupported WHERE operator: " + w.op);

        return Expression::binary(op,
            Expression::col(col_name), Expression::lit(coerced));
    }

    // Map aggregate function name string → AggFunc enum
    static AggFunc parse_agg_func(const std::string& name) {
        if (name == "COUNT") return AggFunc::COUNT;
        if (name == "SUM")   return AggFunc::SUM;
        if (name == "AVG")   return AggFunc::AVG;
        if (name == "MIN")   return AggFunc::MIN;
        if (name == "MAX")   return AggFunc::MAX;
        throw std::runtime_error("Unknown aggregate function: " + name);
    }

public:
    void register_table(const std::string& name, const Table& table) {
        tables_[name] = table;
    }

    void register_table(const std::string& name, Table&& table) {
        tables_[name] = std::move(table);
    }

    void drop_table(const std::string& name) {
        tables_.erase(name);
    }

    bool has_table(const std::string& name) const {
        return tables_.count(name) > 0;
    }

    const Table& get_table(const std::string& name) const {
        auto it = tables_.find(name);
        if (it == tables_.end())
            throw std::runtime_error("Table not found: " + name);
        return it->second;
    }

    // ── main entry point ────────────────────────────────────────
    Table execute(const std::string& sql) {
        Parser parser;
        SelectStmt stmt = parser.parse(sql);

        // 1. SCAN — look up base table
        auto base_it = tables_.find(stmt.from_table);
        if (base_it == tables_.end())
            throw std::runtime_error("Table not found: " + stmt.from_table);
        Table current = base_it->second;

        // 2. JOIN
        if (!stmt.join_table.empty()) {
            auto join_it = tables_.find(stmt.join_table);
            if (join_it == tables_.end())
                throw std::runtime_error("Join table not found: " + stmt.join_table);
            std::string lcol = strip_prefix(stmt.join_left_col);
            std::string rcol = strip_prefix(stmt.join_right_col);
            current = HashJoin::execute(current, join_it->second, lcol, rcol);
        }

        // 3. FILTER (WHERE)
        if (stmt.where) {
            auto expr = where_to_expr(*stmt.where, current.schema());
            current = FilterOp::execute(current, *expr);
        }

        // 4. AGGREGATION (GROUP BY / aggregate functions)
        bool has_agg = false;
        for (const auto& item : stmt.columns) {
            if (!item.agg_func.empty()) { has_agg = true; break; }
        }

        if (has_agg || !stmt.group_by.empty()) {
            std::vector<AggSpec> agg_specs;
            for (const auto& item : stmt.columns) {
                if (item.agg_func.empty()) continue;
                AggFunc func = parse_agg_func(item.agg_func);
                std::string col = item.column;
                // COUNT(*) — pick a concrete column for the Aggregator
                if (col == "*") {
                    col = !stmt.group_by.empty()
                        ? stmt.group_by[0]
                        : current.schema().column(0).name;
                }
                std::string alias = item.alias;
                // Default alias for COUNT(*)
                if (alias.empty() && item.column == "*" && func == AggFunc::COUNT)
                    alias = "count";
                agg_specs.push_back({func, col, alias});
            }
            Aggregator agg(stmt.group_by, agg_specs);
            current = agg.execute(current);
        }

        // 5. SORT (ORDER BY) — first item only (no stable multi-column sort)
        if (!stmt.order_by.empty()) {
            std::string sort_col = strip_prefix(stmt.order_by[0].column);
            current = SortOp::execute(current, sort_col,
                                      stmt.order_by[0].ascending);
        }

        // 6. LIMIT / OFFSET
        if (stmt.limit > 0) {
            current = LimitOp::execute(current, stmt.limit, stmt.offset);
        }

        // 7. PROJECT (non-aggregate queries with explicit column list)
        if (!has_agg && stmt.group_by.empty()) {
            bool has_star = false;
            for (const auto& item : stmt.columns) {
                if (item.column == "*") { has_star = true; break; }
            }
            if (!has_star) {
                std::vector<std::string> proj_cols;
                for (const auto& item : stmt.columns) {
                    proj_cols.push_back(strip_prefix(item.column));
                }
                current = ProjectOp::execute(current, proj_cols);
            }
        }

        return current;
    }
};

} // namespace tundra
