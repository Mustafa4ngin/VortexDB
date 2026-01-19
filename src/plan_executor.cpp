#include "tundra/query.h"
#include "tundra/operators.h"
#include "tundra/aggregator.h"
#include "tundra/join.h"
#include "tundra/table.h"
#include "tundra/expression.h"

namespace tundra {

Table QueryExecutor::execute_node(const PlanNode& plan_node, const Table& input, const Table& right_input) {
    switch (plan_node.type) {
        case PlanNodeType::SCAN:
            return input;
        case PlanNodeType::FILTER: {
            Table child_result = execute_node(*plan_node.left, input, right_input);
            return FilterOp::execute(child_result, *plan_node.predicate);
        }
        case PlanNodeType::PROJECT: {
            Table child_result = execute_node(*plan_node.left, input, right_input);
            return ProjectOp::execute(child_result, plan_node.columns);
        }
        case PlanNodeType::AGGREGATE: {
            Table child_result = execute_node(*plan_node.left, input, right_input);
            Aggregator agg(plan_node.group_by, plan_node.aggregates);
            return agg.execute(child_result);
        }
        case PlanNodeType::SORT: {
            Table child_result = execute_node(*plan_node.left, input, right_input);
            return SortOp::execute(child_result, plan_node.sort_column, plan_node.ascending);
        }
        case PlanNodeType::LIMIT: {
            Table child_result = execute_node(*plan_node.left, input, right_input);
            return LimitOp::execute(child_result, plan_node.limit_count, plan_node.limit_offset);
        }
        case PlanNodeType::HASH_JOIN: {
            Table left_result = execute_node(*plan_node.left, input, right_input);
            Table right_result = execute_node(*plan_node.right, right_input, Table());
            return HashJoin::execute(left_result, right_result, plan_node.join_left_col, plan_node.join_right_col);
        }
        case PlanNodeType::MERGE_JOIN: {
            Table left_result = execute_node(*plan_node.left, input, right_input);
            Table right_result = execute_node(*plan_node.right, right_input, Table());
            return MergeJoin::execute(left_result, right_result, plan_node.join_left_col, plan_node.join_right_col);
        }
    }
    return input;
}

} // namespace tundra
