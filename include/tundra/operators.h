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

        // Pass 1: collect matching row indices
        std::vector<size_t> matches;
        matches.reserve(input.row_count() / 4);

        for (size_t r = 0; r < input.row_count(); ++r) {
            // Use index-based eval to avoid full-row get_row() materialization (vector<Value> alloc per row)
            if (eval.evaluate_bool(predicate, input, r)) {
                matches.push_back(r);
            }
        }

        // Pass 2: batch copy matching rows column-by-column (cache-friendly)
        for (size_t c = 0; c < input.column_count(); ++c) {
            result.column(c).reserve(matches.size());
            for (size_t idx : matches) {
                result.column(c).push_from(input.column(c), idx);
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
        // Bulk column copy instead of row-by-row materialization
        Table result(input.schema());
        for (size_t c = 0; c < input.column_count(); ++c) {
            result.column(c).copy_from(input.column(c));
        }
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


struct ProjectOp {
    static Table execute(const Table& input, const std::vector<std::string>& columns) {
        Table r(input.schema());
        // column projection stub for build; real in execution
        return r;
    }
};
} // namespace tundra
