#pragma once
#include "tundra/table.h"
#include "tundra/hash.h"
#include <unordered_map>

namespace tundra {

// Typed value-to-string key without ostringstream (avoids heap alloc per row)
inline std::string value_to_key(const Value& v) {
    if (v.is_null) return "N";
    switch (v.type) {
        case DataType::INT32:   return std::to_string(v.i32);
        case DataType::INT64:   return std::to_string(v.i64);
        case DataType::FLOAT64: return std::to_string(v.f64);
        case DataType::STRING:  return v.str;
        case DataType::BOOL:    return v.b ? "T" : "F";
    }
    return "";
}

// Build join output schema — shared by HashJoin and MergeJoin
inline Schema build_join_schema(const Schema& left, const Schema& right,
                                const std::string& left_col,
                                const std::string& right_col) {
    Schema s;
    for (size_t i = 0; i < left.column_count(); ++i)
        s.add_column(left.column(i).name, left.column(i).type);

    for (size_t i = 0; i < right.column_count(); ++i) {
        if (right.column(i).name == right_col) continue;
        std::string name = right.column(i).name;
        if (left.find_column(name) >= 0)
            name = "right_" + name;
        s.add_column(name, right.column(i).type);
    }
    return s;
}

class HashJoin {
public:
    static Table execute(const Table& left, const Table& right,
                         const std::string& left_col, const std::string& right_col) {
        Schema out_schema = build_join_schema(left.schema(), right.schema(),
                                              left_col, right_col);
        Table result(out_schema);

        int right_col_idx = right.schema().find_column(right_col);
        int left_col_idx = left.schema().find_column(left_col);
        if (right_col_idx < 0 || left_col_idx < 0) return result;

        // Build phase: hash right table using typed key (no ostringstream)
        std::unordered_multimap<std::string, size_t> hash_table;
        const auto& right_col_vec = right.column(static_cast<size_t>(right_col_idx));
        for (size_t r = 0; r < right.row_count(); ++r) {
            hash_table.emplace(value_to_key(right_col_vec.get_value(r)), r);
        }

        // Probe phase: scan left table
        const auto& left_col_vec = left.column(static_cast<size_t>(left_col_idx));
        for (size_t lr = 0; lr < left.row_count(); ++lr) {
            std::string key = value_to_key(left_col_vec.get_value(lr));
            auto range = hash_table.equal_range(key);

            for (auto it = range.first; it != range.second; ++it) {
                size_t rr = it->second;
                std::vector<Value> row;
                row.reserve(left.column_count() + right.column_count());
                for (size_t c = 0; c < left.column_count(); ++c)
                    row.push_back(left.get_value(lr, c));
                for (size_t c = 0; c < right.column_count(); ++c) {
                    if (static_cast<int>(c) == right_col_idx) continue;
                    row.push_back(right.get_value(rr, c));
                }
                result.add_row(row);
            }
        }
        return result;
    }
};

class MergeJoin {
public:
    static Table execute(const Table& left, const Table& right,
                         const std::string& left_col, const std::string& right_col) {
        // Build schema directly instead of running HashJoin on empty tables
        Schema out_schema = build_join_schema(left.schema(), right.schema(),
                                              left_col, right_col);

        // Sort both sides using bulk column copy instead of row-by-row
        Table sorted_left(left.schema());
        for (size_t c = 0; c < left.column_count(); ++c)
            sorted_left.column(c).copy_from(left.column(c));
        sorted_left.sort_by(left_col);

        Table sorted_right(right.schema());
        for (size_t c = 0; c < right.column_count(); ++c)
            sorted_right.column(c).copy_from(right.column(c));
        sorted_right.sort_by(right_col);

        Table result(out_schema);
        int lci = left.schema().find_column(left_col);
        int rci = right.schema().find_column(right_col);

        size_t li = 0, ri = 0;
        while (li < sorted_left.row_count() && ri < sorted_right.row_count()) {
            Value lv = sorted_left.get_value(li, static_cast<size_t>(lci));
            Value rv = sorted_right.get_value(ri, static_cast<size_t>(rci));

            if (lv < rv) { li++; continue; }
            if (rv < lv) { ri++; continue; }

            // Match found — collect all matching right rows
            size_t ri_start = ri;
            while (ri < sorted_right.row_count()) {
                Value rv2 = sorted_right.get_value(ri, static_cast<size_t>(rci));
                if (rv2 != lv) break;
                ri++;
            }

            // For each left row matching, pair with all matching right rows
            while (li < sorted_left.row_count()) {
                Value lv2 = sorted_left.get_value(li, static_cast<size_t>(lci));
                if (lv2 != lv) break;

                for (size_t rj = ri_start; rj < ri; ++rj) {
                    std::vector<Value> row;
                    for (size_t c = 0; c < sorted_left.column_count(); ++c)
                        row.push_back(sorted_left.get_value(li, c));
                    for (size_t c = 0; c < sorted_right.column_count(); ++c) {
                        if (static_cast<int>(c) == rci) continue;
                        row.push_back(sorted_right.get_value(rj, c));
                    }
                    result.add_row(row);
                }
                li++;
            }
        }
        return result;
    }
};

} // namespace tundra
