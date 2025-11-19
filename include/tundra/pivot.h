#pragma once
#include "tundra/table.h"
#include "tundra/join.h"  // for value_to_key
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <string>
#include <stdexcept>
#include <algorithm>

namespace tundra {

enum class PivotAgg { SUM, COUNT, AVG, MIN, MAX };

class Pivot {
public:
    /// Pivot: groups by group_col, creates new columns from distinct values
    /// of pivot_col, and aggregates value_col.
    ///
    /// Example: pivot(sales, "product", "region", "amount", SUM)
    ///   product | East | West | ...
    static Table execute(const Table& input,
                         const std::string& group_col,
                         const std::string& pivot_col,
                         const std::string& value_col,
                         PivotAgg agg_func) {
        int gci = input.schema().find_column(group_col);
        int pci = input.schema().find_column(pivot_col);
        int vci = input.schema().find_column(value_col);
        if (gci < 0 || pci < 0 || vci < 0)
            throw std::runtime_error("Pivot: column not found");

        size_t gc = static_cast<size_t>(gci);
        size_t pc = static_cast<size_t>(pci);
        size_t vc = static_cast<size_t>(vci);

        // Step 1: collect distinct pivot values (preserving discovery order)
        std::vector<std::string> pivot_vals;
        std::unordered_set<std::string> pivot_seen;
        for (size_t r = 0; r < input.row_count(); ++r) {
            std::string pv = value_to_key(input.get_value(r, pc));
            if (pivot_seen.insert(pv).second)
                pivot_vals.push_back(pv);
        }

        // Map pivot value -> column index offset
        std::unordered_map<std::string, size_t> pivot_idx;
        for (size_t i = 0; i < pivot_vals.size(); ++i)
            pivot_idx[pivot_vals[i]] = i;

        // Step 2: accumulate per (group, pivot) pair
        struct Cell { double sum = 0; int64_t count = 0; double min_v = 0; double max_v = 0; bool init = false; };
        // group_key -> vector of cells (one per pivot value)
        std::unordered_map<std::string, std::pair<Value, std::vector<Cell>>> groups;

        for (size_t r = 0; r < input.row_count(); ++r) {
            Value gv = input.get_value(r, gc);
            std::string gk = value_to_key(gv);
            std::string pk = value_to_key(input.get_value(r, pc));
            double val = input.get_value(r, vc).to_double();

            auto& entry = groups[gk];
            if (entry.second.empty()) {
                entry.first = gv;
                entry.second.resize(pivot_vals.size());
            }
            auto& cell = entry.second[pivot_idx[pk]];
            cell.sum += val;
            cell.count++;
            if (!cell.init) {
                cell.min_v = val;
                cell.max_v = val;
                cell.init = true;
            } else {
                if (val < cell.min_v) cell.min_v = val;
                if (val > cell.max_v) cell.max_v = val;
            }
        }

        // Step 3: build output schema
        DataType val_type = (agg_func == PivotAgg::COUNT) ? DataType::INT64 : DataType::FLOAT64;
        Schema out;
        out.add_column(group_col, input.schema().column(gc).type);
        for (const auto& pv : pivot_vals) {
            out.add_column(pv, val_type);
        }

        // Step 4: materialize rows
        Table result(out);
        for (auto& [gk, entry] : groups) {
            std::vector<Value> row;
            row.push_back(entry.first);
            for (size_t i = 0; i < pivot_vals.size(); ++i) {
                auto& cell = entry.second[i];
                switch (agg_func) {
                    case PivotAgg::SUM:
                        row.push_back(Value::make_f64(cell.sum));
                        break;
                    case PivotAgg::COUNT:
                        row.push_back(Value::make_i64(cell.count));
                        break;
                    case PivotAgg::AVG:
                        row.push_back(cell.count > 0
                            ? Value::make_f64(cell.sum / static_cast<double>(cell.count))
                            : Value::make_f64(0.0));
                        break;
                    case PivotAgg::MIN:
                        row.push_back(cell.init
                            ? Value::make_f64(cell.min_v) : Value::make_f64(0.0));
                        break;
                    case PivotAgg::MAX:
                        row.push_back(cell.init
                            ? Value::make_f64(cell.max_v) : Value::make_f64(0.0));
                        break;
                }
            }
            result.add_row(row);
        }
        return result;
    }
};

class Unpivot {
public:
    /// Unpivot (melt): convert columns to rows.
    ///
    /// id_cols: columns to keep as identifiers
    /// unpivot_cols: columns to melt into rows
    /// name_col: name of the new column containing the original column names
    /// value_col: name of the new column containing the values
    static Table execute(const Table& input,
                         const std::vector<std::string>& id_cols,
                         const std::vector<std::string>& unpivot_cols,
                         const std::string& name_col,
                         const std::string& value_col) {
        // Resolve id column indices
        std::vector<size_t> id_indices;
        for (const auto& name : id_cols) {
            int ci = input.schema().find_column(name);
            if (ci < 0) throw std::runtime_error("Unpivot: id column not found: " + name);
            id_indices.push_back(static_cast<size_t>(ci));
        }

        // Resolve unpivot column indices
        std::vector<size_t> up_indices;
        for (const auto& name : unpivot_cols) {
            int ci = input.schema().find_column(name);
            if (ci < 0) throw std::runtime_error("Unpivot: column not found: " + name);
            up_indices.push_back(static_cast<size_t>(ci));
        }

        // Determine value type from the first unpivot column
        DataType val_type = DataType::STRING;
        if (!up_indices.empty()) {
            val_type = input.schema().column(up_indices[0]).type;
        }

        // Build output schema
        Schema out;
        for (size_t ci : id_indices)
            out.add_column(input.schema().column(ci).name, input.schema().column(ci).type);
        out.add_column(name_col, DataType::STRING);
        out.add_column(value_col, val_type);

        Table result(out);

        // Generate rows: one per (input_row, unpivot_col)
        for (size_t r = 0; r < input.row_count(); ++r) {
            for (size_t u = 0; u < up_indices.size(); ++u) {
                std::vector<Value> row;
                for (size_t ci : id_indices)
                    row.push_back(input.get_value(r, ci));
                row.push_back(Value::make_str(unpivot_cols[u]));
                row.push_back(input.get_value(r, up_indices[u]));
                result.add_row(row);
            }
        }
        return result;
    }
};

} // namespace tundra
