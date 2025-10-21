#pragma once
#include <vector>
#include <string>
#include <unordered_map>
#include <cstdint>
#include <algorithm>

namespace tundra {

template<typename T>
class DictionaryEncoder {
public:
    struct Encoded {
        std::vector<T> dictionary;
        std::vector<uint32_t> codes;
    };

    Encoded encode(const std::vector<T>& data) {
        Encoded result;
        std::unordered_map<T, uint32_t> dict_map;

        for (auto& val : data) {
            auto it = dict_map.find(val);
            if (it == dict_map.end()) {
                uint32_t code = static_cast<uint32_t>(result.dictionary.size());
                dict_map[val] = code;
                result.dictionary.push_back(val);
                result.codes.push_back(code);
            } else {
                result.codes.push_back(it->second);
            }
        }
        return result;
    }

    std::vector<T> decode(const Encoded& enc) {
        std::vector<T> result;
        result.reserve(enc.codes.size());
        for (auto code : enc.codes) {
            result.push_back(enc.dictionary[code]);
        }
        return result;
    }

    double compression_ratio(const std::vector<T>& data) {
        if (data.empty()) return 1.0;
        auto enc = encode(data);
        size_t original = data.size() * sizeof(T);
        size_t encoded = enc.dictionary.size() * sizeof(T) +
                         enc.codes.size() * sizeof(uint32_t);
        return static_cast<double>(original) / static_cast<double>(encoded);
    }
};

template<>
class DictionaryEncoder<std::string> {
public:
    struct Encoded {
        std::vector<std::string> dictionary;
        std::vector<uint32_t> codes;
    };

    Encoded encode(const std::vector<std::string>& data) {
        Encoded result;
        std::unordered_map<std::string, uint32_t> dict_map;

        for (auto& val : data) {
            auto it = dict_map.find(val);
            if (it == dict_map.end()) {
                uint32_t code = static_cast<uint32_t>(result.dictionary.size());
                dict_map[val] = code;
                result.dictionary.push_back(val);
                result.codes.push_back(code);
            } else {
                result.codes.push_back(it->second);
            }
        }
        return result;
    }

    std::vector<std::string> decode(const Encoded& enc) {
        std::vector<std::string> result;
        result.reserve(enc.codes.size());
        for (auto code : enc.codes) {
            // Use const reference from dictionary to avoid copy where possible
            result.emplace_back(enc.dictionary[code]);
        }
        return result;
    }

    size_t dict_size() const { return 0; }
};

} // namespace tundra
