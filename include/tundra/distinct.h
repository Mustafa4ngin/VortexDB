#pragma once
#include "tundra/table.h"
#include "tundra/join.h"  // for value_to_key
#include <unordered_set>
#include <string>

namespace tundra {

/// DISTINCT operation: remove duplicate rows.
class Distinct {
public:
    /// Remove rows that are duplicates across ALL columns.
    static Table execute(const Table& input) {
        std::vector<std::string> all_cols;
        for (size_t c = 0; c < input.schema().column_count(); ++c)
            all_cols.push_back(input.schema().column(c).name);
        return execute(input, all_cols);
    }

    /// Remove rows that are duplicates based on specific columns.
    /// Keeps the first occurrence of each distinct combination.
    static Table execute(const Table& input,
                         const std::vector<std::string>& columns) {
        Table result(input.schema());
        if (input.row_count() == 0) return result;

        // Resolve column indices
        std::vector<size_t> col_indices;
        col_indices.reserve(columns.size());
        for (const auto& name : columns) {
            int ci = input.schema().find_column(name);
            if (ci < 0) continue;
            col_indices.push_back(static_cast<size_t>(ci));
        }

        std::unordered_set<std::string> seen;
        for (size_t r = 0; r < input.row_count(); ++r) {
            // Build composite key from specified columns
            std::string key;
            key.reserve(64);
            for (size_t ci : col_indices) {
                if (!key.empty()) key += '|';
                key += value_to_key(input.get_value(r, ci));
            }

            if (seen.insert(key).second) {
                // First occurrence — copy entire row
                for (size_t c = 0; c < input.column_count(); ++c)
                    result.column(c).push_from(input.column(c), r);
            }
        }
        return result;
    }
};

} // namespace tundra
