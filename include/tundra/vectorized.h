#pragma once
#include "tundra/table.h"
#include <algorithm>
#include <string>
#include <vector>

namespace tundra {

// ═══════════════════════════════════════════════════════════════
// VectorizedFilter — produce / combine selection vectors and
//                    apply them to tables.  Operates directly
//                    on typed arrays, avoiding Value construction.
// ═══════════════════════════════════════════════════════════════
class VectorizedFilter {
public:
    // ── i32 predicates ──────────────────────────────────────────
    static std::vector<bool> eval_gt_i32(const ColumnVector& col, int32_t threshold) {
        const auto& d = col.i32_data();
        const auto& n = col.null_flags();
        std::vector<bool> r(col.size());
        for (size_t i = 0; i < col.size(); ++i)
            r[i] = !n[i] && d[i] > threshold;
        return r;
    }

    static std::vector<bool> eval_lt_i32(const ColumnVector& col, int32_t threshold) {
        const auto& d = col.i32_data();
        const auto& n = col.null_flags();
        std::vector<bool> r(col.size());
        for (size_t i = 0; i < col.size(); ++i)
            r[i] = !n[i] && d[i] < threshold;
        return r;
    }

    static std::vector<bool> eval_eq_i32(const ColumnVector& col, int32_t target) {
        const auto& d = col.i32_data();
        const auto& n = col.null_flags();
        std::vector<bool> r(col.size());
        for (size_t i = 0; i < col.size(); ++i)
            r[i] = !n[i] && d[i] == target;
        return r;
    }

    // ── i64 predicates ──────────────────────────────────────────
    static std::vector<bool> eval_gt_i64(const ColumnVector& col, int64_t threshold) {
        const auto& d = col.i64_data();
        const auto& n = col.null_flags();
        std::vector<bool> r(col.size());
        for (size_t i = 0; i < col.size(); ++i)
            r[i] = !n[i] && d[i] > threshold;
        return r;
    }

    static std::vector<bool> eval_lt_i64(const ColumnVector& col, int64_t threshold) {
        const auto& d = col.i64_data();
        const auto& n = col.null_flags();
        std::vector<bool> r(col.size());
        for (size_t i = 0; i < col.size(); ++i)
            r[i] = !n[i] && d[i] < threshold;
        return r;
    }

    static std::vector<bool> eval_eq_i64(const ColumnVector& col, int64_t target) {
        const auto& d = col.i64_data();
        const auto& n = col.null_flags();
        std::vector<bool> r(col.size());
        for (size_t i = 0; i < col.size(); ++i)
            r[i] = !n[i] && d[i] == target;
        return r;
    }

    // ── f64 predicates ──────────────────────────────────────────
    static std::vector<bool> eval_gt_f64(const ColumnVector& col, double threshold) {
        const auto& d = col.f64_data();
        const auto& n = col.null_flags();
        std::vector<bool> r(col.size());
        for (size_t i = 0; i < col.size(); ++i)
            r[i] = !n[i] && d[i] > threshold;
        return r;
    }

    // ── string predicates ───────────────────────────────────────
    static std::vector<bool> eval_eq_str(const ColumnVector& col,
                                         const std::string& target) {
        const auto& d = col.str_data();
        const auto& n = col.null_flags();
        std::vector<bool> r(col.size());
        for (size_t i = 0; i < col.size(); ++i)
            r[i] = !n[i] && d[i] == target;
        return r;
    }

    // ── combine / negate selection vectors ───────────────────────
    static std::vector<bool> combine_and(const std::vector<bool>& a,
                                         const std::vector<bool>& b) {
        size_t sz = std::min(a.size(), b.size());
        std::vector<bool> r(sz);
        for (size_t i = 0; i < sz; ++i)
            r[i] = a[i] && b[i];
        return r;
    }

    static std::vector<bool> combine_or(const std::vector<bool>& a,
                                        const std::vector<bool>& b) {
        size_t sz = std::min(a.size(), b.size());
        std::vector<bool> r(sz);
        for (size_t i = 0; i < sz; ++i)
            r[i] = a[i] || b[i];
        return r;
    }

    static std::vector<bool> negate(const std::vector<bool>& v) {
        std::vector<bool> r(v.size());
        for (size_t i = 0; i < v.size(); ++i)
            r[i] = !v[i];
        return r;
    }

    // ── apply selection vector to table ─────────────────────────
    static Table apply(const Table& input, const std::vector<bool>& selection) {
        // Pass 1: collect matching row indices
        std::vector<size_t> matches;
        size_t limit = std::min(input.row_count(), selection.size());
        matches.reserve(limit / 4);
        for (size_t r = 0; r < limit; ++r) {
            if (selection[r]) matches.push_back(r);
        }
        // Pass 2: batch copy column-by-column (cache-friendly)
        Table result(input.schema());
        for (size_t c = 0; c < input.column_count(); ++c) {
            result.column(c).reserve(matches.size());
            for (size_t idx : matches) {
                result.column(c).push_from(input.column(c), idx);
            }
        }
        return result;
    }
};

// ═══════════════════════════════════════════════════════════════
// VectorizedAgg — typed aggregation without Value construction
// ═══════════════════════════════════════════════════════════════
class VectorizedAgg {
public:
    // ── full-column aggregates ──────────────────────────────────
    static int64_t sum_i32(const ColumnVector& col) {
        int64_t s = 0;
        const auto& d = col.i32_data();
        const auto& n = col.null_flags();
        for (size_t i = 0; i < col.size(); ++i)
            if (!n[i]) s += d[i];
        return s;
    }

    static int64_t sum_i64(const ColumnVector& col) {
        int64_t s = 0;
        const auto& d = col.i64_data();
        const auto& n = col.null_flags();
        for (size_t i = 0; i < col.size(); ++i)
            if (!n[i]) s += d[i];
        return s;
    }

    static double sum_f64(const ColumnVector& col) {
        double s = 0.0;
        const auto& d = col.f64_data();
        const auto& n = col.null_flags();
        for (size_t i = 0; i < col.size(); ++i)
            if (!n[i]) s += d[i];
        return s;
    }

    static int64_t count_non_null(const ColumnVector& col) {
        int64_t c = 0;
        const auto& n = col.null_flags();
        for (size_t i = 0; i < col.size(); ++i)
            if (!n[i]) c++;
        return c;
    }

    static double avg_f64(const ColumnVector& col) {
        double s  = 0.0;
        int64_t c = 0;
        const auto& d = col.f64_data();
        const auto& n = col.null_flags();
        for (size_t i = 0; i < col.size(); ++i) {
            if (!n[i]) { s += d[i]; c++; }
        }
        return c > 0 ? s / static_cast<double>(c) : 0.0;
    }

    // ── with selection vector ───────────────────────────────────
    static int64_t sum_i32(const ColumnVector& col,
                           const std::vector<bool>& sel) {
        int64_t s = 0;
        const auto& d = col.i32_data();
        const auto& n = col.null_flags();
        size_t lim = std::min(col.size(), sel.size());
        for (size_t i = 0; i < lim; ++i)
            if (sel[i] && !n[i]) s += d[i];
        return s;
    }

    static double sum_f64(const ColumnVector& col,
                          const std::vector<bool>& sel) {
        double s = 0.0;
        const auto& d = col.f64_data();
        const auto& n = col.null_flags();
        size_t lim = std::min(col.size(), sel.size());
        for (size_t i = 0; i < lim; ++i)
            if (sel[i] && !n[i]) s += d[i];
        return s;
    }

    static int64_t count(const std::vector<bool>& sel) {
        int64_t c = 0;
        for (size_t i = 0; i < sel.size(); ++i)
            if (sel[i]) c++;
        return c;
    }
};

} // namespace tundra
