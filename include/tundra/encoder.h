#pragma once
#include <cstdint>
#include <vector>
#include <string>

namespace tundra {

enum class EncodingType : uint8_t {
    PLAIN = 0,
    DICTIONARY = 1,
    RLE = 2,
    DELTA = 3,
    BITPACK = 4,
};

inline const char* encoding_name(EncodingType t) {
    switch (t) {
        case EncodingType::PLAIN: return "PLAIN";
        case EncodingType::DICTIONARY: return "DICTIONARY";
        case EncodingType::RLE: return "RLE";
        case EncodingType::DELTA: return "DELTA";
        case EncodingType::BITPACK: return "BITPACK";
    }
    return "UNKNOWN";
}

} // namespace tundra
