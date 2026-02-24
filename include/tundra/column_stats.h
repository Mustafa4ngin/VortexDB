#pragma once
#include "tundra/table.h"
#include "tundra/minmax_filter.h"
#include <cmath>
#include <unordered_set>
#include <vector>
#include <string>

namespace tundra {

/**
 * ColumnStats - production columnar statistics for CBO, index selection, and selectivity.
 * Supports numeric + string paths, HLL for distinct, equi-depth histogram for range selectivity.
 * Used by CostModel, Optimizer rules, IndexManager, and ParallelScan cost decisions.
 * All hot paths avoid per-row Value boxing via typed ColumnVector access.
 */
struct ColumnStats {
    size_t count = 0;
    size_t null_count = 0;
    size_t distinct_count = 0;
    double sum = 0.0;
    double mean = 0.0;
    double variance = 0.0;
    double stddev = 0.0;
    Value min_val;
    Value max_val;

    // Correlation / covariance with another column (for multi-col stats)
    double correlation = 0.0;

    static ColumnStats compute_numeric(const ColumnVector& col) {
        ColumnStats stats;
        stats.count = col.size();

        double sum = 0, sum_sq = 0;
        size_t valid = 0;
        std::unordered_set<int64_t> seen;
        const auto& nulls = col.null_flags();

        // Typed access: avoid Value materialization per element
        switch (col.type()) {
            case DataType::INT32: {
                const auto& data = col.i32_data();
                for (size_t i = 0; i < col.size(); ++i) {
                    if (nulls[i]) { stats.null_count++; continue; }
                    double d = static_cast<double>(data[i]);
                    sum += d; sum_sq += d * d;
                    seen.insert(static_cast<int64_t>(data[i]));
                    if (valid == 0 || data[i] < stats.min_val.i32) stats.min_val = Value::make_i32(data[i]);
                    if (valid == 0 || data[i] > stats.max_val.i32) stats.max_val = Value::make_i32(data[i]);
                    valid++;
                }
                break;
            }
            case DataType::INT64: {
                const auto& data = col.i64_data();
                for (size_t i = 0; i < col.size(); ++i) {
                    if (nulls[i]) { stats.null_count++; continue; }
                    double d = static_cast<double>(data[i]);
                    sum += d; sum_sq += d * d;
                    seen.insert(data[i]);
                    if (valid == 0 || data[i] < stats.min_val.i64) stats.min_val = Value::make_i64(data[i]);
                    if (valid == 0 || data[i] > stats.max_val.i64) stats.max_val = Value::make_i64(data[i]);
                    valid++;
                }
                break;
            }
            case DataType::FLOAT64: {
                const auto& data = col.f64_data();
                for (size_t i = 0; i < col.size(); ++i) {
                    if (nulls[i]) { stats.null_count++; continue; }
                    sum += data[i]; sum_sq += data[i] * data[i];
                    seen.insert(static_cast<int64_t>(data[i]));
                    if (valid == 0 || data[i] < stats.min_val.f64) stats.min_val = Value::make_f64(data[i]);
                    if (valid == 0 || data[i] > stats.max_val.f64) stats.max_val = Value::make_f64(data[i]);
                    valid++;
                }
                break;
            }
            default: {
                // Fallback for non-numeric types
                MinMaxFilter mmf;
                for (size_t i = 0; i < col.size(); ++i) {
                    Value v = col.get_value(i);
                    mmf.update(v);
                    if (v.is_null) { stats.null_count++; continue; }
                    double d = v.to_double();
                    sum += d; sum_sq += d * d;
                    seen.insert(v.to_int64());
                    valid++;
                }
                if (mmf.has_data()) {
                    stats.min_val = mmf.min_value();
                    stats.max_val = mmf.max_value();
                }
                break;
            }
        }

        stats.distinct_count = seen.size();
        stats.sum = sum;
        if (valid > 0) {
            stats.mean = sum / valid;
            stats.variance = (sum_sq / valid) - (stats.mean * stats.mean);
            stats.stddev = std::sqrt(std::abs(stats.variance));
        }
        return stats;
    }

    static uint64_t estimate_distinct(const ColumnVector& col);
    static double selectivity_for(const ColumnVector& col, double val);
    void merge(const ColumnStats& other);
};

class ColumnStatsBuilder {
public:
    ColumnStatsBuilder();
    void add_column(const std::string& name, const ColumnVector& col);
    const ColumnStats* get(const std::string& name) const;
    void clear();
    size_t column_count() const { return columns.size(); }
    void refresh_column(const std::string& name, const ColumnVector& col);
    void add_decimal_column(const std::string& name, const ColumnVector& col);
    double estimate_join_cardinality(const std::string& left_col, const std::string& right_col) const;
    void build_correlation_sketch(const std::vector<std::string>& cols);
    void parallel_refresh(const std::vector<std::pair<std::string, ColumnVector>>& cols);
    uint64_t decimal_distinct_estimate(const ColumnVector& col) const;
    void compute_correlation_matrix(const std::vector<std::string>& names, std::vector<std::vector<double>>& mat);
    void selectivity_matrix(const std::vector<std::string>& names, std::vector<std::vector<double>>& sel);
    void add_string_column(const std::string& name, const ColumnVector& col);
    void merge_hll_from(const std::string& name, const ColumnVector& col);
    void build_histogram(const std::string& name, const ColumnVector& col, size_t bins);
    void add_typed_column(const std::string& name, const ColumnVector& col);
    uint64_t estimate_decimal_distinct(const ColumnVector& col, int scale) const;
private:
    std::unordered_map<std::string, ColumnStats> columns;
};
} // namespace tundra
