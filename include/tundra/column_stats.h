#pragma once
#include "tundra/table.h"
#include "tundra/minmax_filter.h"
#include <cmath>
#include <unordered_set>

namespace tundra {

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

    static ColumnStats compute_numeric(const ColumnVector& col) {
        ColumnStats stats;
        stats.count = col.size();
        MinMaxFilter mmf;

        double sum = 0, sum_sq = 0;
        size_t valid = 0;
        std::unordered_set<int64_t> seen;

        for (size_t i = 0; i < col.size(); ++i) {
            Value v = col.get_value(i);
            mmf.update(v);
            if (v.is_null) { stats.null_count++; continue; }
            double d = v.to_double();
            sum += d;
            sum_sq += d * d;
            seen.insert(v.to_int64());
            valid++;
        }

        stats.distinct_count = seen.size();
        stats.sum = sum;
        if (valid > 0) {
            stats.mean = sum / valid;
            stats.variance = (sum_sq / valid) - (stats.mean * stats.mean);
            stats.stddev = std::sqrt(std::abs(stats.variance));
        }
        if (mmf.has_data()) {
            stats.min_val = mmf.min_value();
            stats.max_val = mmf.max_value();
        }
        return stats;
    }
};

} // namespace tundra
