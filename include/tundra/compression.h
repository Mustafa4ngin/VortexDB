#pragma once
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace tundra {

namespace varint {

inline size_t encode(uint64_t val, uint8_t* out) {
    size_t n = 0;
    while (val >= 0x80) {
        out[n++] = static_cast<uint8_t>(val | 0x80);
        val >>= 7;
    }
    out[n++] = static_cast<uint8_t>(val);
    return n;
}

inline void encode(uint64_t val, std::vector<uint8_t>& out) {
    uint8_t buf[10];
    size_t n = encode(val, buf);
    out.insert(out.end(), buf, buf + n);
}

inline uint64_t decode(const uint8_t* data, size_t& pos) {
    uint64_t result = 0;
    int shift = 0;
    while (true) {
        uint8_t b = data[pos++];
        result |= static_cast<uint64_t>(b & 0x7F) << shift;
        if ((b & 0x80) == 0) break;
        shift += 7;
    }
    return result;
}

inline size_t encoded_size(uint64_t val) {
    size_t n = 1;
    while (val >= 0x80) { n++; val >>= 7; }
    return n;
}

inline void encode_signed(int64_t val, std::vector<uint8_t>& out) {
    uint64_t zigzag = (static_cast<uint64_t>(val) << 1) ^ (val >> 63);
    encode(zigzag, out);
}

inline int64_t decode_signed(const uint8_t* data, size_t& pos) {
    uint64_t zigzag = decode(data, pos);
    return static_cast<int64_t>((zigzag >> 1) ^ -(zigzag & 1));
}

} // namespace varint

class Compressor {
public:
    static std::vector<uint8_t> compress(const std::vector<uint8_t>& input) {
        std::vector<uint8_t> output;
        if (input.empty()) return output;

        output.reserve(input.size());
        varint::encode(input.size(), output);

        // Hash table for O(1) match finding instead of O(w) window scan
        // Maps 4-byte prefix hash -> position (most recent)
        std::vector<int32_t> htable(HASH_SIZE, -1);

        size_t i = 0;
        while (i < input.size()) {
            size_t best_offset = 0, best_len = 0;

            if (i + MIN_MATCH <= input.size()) {
                uint32_t h = hash4(input.data() + i);
                int32_t candidate = htable[h];
                htable[h] = static_cast<int32_t>(i);

                // Check hash chain — must be a strictly earlier position
                if (candidate >= 0 && static_cast<size_t>(candidate) < i) {
                    size_t j = static_cast<size_t>(candidate);
                    if (i - j <= WINDOW_SIZE) {
                        size_t len = 0;
                        while (i + len < input.size() && len < MAX_MATCH &&
                               input[j + len] == input[i + len]) {
                            len++;
                        }
                        if (len >= MIN_MATCH) {
                            best_offset = i - j;
                            best_len = len;
                        }
                    }
                }
            }

            if (best_len >= MIN_MATCH) {
                output.push_back(0x01);
                varint::encode(best_offset, output);
                varint::encode(best_len, output);
                // Update hash table for skipped positions
                for (size_t k = 1; k < best_len && i + k + MIN_MATCH <= input.size(); ++k) {
                    htable[hash4(input.data() + i + k)] = static_cast<int32_t>(i + k);
                }
                i += best_len;
            } else {
                // Emit literal: advance until next hash hit
                size_t literal_start = i;
                htable[hash4(input.data() + i)] = static_cast<int32_t>(i);
                i++;
                while (i < input.size() && i - literal_start < 255) {
                    if (i + MIN_MATCH > input.size()) { i++; continue; }
                    uint32_t h = hash4(input.data() + i);
                    int32_t candidate = htable[h];
                    if (candidate >= 0 && static_cast<size_t>(candidate) < i &&
                        i - static_cast<size_t>(candidate) <= WINDOW_SIZE) {
                        size_t len = 0;
                        size_t j = static_cast<size_t>(candidate);
                        while (i + len < input.size() && len < MAX_MATCH &&
                               input[j + len] == input[i + len]) len++;
                        if (len >= MIN_MATCH) break;
                    }
                    htable[h] = static_cast<int32_t>(i);
                    i++;
                }
                size_t literal_len = i - literal_start;
                output.push_back(0x00);
                varint::encode(literal_len, output);
                output.insert(output.end(),
                              input.begin() + literal_start,
                              input.begin() + literal_start + literal_len);
            }
        }
        return output;
    }

    static std::vector<uint8_t> decompress(const std::vector<uint8_t>& input) {
        if (input.empty()) return {};
        size_t pos = 0;
        uint64_t orig_size = varint::decode(input.data(), pos);
        std::vector<uint8_t> output;
        output.reserve(orig_size);

        while (pos < input.size() && output.size() < orig_size) {
            uint8_t tag = input[pos++];
            if (tag == 0x00) {
                uint64_t len = varint::decode(input.data(), pos);
                output.insert(output.end(), input.begin() + pos,
                              input.begin() + pos + len);
                pos += len;
            } else {
                uint64_t offset = varint::decode(input.data(), pos);
                uint64_t length = varint::decode(input.data(), pos);
                size_t src = output.size() - offset;
                // Batch copy for non-overlapping back-references
                if (offset >= length) {
                    size_t old_sz = output.size();
                    output.resize(old_sz + length);
                    std::memcpy(output.data() + old_sz, output.data() + src, length);
                } else {
                    for (uint64_t k = 0; k < length; ++k) {
                        output.push_back(output[src + k]);
                    }
                }
            }
        }
        return output;
    }

private:
    static constexpr size_t WINDOW_SIZE = 256;
    static constexpr size_t MIN_MATCH = 4;
    static constexpr size_t MAX_MATCH = 258;
    static constexpr size_t HASH_BITS = 12;
    static constexpr size_t HASH_SIZE = 1 << HASH_BITS;

    static uint32_t hash4(const uint8_t* p) {
        uint32_t v;
        std::memcpy(&v, p, 4);
        return (v * 2654435761u) >> (32 - HASH_BITS);
    }
};

} // namespace tundra
