#pragma once
#include "tundra/table.h"
#include <unordered_map>
#include <sstream>

namespace tundra {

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

        // Build phase: hash the smaller (right) table
        std::unordered_multimap<std::string, size_t> hash_table;
        for (size_t r = 0; r < right.row_count(); ++r) {
            Value v = right.get_value(r, static_cast<size_t>(right_col_idx));
            std::ostringstream oss;
            oss << v;
            hash_table.emplace(oss.str(), r);
        }

        // Probe phase: scan left table
        for (size_t lr = 0; lr < left.row_count(); ++lr) {
            Value lv = left.get_value(lr, static_cast<size_t>(left_col_idx));
            std::ostringstream oss;
            oss << lv;
            auto range = hash_table.equal_range(oss.str());

            for (auto it = range.first; it != range.second; ++it) {
                size_t rr = it->second;
                std::vector<Value> row;
                // Left columns
                for (size_t c = 0; c < left.column_count(); ++c)
                    row.push_back(left.get_value(lr, c));
                // Right columns (skip join column)
                for (size_t c = 0; c < right.column_count(); ++c) {
                    if (static_cast<int>(c) == right_col_idx) continue;
                    row.push_back(right.get_value(rr, c));
                }
                result.add_row(row);
            }
        }
        return result;
    }

private:
    static Schema build_join_schema(const Schema& left, const Schema& right,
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
};

class MergeJoin {
public:
    static Table execute(const Table& left, const Table& right,
                         const std::string& left_col, const std::string& right_col) {
        Schema out_schema = HashJoin::execute(
            Table(left.schema()), Table(right.schema()),
            left_col, right_col).schema();

        // Sort both sides
        Table sorted_left(left.schema());
        for (size_t r = 0; r < left.row_count(); ++r)
            sorted_left.add_row(left.get_row(r));
        sorted_left.sort_by(left_col);

        Table sorted_right(right.schema());
        for (size_t r = 0; r < right.row_count(); ++r)
            sorted_right.add_row(right.get_row(r));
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
