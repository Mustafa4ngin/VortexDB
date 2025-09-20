#pragma once
#include "tundra/table.h"
#include "tundra/expression.h"
#include <algorithm>

namespace tundra {

class FilterOp {
public:
    static Table execute(const Table& input, const Expression& predicate) {
        Table result(input.schema());
        ExprEvaluator eval(input.schema());

        for (size_t r = 0; r < input.row_count(); ++r) {
            auto row = input.get_row(r);
            if (eval.evaluate_bool(predicate, row)) {
                result.add_row(row);
            }
        }
        return result;
    }
};

class ProjectOp {
public:
    static Table execute(const Table& input, const std::vector<std::string>& columns) {
        return input.project(columns);
    }
};

class SortOp {
public:
    static Table execute(const Table& input, const std::string& column,
                         bool ascending = true) {
        Table result(input.schema());
        for (size_t r = 0; r < input.row_count(); ++r)
            result.add_row(input.get_row(r));
        result.sort_by(column, ascending);
        return result;
    }
};

class LimitOp {
public:
    static Table execute(const Table& input, size_t limit, size_t offset = 0) {
        return input.slice(offset, limit);
    }
};

} // namespace tundra
