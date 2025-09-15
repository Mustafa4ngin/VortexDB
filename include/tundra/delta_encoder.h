#pragma once
#include <vector>
#include <cstdint>

namespace tundra {

template<typename T>
class DeltaEncoder {
public:
    struct Encoded {
        T base_value;
        std::vector<T> deltas;
    };

    Encoded encode(const std::vector<T>& data) {
        Encoded result;
        if (data.empty()) {
            result.base_value = T{};
            return result;
        }

        result.base_value = data[0];
        result.deltas.reserve(data.size() - 1);

        for (size_t i = 1; i < data.size(); ++i) {
            result.deltas.push_back(data[i] - data[i - 1]);
        }
        return result;
    }

    std::vector<T> decode(const Encoded& enc) {
        std::vector<T> result;
        if (enc.deltas.empty() && enc.base_value == T{}) return result;

        result.reserve(enc.deltas.size() + 1);
        result.push_back(enc.base_value);

        T prev = enc.base_value;
        for (auto d : enc.deltas) {
            prev = prev + d;
            result.push_back(prev);
        }
        return result;
    }

    // Delta-of-delta for sequences with constant second derivative
    struct DoubleDeltaEncoded {
        T base_value;
        T first_delta;
        std::vector<T> delta_deltas;
    };

    DoubleDeltaEncoded encode_double_delta(const std::vector<T>& data) {
        DoubleDeltaEncoded result;
        if (data.size() < 2) {
            result.base_value = data.empty() ? T{} : data[0];
            result.first_delta = T{};
            return result;
        }

        result.base_value = data[0];
        result.first_delta = data[1] - data[0];
        result.delta_deltas.reserve(data.size() - 2);

        T prev_delta = result.first_delta;
        for (size_t i = 2; i < data.size(); ++i) {
            T cur_delta = data[i] - data[i - 1];
            result.delta_deltas.push_back(cur_delta - prev_delta);
            prev_delta = cur_delta;
        }
        return result;
    }

    std::vector<T> decode_double_delta(const DoubleDeltaEncoded& enc) {
        std::vector<T> result;
        result.push_back(enc.base_value);
        if (enc.first_delta == T{} && enc.delta_deltas.empty()) return result;

        T prev = enc.base_value + enc.first_delta;
        result.push_back(prev);

        T prev_delta = enc.first_delta;
        for (auto dd : enc.delta_deltas) {
            T cur_delta = prev_delta + dd;
            prev = prev + cur_delta;
            result.push_back(prev);
            prev_delta = cur_delta;
        }
        return result;
    }
};

} // namespace tundra
