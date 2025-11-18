#pragma once
#include "tundra/table.h"
#include "tundra/join.h"  // for value_to_key
#include <unordered_set>
#include <unordered_map>
#include <stdexcept>

namespace tundra {

class SetOps {
public:
    /// UNION ALL: concatenate two tables with the same schema (no dedup).
    static Table union_all(const Table& t1, const Table& t2) {
        validate_schemas(t1, t2);
        Table result(t1.schema());

        // Copy all rows from t1
        for (size_t r = 0; r < t1.row_count(); ++r) {
            for (size_t c = 0; c < t1.column_count(); ++c)
                result.column(c).push_from(t1.column(c), r);
        }
        // Copy all rows from t2
        for (size_t r = 0; r < t2.row_count(); ++r) {
            for (size_t c = 0; c < t2.column_count(); ++c)
                result.column(c).push_from(t2.column(c), r);
        }
        return result;
    }

    /// UNION DISTINCT: concatenate + deduplicate.
    static Table union_distinct(const Table& t1, const Table& t2) {
        validate_schemas(t1, t2);
        Table result(t1.schema());
        std::unordered_set<std::string> seen;

        auto add_if_new = [&](const Table& tbl) {
            for (size_t r = 0; r < tbl.row_count(); ++r) {
                std::string key = row_key(tbl, r);
                if (seen.insert(key).second) {
                    for (size_t c = 0; c < tbl.column_count(); ++c)
                        result.column(c).push_from(tbl.column(c), r);
                }
            }
        };

        add_if_new(t1);
        add_if_new(t2);
        return result;
    }

    /// INTERSECT: rows that appear in both tables.
    static Table intersect(const Table& t1, const Table& t2) {
        validate_schemas(t1, t2);
        Table result(t1.schema());

        // Build hash set of t2 rows (with multiplicity count)
        std::unordered_map<std::string, size_t> right_set;
        for (size_t r = 0; r < t2.row_count(); ++r) {
            right_set[row_key(t2, r)]++;
        }

        // Emit t1 rows that exist in t2 (consume one match per row)
        for (size_t r = 0; r < t1.row_count(); ++r) {
            std::string key = row_key(t1, r);
            auto it = right_set.find(key);
            if (it != right_set.end() && it->second > 0) {
                it->second--;
                for (size_t c = 0; c < t1.column_count(); ++c)
                    result.column(c).push_from(t1.column(c), r);
            }
        }
        return result;
    }

    /// EXCEPT: rows in t1 that are NOT in t2 (set difference).
    static Table except_op(const Table& t1, const Table& t2) {
        validate_schemas(t1, t2);
        Table result(t1.schema());

        // Build hash set of t2 rows with multiplicity
        std::unordered_map<std::string, size_t> right_set;
        for (size_t r = 0; r < t2.row_count(); ++r) {
            right_set[row_key(t2, r)]++;
        }

        for (size_t r = 0; r < t1.row_count(); ++r) {
            std::string key = row_key(t1, r);
            auto it = right_set.find(key);
            if (it != right_set.end() && it->second > 0) {
                it->second--;  // consumed
            } else {
                for (size_t c = 0; c < t1.column_count(); ++c)
                    result.column(c).push_from(t1.column(c), r);
            }
        }
        return result;
    }

private:
    /// Build a composite key for an entire row.
    static std::string row_key(const Table& tbl, size_t row) {
        std::string key;
        key.reserve(64);
        for (size_t c = 0; c < tbl.column_count(); ++c) {
            if (c > 0) key += '|';
            key += value_to_key(tbl.get_value(row, c));
        }
        return key;
    }

    /// Validate that two tables have compatible schemas (same column count + types).
    static void validate_schemas(const Table& t1, const Table& t2) {
        if (t1.column_count() != t2.column_count())
            throw std::runtime_error("SetOps: tables have different column counts");
        for (size_t c = 0; c < t1.column_count(); ++c) {
            if (t1.schema().column(c).type != t2.schema().column(c).type)
                throw std::runtime_error("SetOps: column type mismatch at index " +
                                         std::to_string(c));
        }
    }
};

} // namespace tundra
