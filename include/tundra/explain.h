#pragma once
#include "tundra/query.h"
#include "tundra/expression.h"
#include "tundra/aggregator.h"
#include <string>
#include <sstream>

namespace tundra {

class ExplainPrinter {
public:
    // Print a PlanNode tree as a readable execution plan
    static std::string explain(const PlanNode& plan) {
        std::string result;
        explain_node(plan, 0, result);
        // Remove trailing newline if present
        if (!result.empty() && result.back() == '\n') {
            result.pop_back();
        }
        return result;
    }

    // Print with estimated costs
    static std::string explain_verbose(const PlanNode& plan, size_t estimated_rows = 0) {
        std::string result;
        explain_node_verbose(plan, 0, result, estimated_rows);
        if (!result.empty() && result.back() == '\n') {
            result.pop_back();
        }
        return result;
    }

private:
    static void explain_node(const PlanNode& node, int depth, std::string& out) {
        for (int i = 0; i < depth; ++i) out += "  ";
        out += node_to_string(node);
        out += '\n';

        if (node.left) explain_node(*node.left, depth + 1, out);
        if (node.right) explain_node(*node.right, depth + 1, out);
    }

    static void explain_node_verbose(const PlanNode& node, int depth,
                                     std::string& out, size_t estimated_rows) {
        for (int i = 0; i < depth; ++i) out += "  ";
        out += node_to_string(node);
        if (estimated_rows > 0) {
            out += " [est. rows=" + std::to_string(estimated_rows) + "]";
        }
        out += '\n';

        if (node.left) explain_node_verbose(*node.left, depth + 1, out, estimated_rows);
        if (node.right) explain_node_verbose(*node.right, depth + 1, out, estimated_rows);
    }

    static std::string node_to_string(const PlanNode& node) {
        switch (node.type) {
            case PlanNodeType::SCAN:
                return "SCAN";

            case PlanNodeType::FILTER:
                return "FILTER (predicate=" + format_expr(node.predicate.get()) + ")";

            case PlanNodeType::PROJECT:
                return "PROJECT (columns=[" + join_strings(node.columns) + "])";

            case PlanNodeType::AGGREGATE: {
                std::string s = "AGGREGATE (group_by=[" + join_strings(node.group_by) + "]";
                if (!node.aggregates.empty()) {
                    s += ", aggregates=[";
                    for (size_t i = 0; i < node.aggregates.size(); ++i) {
                        if (i > 0) s += ", ";
                        s += agg_func_name(node.aggregates[i].func);
                        s += "(";
                        s += node.aggregates[i].column;
                        s += ")";
                    }
                    s += "]";
                }
                s += ")";
                return s;
            }

            case PlanNodeType::SORT:
                return "SORT (column=" + node.sort_column +
                       ", asc=" + (node.ascending ? "true" : "false") + ")";

            case PlanNodeType::LIMIT:
                return "LIMIT (count=" + std::to_string(node.limit_count) +
                       ", offset=" + std::to_string(node.limit_offset) + ")";

            case PlanNodeType::HASH_JOIN:
                return "HASH_JOIN (left=" + node.join_left_col +
                       ", right=" + node.join_right_col + ")";

            case PlanNodeType::MERGE_JOIN:
                return "MERGE_JOIN (left=" + node.join_left_col +
                       ", right=" + node.join_right_col + ")";
        }
        return "UNKNOWN";
    }

    static std::string format_expr(const Expression* expr) {
        if (!expr) return "...";
        switch (expr->type) {
            case ExprType::LITERAL: {
                std::ostringstream oss;
                const auto& v = expr->literal;
                if (v.is_null) return "NULL";
                switch (v.type) {
                    case DataType::INT32:   oss << v.i32; break;
                    case DataType::INT64:   oss << v.i64; break;
                    case DataType::FLOAT64: oss << v.f64; break;
                    case DataType::STRING:  oss << "'" << v.str << "'"; break;
                    case DataType::BOOL:    oss << (v.b ? "true" : "false"); break;
                }
                return oss.str();
            }
            case ExprType::COLUMN_REF:
                return expr->column_name;
            case ExprType::ADD:
                return format_expr(expr->left.get()) + " + " + format_expr(expr->right.get());
            case ExprType::SUB:
                return format_expr(expr->left.get()) + " - " + format_expr(expr->right.get());
            case ExprType::MUL:
                return format_expr(expr->left.get()) + " * " + format_expr(expr->right.get());
            case ExprType::DIV:
                return format_expr(expr->left.get()) + " / " + format_expr(expr->right.get());
            case ExprType::MOD:
                return format_expr(expr->left.get()) + " % " + format_expr(expr->right.get());
            case ExprType::EQ:
                return format_expr(expr->left.get()) + " = " + format_expr(expr->right.get());
            case ExprType::NE:
                return format_expr(expr->left.get()) + " != " + format_expr(expr->right.get());
            case ExprType::LT:
                return format_expr(expr->left.get()) + " < " + format_expr(expr->right.get());
            case ExprType::GT:
                return format_expr(expr->left.get()) + " > " + format_expr(expr->right.get());
            case ExprType::LE:
                return format_expr(expr->left.get()) + " <= " + format_expr(expr->right.get());
            case ExprType::GE:
                return format_expr(expr->left.get()) + " >= " + format_expr(expr->right.get());
            case ExprType::AND:
                return format_expr(expr->left.get()) + " AND " + format_expr(expr->right.get());
            case ExprType::OR:
                return format_expr(expr->left.get()) + " OR " + format_expr(expr->right.get());
            case ExprType::NOT:
                return "NOT " + format_expr(expr->left.get());
            case ExprType::NEGATE:
                return "-" + format_expr(expr->left.get());
            case ExprType::IS_NULL:
                return format_expr(expr->left.get()) + " IS NULL";
            case ExprType::IS_NOT_NULL:
                return format_expr(expr->left.get()) + " IS NOT NULL";
        }
        return "?";
    }

    static std::string join_strings(const std::vector<std::string>& v) {
        std::string result;
        for (size_t i = 0; i < v.size(); ++i) {
            if (i > 0) result += ", ";
            result += v[i];
        }
        return result;
    }

    static std::string agg_func_name(AggFunc f) {
        switch (f) {
            case AggFunc::COUNT: return "COUNT";
            case AggFunc::SUM:   return "SUM";
            case AggFunc::AVG:   return "AVG";
            case AggFunc::MIN:   return "MIN";
            case AggFunc::MAX:   return "MAX";
        }
        return "?";
    }
};

} // namespace tundra
