#pragma once
#include <vector>
#include <cstdint>
#include <utility>

namespace tundra {

template<typename T>
class RLEEncoder {
public:
    struct Run {
        T value;
        uint32_t count;
    };

    struct Encoded {
        std::vector<Run> runs;
        size_t total_count;
    };

    Encoded encode(const std::vector<T>& data) {
        Encoded result;
        result.total_count = data.size();
        if (data.empty()) return result;

        T current = data[0];
        uint32_t count = 1;

        for (size_t i = 1; i < data.size(); ++i) {
            if (data[i] == current) {
                count++;
            } else {
                result.runs.push_back({current, count});
                current = data[i];
                count = 1;
            }
        }
        result.runs.push_back({current, count});
        return result;
    }

    std::vector<T> decode(const Encoded& enc) {
        std::vector<T> result;
        result.reserve(enc.total_count);
        for (auto& run : enc.runs) {
            for (uint32_t i = 0; i < run.count; ++i) {
                result.push_back(run.value);
            }
        }
        return result;
    }

    double compression_ratio(const std::vector<T>& data) {
        if (data.empty()) return 1.0;
        size_t runs = count_runs(data);
        size_t original = data.size() * sizeof(T);
        size_t encoded = runs * (sizeof(T) + sizeof(uint32_t));
        if (encoded == 0) return 1.0;
        return static_cast<double>(original) / static_cast<double>(encoded);
    }

    // Lightweight run count without full encode
    size_t run_count(const std::vector<T>& data) {
        return count_runs(data);
    }

private:
    static size_t count_runs(const std::vector<T>& data) {
        if (data.empty()) return 0;
        size_t runs = 1;
        for (size_t i = 1; i < data.size(); ++i) {
            if (data[i] != data[i-1]) runs++;
        }
        return runs;
    }

public:
};

} // namespace tundra
