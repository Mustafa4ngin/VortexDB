#pragma once
#include "tundra/table.h"
#include <vector>
#include <algorithm>

namespace tundra {

struct Zone {
    size_t start_row;
    size_t end_row;       // exclusive
    Value  min_val;
    Value  max_val;
    size_t null_count;
    size_t row_count;
};

class ZoneMap {
public:
    explicit ZoneMap(size_t zone_size = 1024) : zone_size_(zone_size) {}

    /// Build zone map from a column vector.
    void build(const ColumnVector& col) {
        zones_.clear();
        const size_t n = col.size();
        if (n == 0) return;

        const DataType dt = col.type();

        for (size_t s = 0; s < n; s += zone_size_) {
            const size_t e = std::min(s + zone_size_, n);
            Zone z;
            z.start_row  = s;
            z.end_row    = e;
            z.row_count  = e - s;
            z.null_count = 0;

            bool   have_val = false;
            Value  lo = Value::null(dt);
            Value  hi = Value::null(dt);

            for (size_t i = s; i < e; ++i) {
                if (col.is_null(i)) { z.null_count++; continue; }
                Value v = col.get_value(i);
                if (!have_val) {
                    lo = hi = v;
                    have_val = true;
                } else {
                    if (v < lo) lo = v;
                    if (hi < v) hi = v;
                }
            }
            z.min_val = lo;
            z.max_val = hi;
            zones_.push_back(z);
        }
    }

    // ---- Prune: return zone indices that MAY satisfy the predicate ----

    std::vector<size_t> prune_eq(const Value& val) const {
        std::vector<size_t> r;
        for (size_t i = 0; i < zones_.size(); ++i) {
            const auto& z = zones_[i];
            if (z.min_val.is_null && z.max_val.is_null) continue; // all-null
            // Zone may contain val iff min <= val <= max
            if (!(val < z.min_val) && !(z.max_val < val))
                r.push_back(i);
        }
        return r;
    }

    std::vector<size_t> prune_range(const Value& lo, const Value& hi) const {
        std::vector<size_t> r;
        for (size_t i = 0; i < zones_.size(); ++i) {
            const auto& z = zones_[i];
            if (z.min_val.is_null && z.max_val.is_null) continue;
            // Zone overlaps [lo,hi] iff zone_max >= lo AND zone_min <= hi
            if (!(z.max_val < lo) && !(hi < z.min_val))
                r.push_back(i);
        }
        return r;
    }

    std::vector<size_t> prune_gt(const Value& val) const {
        std::vector<size_t> r;
        for (size_t i = 0; i < zones_.size(); ++i) {
            const auto& z = zones_[i];
            if (z.min_val.is_null && z.max_val.is_null) continue;
            // Zone may have a value > val iff max > val
            if (val < z.max_val)
                r.push_back(i);
        }
        return r;
    }

    std::vector<size_t> prune_lt(const Value& val) const {
        std::vector<size_t> r;
        for (size_t i = 0; i < zones_.size(); ++i) {
            const auto& z = zones_[i];
            if (z.min_val.is_null && z.max_val.is_null) continue;
            // Zone may have a value < val iff min < val
            if (z.min_val < val)
                r.push_back(i);
        }
        return r;
    }

    // ---- Accessors ----

    size_t zone_count() const { return zones_.size(); }
    const Zone& zone(size_t idx) const { return zones_[idx]; }

    // ---- Convenience: surviving row ranges ----

    std::vector<std::pair<size_t, size_t>>
    surviving_ranges_eq(const Value& val) const {
        std::vector<std::pair<size_t, size_t>> r;
        for (auto zi : prune_eq(val))
            r.emplace_back(zones_[zi].start_row, zones_[zi].end_row);
        return r;
    }

    std::vector<std::pair<size_t, size_t>>
    surviving_ranges_range(const Value& lo, const Value& hi) const {
        std::vector<std::pair<size_t, size_t>> r;
        for (auto zi : prune_range(lo, hi))
            r.emplace_back(zones_[zi].start_row, zones_[zi].end_row);
        return r;
    }

private:
    size_t zone_size_;
    std::vector<Zone> zones_;
};

} // namespace tundra
