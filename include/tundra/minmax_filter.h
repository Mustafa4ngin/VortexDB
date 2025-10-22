#pragma once
#include "tundra/types.h"
#include <limits>

namespace tundra {

class MinMaxFilter {
public:
    MinMaxFilter() : has_data_(false), null_count_(0), row_count_(0) {}

    void update(const Value& v) {
        row_count_++;
        if (v.is_null) { null_count_++; return; }

        if (!has_data_) {
            min_ = v;
            max_ = v;
            has_data_ = true;
        } else {
            if (v < min_) min_ = v;
            if (max_ < v) max_ = v;
        }
    }

    // Typed update methods — avoid Value construction overhead
    void update_i32(int32_t v) {
        row_count_++;
        Value val = Value::make_i32(v);
        if (!has_data_) { min_ = val; max_ = val; has_data_ = true; }
        else { if (v < min_.i32) min_.i32 = v; if (v > max_.i32) max_.i32 = v; }
    }
    void update_i64(int64_t v) {
        row_count_++;
        Value val = Value::make_i64(v);
        if (!has_data_) { min_ = val; max_ = val; has_data_ = true; }
        else { if (v < min_.i64) min_.i64 = v; if (v > max_.i64) max_.i64 = v; }
    }
    void update_f64(double v) {
        row_count_++;
        Value val = Value::make_f64(v);
        if (!has_data_) { min_ = val; max_ = val; has_data_ = true; }
        else { if (v < min_.f64) min_.f64 = v; if (v > max_.f64) max_.f64 = v; }
    }

    bool can_contain(const Value& v) const {
        if (!has_data_ || v.is_null) return true;
        return !(v < min_) && !(max_ < v);
    }

    bool can_contain_range(const Value& lo, const Value& hi) const {
        if (!has_data_) return false;
        if (hi < min_ || max_ < lo) return false;
        return true;
    }

    const Value& min_value() const { return min_; }
    const Value& max_value() const { return max_; }
    bool has_data() const { return has_data_; }
    size_t null_count() const { return null_count_; }
    size_t row_count() const { return row_count_; }
    bool all_null() const { return row_count_ > 0 && null_count_ == row_count_; }

private:
    Value min_, max_;
    bool has_data_;
    size_t null_count_;
    size_t row_count_;
};

} // namespace tundra
