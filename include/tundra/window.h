#pragma once
#include "tundra/table.h"
#include <algorithm>
#include <numeric>
#include <stdexcept>

namespace tundra {

enum class WindowFunc {
    ROW_NUMBER, RANK, DENSE_RANK,
    LEAD, LAG,
    SUM, AVG, COUNT,
    MIN, MAX,
    FIRST_VALUE, LAST_VALUE
};

struct WindowSpec {
    std::vector<std::string> partition_by;
    std::string order_by;
    bool ascending = true;
};

class WindowExecutor {
public:
    /// Apply a window function to a table, returning a new table with the
    /// result appended as an extra column.
    static Table apply(const Table& input, WindowFunc func,
                       const WindowSpec& spec, const std::string& result_col,
                       const std::string& value_col = "",
                       int offset = 1,
                       Value default_val = Value::null(DataType::INT64)) {

        const size_t n = input.row_count();
        DataType result_type = result_type_for(func, input, value_col);

        // Empty table: return schema with the extra column, zero rows.
        if (n == 0) {
            Schema out_schema = input.schema();
            out_schema.add_column(result_col, result_type);
            return Table(out_schema);
        }

        // ------ resolve column indices ------
        std::vector<size_t> part_cols;
        for (const auto& name : spec.partition_by) {
            int ci = input.schema().find_column(name);
            if (ci < 0)
                throw std::runtime_error("Partition column not found: " + name);
            part_cols.push_back(static_cast<size_t>(ci));
        }

        int order_ci = -1;
        if (!spec.order_by.empty()) {
            order_ci = input.schema().find_column(spec.order_by);
            if (order_ci < 0)
                throw std::runtime_error("Order column not found: " + spec.order_by);
        }

        int val_ci = -1;
        if (!value_col.empty()) {
            val_ci = input.schema().find_column(value_col);
            if (val_ci < 0)
                throw std::runtime_error("Value column not found: " + value_col);
        }

        // ------ Step 1: sort by partition cols then order col ------
        std::vector<size_t> idx(n);
        std::iota(idx.begin(), idx.end(), 0);

        std::stable_sort(idx.begin(), idx.end(), [&](size_t a, size_t b) {
            for (size_t pc : part_cols) {
                Value va = input.get_value(a, pc);
                Value vb = input.get_value(b, pc);
                if (va < vb) return true;
                if (vb < va) return false;
            }
            if (order_ci >= 0) {
                Value va = input.get_value(a, static_cast<size_t>(order_ci));
                Value vb = input.get_value(b, static_cast<size_t>(order_ci));
                return spec.ascending ? (va < vb) : (vb < va);
            }
            return false;
        });

        // ------ Step 2: find partition boundaries ------
        std::vector<size_t> pstart = {0};
        for (size_t i = 1; i < n; ++i) {
            bool changed = false;
            for (size_t pc : part_cols) {
                if (!(input.get_value(idx[i - 1], pc) ==
                      input.get_value(idx[i], pc))) {
                    changed = true;
                    break;
                }
            }
            if (changed) pstart.push_back(i);
        }
        pstart.push_back(n); // sentinel

        // ------ Step 3: compute window values per partition ------
        std::vector<Value> wvals(n, Value::null(result_type));

        for (size_t p = 0; p + 1 < pstart.size(); ++p) {
            compute(func, input, idx,
                    pstart[p], pstart[p + 1],
                    order_ci, val_ci,
                    offset, default_val,
                    result_type, wvals);
        }

        // ------ Step 4: build result table ------
        Schema out_schema = input.schema();
        out_schema.add_column(result_col, result_type);
        Table result(out_schema);

        for (size_t i = 0; i < n; ++i) {
            auto row = input.get_row(idx[i]);
            row.push_back(wvals[i]);
            result.add_row(row);
        }
        return result;
    }

private:
    // Determine the DataType of the window-function result column.
    static DataType result_type_for(WindowFunc func, const Table& tbl,
                                    const std::string& vcol) {
        switch (func) {
            case WindowFunc::ROW_NUMBER:
            case WindowFunc::RANK:
            case WindowFunc::DENSE_RANK:
            case WindowFunc::COUNT:
                return DataType::INT64;
            case WindowFunc::AVG:
                return DataType::FLOAT64;
            case WindowFunc::SUM: {
                if (!vcol.empty()) {
                    int ci = tbl.schema().find_column(vcol);
                    if (ci >= 0 &&
                        tbl.schema().column(static_cast<size_t>(ci)).type ==
                            DataType::FLOAT64)
                        return DataType::FLOAT64;
                }
                return DataType::INT64;
            }
            default: { // LEAD, LAG, MIN, MAX, FIRST_VALUE, LAST_VALUE
                if (!vcol.empty()) {
                    int ci = tbl.schema().find_column(vcol);
                    if (ci >= 0)
                        return tbl.schema().column(static_cast<size_t>(ci)).type;
                }
                return DataType::INT64;
            }
        }
    }

    // Compute window values for one partition [lo, hi).
    static void compute(WindowFunc func, const Table& tbl,
                        const std::vector<size_t>& idx,
                        size_t lo, size_t hi,
                        int order_ci, int val_ci,
                        int offset, const Value& defval,
                        DataType rtype,
                        std::vector<Value>& out) {

        auto ord_eq = [&](size_t a, size_t b) -> bool {
            if (order_ci < 0) return true;
            return tbl.get_value(idx[a], static_cast<size_t>(order_ci)) ==
                   tbl.get_value(idx[b], static_cast<size_t>(order_ci));
        };

        auto val_at = [&](size_t i) -> Value {
            return tbl.get_value(idx[i], static_cast<size_t>(val_ci));
        };

        switch (func) {

        case WindowFunc::ROW_NUMBER:
            for (size_t i = lo; i < hi; ++i)
                out[i] = Value::make_i64(static_cast<int64_t>(i - lo + 1));
            break;

        case WindowFunc::RANK:
            for (size_t i = lo; i < hi; ++i) {
                if (i == lo) { out[i] = Value::make_i64(1); continue; }
                out[i] = ord_eq(i, i - 1)
                             ? out[i - 1]
                             : Value::make_i64(static_cast<int64_t>(i - lo + 1));
            }
            break;

        case WindowFunc::DENSE_RANK:
            for (size_t i = lo; i < hi; ++i) {
                if (i == lo) { out[i] = Value::make_i64(1); continue; }
                out[i] = ord_eq(i, i - 1)
                             ? out[i - 1]
                             : Value::make_i64(out[i - 1].i64 + 1);
            }
            break;

        case WindowFunc::LEAD:
            for (size_t i = lo; i < hi; ++i) {
                size_t tgt = i + static_cast<size_t>(offset);
                out[i] = (tgt < hi && val_ci >= 0) ? val_at(tgt) : defval;
            }
            break;

        case WindowFunc::LAG:
            for (size_t i = lo; i < hi; ++i) {
                out[i] = (static_cast<int64_t>(i - lo) >= offset && val_ci >= 0)
                             ? val_at(i - static_cast<size_t>(offset))
                             : defval;
            }
            break;

        case WindowFunc::SUM: {
            bool use_f64 = (rtype == DataType::FLOAT64);
            double fsum = 0;
            int64_t isum = 0;
            for (size_t i = lo; i < hi; ++i) {
                if (val_ci >= 0) {
                    Value v = val_at(i);
                    if (!v.is_null) {
                        if (use_f64) fsum += v.to_double();
                        else         isum += v.to_int64();
                    }
                }
                out[i] = use_f64 ? Value::make_f64(fsum)
                                 : Value::make_i64(isum);
            }
            break;
        }

        case WindowFunc::AVG: {
            double sum = 0;
            int64_t cnt = 0;
            for (size_t i = lo; i < hi; ++i) {
                if (val_ci >= 0) {
                    Value v = val_at(i);
                    if (!v.is_null) { sum += v.to_double(); cnt++; }
                }
                out[i] = cnt > 0 ? Value::make_f64(sum / static_cast<double>(cnt))
                                 : Value::make_f64(0);
            }
            break;
        }

        case WindowFunc::COUNT: {
            int64_t cnt = 0;
            for (size_t i = lo; i < hi; ++i) {
                if (val_ci >= 0) {
                    if (!val_at(i).is_null) cnt++;
                } else {
                    cnt++;
                }
                out[i] = Value::make_i64(cnt);
            }
            break;
        }

        case WindowFunc::MIN: {
            Value cur = Value::null(rtype);
            for (size_t i = lo; i < hi; ++i) {
                if (val_ci >= 0) {
                    Value v = val_at(i);
                    if (!v.is_null && (cur.is_null || v < cur)) cur = v;
                }
                out[i] = cur;
            }
            break;
        }

        case WindowFunc::MAX: {
            Value cur = Value::null(rtype);
            for (size_t i = lo; i < hi; ++i) {
                if (val_ci >= 0) {
                    Value v = val_at(i);
                    if (!v.is_null && (cur.is_null || cur < v)) cur = v;
                }
                out[i] = cur;
            }
            break;
        }

        case WindowFunc::FIRST_VALUE: {
            Value fv = Value::null(rtype);
            if (val_ci >= 0 && lo < hi) fv = val_at(lo);
            for (size_t i = lo; i < hi; ++i) out[i] = fv;
            break;
        }

        case WindowFunc::LAST_VALUE:
            for (size_t i = lo; i < hi; ++i) {
                out[i] = (val_ci >= 0) ? val_at(i) : Value::null(rtype);
            }
            break;

        } // switch
    }
};

} // namespace tundra
