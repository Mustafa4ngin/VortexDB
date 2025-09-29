#pragma once
#include "tundra/types.h"
#include "tundra/encoder.h"
#include <vector>
#include <unordered_set>
#include <cmath>

namespace tundra {

class EncodingSelector {
public:
    static EncodingType select_for_i32(const std::vector<int32_t>& data) {
        if (data.empty()) return EncodingType::PLAIN;

        size_t n = data.size();
        std::unordered_set<int32_t> unique(data.begin(), data.end());
        double cardinality_ratio = static_cast<double>(unique.size()) / n;

        if (cardinality_ratio < 0.1) return EncodingType::DICTIONARY;

        size_t run_count = 1;
        for (size_t i = 1; i < n; ++i)
            if (data[i] != data[i-1]) run_count++;
        double avg_run = static_cast<double>(n) / run_count;
        if (avg_run > 4.0) return EncodingType::RLE;

        bool sorted = true;
        for (size_t i = 1; i < n && sorted; ++i)
            if (data[i] < data[i-1]) sorted = false;
        if (sorted) return EncodingType::DELTA;

        int32_t min_val = *std::min_element(data.begin(), data.end());
        int32_t max_val = *std::max_element(data.begin(), data.end());
        uint64_t range = static_cast<uint64_t>(max_val) - static_cast<uint64_t>(min_val);
        uint8_t bits = 1;
        while (range > 0) { bits++; range >>= 1; }
        if (bits <= 16) return EncodingType::BITPACK;

        return EncodingType::PLAIN;
    }

    static EncodingType select_for_string(const std::vector<std::string>& data) {
        if (data.empty()) return EncodingType::PLAIN;

        std::unordered_set<std::string> unique(data.begin(), data.end());
        double ratio = static_cast<double>(unique.size()) / data.size();

        if (ratio < 0.5) return EncodingType::DICTIONARY;

        size_t run_count = 1;
        for (size_t i = 1; i < data.size(); ++i)
            if (data[i] != data[i-1]) run_count++;
        double avg_run = static_cast<double>(data.size()) / run_count;
        if (avg_run > 3.0) return EncodingType::RLE;

        return EncodingType::PLAIN;
    }
};

} // namespace tundra
