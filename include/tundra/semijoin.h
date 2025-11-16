#pragma once
#include "tundra/table.h"
#include "tundra/join.h"
#include <unordered_set>

namespace tundra {

/// Semi-join: returns left rows whose join key exists in right.
/// Equivalent to: SELECT left.* FROM left WHERE left.key IN (SELECT right.key FROM right)
class SemiJoin {
public:
    static Table execute(const Table& left, const Table& right,
                         const std::string& left_col, const std::string& right_col) {
        int lci = left.schema().find_column(left_col);
        int rci = right.schema().find_column(right_col);
        if (lci < 0 || rci < 0) return Table(left.schema());

        // Build hash set of right join keys
        std::unordered_set<std::string> right_keys;
        const auto& rcol = right.column(static_cast<size_t>(rci));
        for (size_t r = 0; r < right.row_count(); ++r) {
            right_keys.insert(value_to_key(rcol.get_value(r)));
        }

        // Probe left side — emit rows whose key is in right_keys
        Table result(left.schema());
        const auto& lcol = left.column(static_cast<size_t>(lci));
        for (size_t r = 0; r < left.row_count(); ++r) {
            if (right_keys.count(value_to_key(lcol.get_value(r)))) {
                for (size_t c = 0; c < left.column_count(); ++c)
                    result.column(c).push_from(left.column(c), r);
            }
        }
        return result;
    }
};

/// Anti-join: returns left rows whose join key does NOT exist in right.
/// Equivalent to: SELECT left.* FROM left WHERE left.key NOT IN (SELECT right.key FROM right)
class AntiJoin {
public:
    static Table execute(const Table& left, const Table& right,
                         const std::string& left_col, const std::string& right_col) {
        int lci = left.schema().find_column(left_col);
        int rci = right.schema().find_column(right_col);
        if (lci < 0 || rci < 0) return Table(left.schema());

        // Build hash set of right join keys
        std::unordered_set<std::string> right_keys;
        const auto& rcol = right.column(static_cast<size_t>(rci));
        for (size_t r = 0; r < right.row_count(); ++r) {
            right_keys.insert(value_to_key(rcol.get_value(r)));
        }

        // Probe left side — emit rows whose key is NOT in right_keys
        Table result(left.schema());
        const auto& lcol = left.column(static_cast<size_t>(lci));
        for (size_t r = 0; r < left.row_count(); ++r) {
            if (!right_keys.count(value_to_key(lcol.get_value(r)))) {
                for (size_t c = 0; c < left.column_count(); ++c)
                    result.column(c).push_from(left.column(c), r);
            }
        }
        return result;
    }
};

} // namespace tundra
