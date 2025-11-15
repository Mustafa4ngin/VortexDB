#pragma once
#include "tundra/table.h"
#include <vector>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace tundra {

/// Equi-width histogram: divides [min, max] into N equal-width bins.
class EquiWidthHistogram {
public:
    EquiWidthHistogram() : total_(0) {}

    /// Build histogram from a numeric column (INT32, INT64, FLOAT64).
    void build(const ColumnVector& col, size_t num_bins) {
        if (num_bins == 0)
            throw std::invalid_argument("num_bins must be > 0");
        if (col.size() == 0) {
            boundaries_.clear();
            counts_.clear();
            total_ = 0;
            return;
        }

        // Collect non-null values as doubles
        std::vector<double> vals;
        vals.reserve(col.size());
        for (size_t i = 0; i < col.size(); ++i) {
            if (col.is_null(i)) continue;
            vals.push_back(col.get_value(i).to_double());
        }
        if (vals.empty()) {
            boundaries_.clear();
            counts_.clear();
            total_ = 0;
            return;
        }

        double lo = *std::min_element(vals.begin(), vals.end());
        double hi = *std::max_element(vals.begin(), vals.end());

        // Build boundaries: num_bins + 1 edges
        boundaries_.resize(num_bins + 1);
        double width = (hi - lo) / static_cast<double>(num_bins);
        if (width == 0.0) width = 1.0; // all values equal

        for (size_t i = 0; i <= num_bins; ++i) {
            boundaries_[i] = lo + static_cast<double>(i) * width;
        }
        // Ensure the last boundary includes the max
        boundaries_[num_bins] = hi + 1e-9;

        counts_.assign(num_bins, 0);
        total_ = vals.size();

        for (double v : vals) {
            size_t bin = static_cast<size_t>((v - lo) / width);
            if (bin >= num_bins) bin = num_bins - 1;
            counts_[bin]++;
        }
    }

    /// Estimate selectivity for range [lo, hi] as fraction of total rows.
    /// Uses linear interpolation within partial bins.
    double estimate_selectivity(double lo, double hi) const {
        if (total_ == 0 || counts_.empty()) return 0.0;
        if (lo > hi) return 0.0;

        double count = 0.0;
        size_t num_bins = counts_.size();

        for (size_t i = 0; i < num_bins; ++i) {
            double bin_lo = boundaries_[i];
            double bin_hi = boundaries_[i + 1];
            double bin_width = bin_hi - bin_lo;

            if (bin_width <= 0) continue;

            // Overlap of [lo, hi] with [bin_lo, bin_hi]
            double overlap_lo = std::max(lo, bin_lo);
            double overlap_hi = std::min(hi, bin_hi);

            if (overlap_lo < overlap_hi) {
                double fraction = (overlap_hi - overlap_lo) / bin_width;
                count += fraction * static_cast<double>(counts_[i]);
            }
        }
        return count / static_cast<double>(total_);
    }

    /// Return count for a specific bin.
    size_t bin_count(size_t bin_idx) const {
        if (bin_idx >= counts_.size())
            throw std::out_of_range("bin_idx out of range");
        return counts_[bin_idx];
    }

    /// Total number of values (excluding nulls).
    size_t total_count() const { return total_; }

    /// Get bin boundaries (num_bins + 1 edges).
    const std::vector<double>& get_boundaries() const { return boundaries_; }

    size_t num_bins() const { return counts_.size(); }

private:
    std::vector<double> boundaries_;
    std::vector<size_t> counts_;
    size_t total_;
};

/// Equi-depth histogram: divides rows into N bins with approximately equal
/// number of rows each.
class EquiDepthHistogram {
public:
    EquiDepthHistogram() : total_(0) {}

    /// Build from a numeric column.
    void build(const ColumnVector& col, size_t num_bins) {
        if (num_bins == 0)
            throw std::invalid_argument("num_bins must be > 0");

        // Collect non-null values as doubles
        std::vector<double> vals;
        vals.reserve(col.size());
        for (size_t i = 0; i < col.size(); ++i) {
            if (col.is_null(i)) continue;
            vals.push_back(col.get_value(i).to_double());
        }
        if (vals.empty()) {
            boundaries_.clear();
            counts_.clear();
            total_ = 0;
            return;
        }

        std::sort(vals.begin(), vals.end());
        total_ = vals.size();

        if (num_bins > vals.size()) num_bins = vals.size();

        boundaries_.clear();
        counts_.clear();

        size_t rows_per_bin = vals.size() / num_bins;
        size_t remainder = vals.size() % num_bins;

        boundaries_.push_back(vals.front());
        size_t pos = 0;
        for (size_t b = 0; b < num_bins; ++b) {
            size_t this_bin = rows_per_bin + (b < remainder ? 1 : 0);
            counts_.push_back(this_bin);
            pos += this_bin;
            if (pos < vals.size()) {
                boundaries_.push_back(vals[pos]);
            } else {
                boundaries_.push_back(vals.back() + 1e-9);
            }
        }
    }

    /// Estimate selectivity for range [lo, hi].
    double estimate_selectivity(double lo, double hi) const {
        if (total_ == 0 || counts_.empty()) return 0.0;
        if (lo > hi) return 0.0;

        double count = 0.0;
        size_t num_bins = counts_.size();

        for (size_t i = 0; i < num_bins; ++i) {
            double bin_lo = boundaries_[i];
            double bin_hi = boundaries_[i + 1];
            double bin_width = bin_hi - bin_lo;

            if (bin_width <= 0.0) {
                // Single-value bin: check if it's in range
                if (bin_lo >= lo && bin_lo <= hi) {
                    count += static_cast<double>(counts_[i]);
                }
                continue;
            }

            double overlap_lo = std::max(lo, bin_lo);
            double overlap_hi = std::min(hi, bin_hi);

            if (overlap_lo < overlap_hi) {
                double fraction = (overlap_hi - overlap_lo) / bin_width;
                count += fraction * static_cast<double>(counts_[i]);
            }
        }
        return count / static_cast<double>(total_);
    }

    size_t total_count() const { return total_; }
    const std::vector<double>& get_boundaries() const { return boundaries_; }
    size_t num_bins() const { return counts_.size(); }

private:
    std::vector<double> boundaries_;
    std::vector<size_t> counts_;
    size_t total_;
};

} // namespace tundra
