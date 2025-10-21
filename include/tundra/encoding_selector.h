#pragma once
#include "tundra/types.h"
#include "tundra/encoder.h"
#include <vector>
#include <unordered_set>
#include <cmath>

namespace tundra {

class EncodingSelector {
public:
    // Single-pass analysis: collect all metrics (distinct, runs, sorted, min, max) in one scan
    static EncodingType select_for_i32(const std::vector<int32_t>& data) {
        if (data.empty()) return EncodingType::PLAIN;

        size_t n = data.size();
        std::unordered_set<int32_t> unique;
        unique.reserve(std::min(n, size_t(1024)));
        size_t run_count = 1;
        bool sorted = true;
        int32_t min_val = data[0], max_val = data[0];
        unique.insert(data[0]);

        for (size_t i = 1; i < n; ++i) {
            int32_t v = data[i];
            unique.insert(v);
            if (v != data[i-1]) run_count++;
            if (v < data[i-1]) sorted = false;
            if (v < min_val) min_val = v;
            if (v > max_val) max_val = v;
        }

        double cardinality_ratio = static_cast<double>(unique.size()) / n;
        if (cardinality_ratio < 0.1) return EncodingType::DICTIONARY;

        double avg_run = static_cast<double>(n) / run_count;
        if (avg_run > 4.0) return EncodingType::RLE;

        if (sorted) return EncodingType::DELTA;

        uint64_t range = static_cast<uint64_t>(max_val) - static_cast<uint64_t>(min_val);
        uint8_t bits = 1;
        while (range > 0) { bits++; range >>= 1; }
        if (bits <= 16) return EncodingType::BITPACK;

        return EncodingType::PLAIN;
    }

    // Single-pass analysis for strings
    static EncodingType select_for_string(const std::vector<std::string>& data) {
        if (data.empty()) return EncodingType::PLAIN;

        std::unordered_set<std::string> unique;
        unique.reserve(std::min(data.size(), size_t(512)));
        size_t run_count = 1;
        unique.insert(data[0]);

        for (size_t i = 1; i < data.size(); ++i) {
            unique.insert(data[i]);
            if (data[i] != data[i-1]) run_count++;
        }

        double ratio = static_cast<double>(unique.size()) / data.size();
        if (ratio < 0.5) return EncodingType::DICTIONARY;

        double avg_run = static_cast<double>(data.size()) / run_count;
        if (avg_run > 3.0) return EncodingType::RLE;

        return EncodingType::PLAIN;
    }
};

} // namespace tundra
