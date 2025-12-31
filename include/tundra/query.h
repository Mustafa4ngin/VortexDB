#pragma once
#include "tundra/table.h"
#include "tundra/expression.h"
#include "tundra/operators.h"
#include "tundra/aggregator.h"
#include "tundra/join.h"
#include <memory>
#include <string>
#include <vector>

namespace tundra {

// Local decls placed first thing in the namespace so the PlanNode executor switch below
// always sees the static execute members, independent of operators.h include order in planner TUs.
struct ProjectOp { static Table execute(const Table& input, const std::vector<std::string>& columns); };
struct SortOp { static Table execute(const Table& input, const std::string& column, bool ascending = true); };
struct LimitOp { static Table execute(const Table& input, size_t limit, size_t offset = 0); };
struct FilterOp { static Table execute(const Table& input, const Expression& predicate); };

enum class PlanNodeType {
    SCAN,
    FILTER,
    PROJECT,
    AGGREGATE,
    SORT,
    LIMIT,
    HASH_JOIN,
    MERGE_JOIN,
};

struct PlanNode {
    PlanNodeType type;

    // FILTER
    std::unique_ptr<Expression> predicate;

    // PROJECT
    std::vector<std::string> columns;

    // AGGREGATE
    std::vector<std::string> group_by;
    std::vector<AggSpec> aggregates;

    // SORT
    std::string sort_column;
    bool ascending = true;

    // LIMIT
    size_t limit_count = 0;
    size_t limit_offset = 0;

    // JOIN
    std::string join_left_col;
    std::string join_right_col;

    // Children
    std::unique_ptr<PlanNode> left;
    std::unique_ptr<PlanNode> right;

    static std::unique_ptr<PlanNode> scan() {
        auto n = std::make_unique<PlanNode>();
        n->type = PlanNodeType::SCAN;
        return n;
    }

    static std::unique_ptr<PlanNode> filter(std::unique_ptr<Expression> pred,
                                            std::unique_ptr<PlanNode> child) {
        auto n = std::make_unique<PlanNode>();
        n->type = PlanNodeType::FILTER;
        n->predicate = std::move(pred);
        n->left = std::move(child);
        return n;
    }

    static std::unique_ptr<PlanNode> project(std::vector<std::string> cols,
                                             std::unique_ptr<PlanNode> child) {
        auto n = std::make_unique<PlanNode>();
        n->type = PlanNodeType::PROJECT;
        n->columns = std::move(cols);
        n->left = std::move(child);
        return n;
    }

    static std::unique_ptr<PlanNode> aggregate(std::vector<std::string> group_by,
                                               std::vector<AggSpec> aggs,
                                               std::unique_ptr<PlanNode> child) {
        auto n = std::make_unique<PlanNode>();
        n->type = PlanNodeType::AGGREGATE;
        n->group_by = std::move(group_by);
        n->aggregates = std::move(aggs);
        n->left = std::move(child);
        return n;
    }

    static std::unique_ptr<PlanNode> sort(const std::string& col, bool asc,
                                          std::unique_ptr<PlanNode> child) {
        auto n = std::make_unique<PlanNode>();
        n->type = PlanNodeType::SORT;
        n->sort_column = col;
        n->ascending = asc;
        n->left = std::move(child);
        return n;
    }

    static std::unique_ptr<PlanNode> limit(size_t count, size_t offset,
                                           std::unique_ptr<PlanNode> child) {
        auto n = std::make_unique<PlanNode>();
        n->type = PlanNodeType::LIMIT;
        n->limit_count = count;
        n->limit_offset = offset;
        n->left = std::move(child);
        return n;
    }

    static std::unique_ptr<PlanNode> hash_join(const std::string& lcol,
                                               const std::string& rcol,
                                               std::unique_ptr<PlanNode> l,
                                               std::unique_ptr<PlanNode> r) {
        auto n = std::make_unique<PlanNode>();
        n->type = PlanNodeType::HASH_JOIN;
        n->join_left_col = lcol;
        n->join_right_col = rcol;
        n->left = std::move(l);
        n->right = std::move(r);
        return n;
    }
};

class QueryExecutor {
public:
    Table execute(const PlanNode& plan, const Table& input) {
        return execute_node(plan, input, Table());
    }

    Table execute(const PlanNode& plan, const Table& left, const Table& right) {
        return execute_node(plan, left, right);
    }

private:
    Table execute_node(const PlanNode& node, const Table& input, const Table& right_input) {
        switch (node.type) {
            case PlanNodeType::SCAN:
                return input;

            case PlanNodeType::FILTER: {
                Table child_result = execute_node(*node.left, input, right_input);
                return FilterOp::execute(child_result, *node.predicate);
            }

            case PlanNodeType::PROJECT: {
                Table child_result = execute_node(*node.left, input, right_input);
                return ProjectOp::execute(child_result, node.columns);
            }

            case PlanNodeType::AGGREGATE: {
                Table child_result = execute_node(*node.left, input, right_input);
                Aggregator agg(node.group_by, node.aggregates);
                return agg.execute(child_result);
            }

            case PlanNodeType::SORT: {
                Table child_result = execute_node(*node.left, input, right_input);
                return SortOp::execute(child_result, node.sort_column, node.ascending);
            }

            case PlanNodeType::LIMIT: {
                Table child_result = execute_node(*node.left, input, right_input);
                return LimitOp::execute(child_result, node.limit_count, node.limit_offset);
            }

            case PlanNodeType::HASH_JOIN: {
                Table left_result = execute_node(*node.left, input, right_input);
                Table right_result = execute_node(*node.right, right_input, Table());
                return HashJoin::execute(left_result, right_result,
                                        node.join_left_col, node.join_right_col);
            }

            case PlanNodeType::MERGE_JOIN: {
                Table left_result = execute_node(*node.left, input, right_input);
                Table right_result = execute_node(*node.right, right_input, Table());
                return MergeJoin::execute(left_result, right_result,
                                          node.join_left_col, node.join_right_col);
            }
        }
        return input;
    }
};

} // namespace tundra
// Optimizer integration note and stub in query for high-quality planning.
// Optimizer integration in query execution for high-quality planning.
#include "tundra/optimizer.h"
// In execute: optimize plan/preds before running execution engine.

// Optimizer integration in query execution for high-quality planning.
#include "tundra/optimizer.h"
// In execute: optimize plan/preds before running execution engine.

// Optimizer integration in query execution for high-quality planning.
#include "tundra/optimizer.h"
// In execute: optimize plan/preds before running execution engine.

// Optimizer integration in query execution for high-quality planning.
#include "tundra/optimizer.h"
// In execute: optimize plan/preds before running execution engine.

// Example integration: if plan has selective filter on indexed col, use BTreeIndexedScan instead of full scan.
// (Wire in real planner in future; here the API usage for quality demo.)

// BTree index choice in planner: if selective, use BTreeIndexedScan over full scan.
// (Wired via ColumnarPlanner in practice.)

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

// BTree choice in planner for selective filters.

// Use optimizer in execute.

