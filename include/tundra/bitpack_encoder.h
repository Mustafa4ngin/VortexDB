#pragma once
#include <vector>
#include <cstdint>
#include <algorithm>
#include <cassert>
#include <limits>

namespace tundra {

class BitPackEncoder {
public:
    struct Encoded {
        uint8_t bit_width;
        int64_t min_value;
        size_t count;
        std::vector<uint8_t> packed_data;
    };

    Encoded encode_i32(const std::vector<int32_t>& data) {
        Encoded result;
        result.count = data.size();
        if (data.empty()) {
            result.bit_width = 0;
            result.min_value = 0;
            return result;
        }

        int32_t min_val = *std::min_element(data.begin(), data.end());
        int32_t max_val = *std::max_element(data.begin(), data.end());
        result.min_value = min_val;

        uint64_t range = static_cast<uint64_t>(max_val) - static_cast<uint64_t>(min_val);
        result.bit_width = bits_needed(range);

        pack_values(data, min_val, result.bit_width, result.packed_data);
        return result;
    }

    std::vector<int32_t> decode_i32(const Encoded& enc) {
        std::vector<int32_t> result;
        result.reserve(enc.count);
        unpack_values(enc.packed_data, enc.bit_width,
                      static_cast<int32_t>(enc.min_value), enc.count, result);
        return result;
    }

    Encoded encode_i64(const std::vector<int64_t>& data) {
        Encoded result;
        result.count = data.size();
        if (data.empty()) {
            result.bit_width = 0;
            result.min_value = 0;
            return result;
        }

        int64_t min_val = *std::min_element(data.begin(), data.end());
        int64_t max_val = *std::max_element(data.begin(), data.end());
        result.min_value = min_val;

        uint64_t range;
        if (min_val >= 0) {
            range = static_cast<uint64_t>(max_val - min_val);
        } else {
            range = static_cast<uint64_t>(max_val) - static_cast<uint64_t>(min_val);
        }
        result.bit_width = bits_needed(range);

        pack_values_64(data, min_val, result.bit_width, result.packed_data);
        return result;
    }

    std::vector<int64_t> decode_i64(const Encoded& enc) {
        std::vector<int64_t> result;
        result.reserve(enc.count);
        unpack_values_64(enc.packed_data, enc.bit_width,
                         enc.min_value, enc.count, result);
        return result;
    }

    static uint8_t bits_needed(uint64_t max_val) {
        if (max_val == 0) return 1;
        uint8_t bits = 0;
        while (max_val > 0) {
            bits++;
            max_val >>= 1;
        }
        return bits;
    }

private:
    void pack_values(const std::vector<int32_t>& data, int32_t min_val,
                     uint8_t bit_width, std::vector<uint8_t>& out) {
        size_t total_bits = data.size() * bit_width;
        out.resize((total_bits + 7) / 8, 0);

        size_t bit_pos = 0;
        for (auto val : data) {
            uint32_t normalized = static_cast<uint32_t>(val - min_val);
            write_bits(out, bit_pos, normalized, bit_width);
            bit_pos += bit_width;
        }
    }

    void unpack_values(const std::vector<uint8_t>& packed, uint8_t bit_width,
                       int32_t min_val, size_t count,
                       std::vector<int32_t>& out) {
        size_t bit_pos = 0;
        for (size_t i = 0; i < count; ++i) {
            uint32_t normalized = read_bits(packed, bit_pos, bit_width);
            out.push_back(static_cast<int32_t>(normalized) + min_val);
            bit_pos += bit_width;
        }
    }

    void pack_values_64(const std::vector<int64_t>& data, int64_t min_val,
                        uint8_t bit_width, std::vector<uint8_t>& out) {
        size_t total_bits = data.size() * bit_width;
        out.resize((total_bits + 7) / 8, 0);

        size_t bit_pos = 0;
        for (auto val : data) {
            uint64_t normalized = static_cast<uint64_t>(val - min_val);
            write_bits_64(out, bit_pos, normalized, bit_width);
            bit_pos += bit_width;
        }
    }

    void unpack_values_64(const std::vector<uint8_t>& packed, uint8_t bit_width,
                          int64_t min_val, size_t count,
                          std::vector<int64_t>& out) {
        size_t bit_pos = 0;
        for (size_t i = 0; i < count; ++i) {
            uint64_t normalized = read_bits_64(packed, bit_pos, bit_width);
            out.push_back(static_cast<int64_t>(normalized) + min_val);
            bit_pos += bit_width;
        }
    }

    // Word-based bit I/O — processes up to 8 bits per iteration instead of 1
    static void write_bits(std::vector<uint8_t>& buf, size_t bit_pos,
                           uint32_t value, uint8_t num_bits) {
        while (num_bits > 0) {
            size_t byte_idx = bit_pos / 8;
            uint8_t bit_off = bit_pos % 8;
            uint8_t avail = 8 - bit_off;
            uint8_t chunk = (avail < num_bits) ? avail : num_bits;
            uint8_t mask = static_cast<uint8_t>((1u << chunk) - 1);
            buf[byte_idx] |= static_cast<uint8_t>((value & mask) << bit_off);
            value >>= chunk;
            bit_pos += chunk;
            num_bits -= chunk;
        }
    }

    static uint32_t read_bits(const std::vector<uint8_t>& buf, size_t bit_pos,
                              uint8_t num_bits) {
        uint32_t value = 0;
        uint8_t shift = 0;
        while (num_bits > 0) {
            size_t byte_idx = bit_pos / 8;
            uint8_t bit_off = bit_pos % 8;
            uint8_t avail = 8 - bit_off;
            uint8_t chunk = (avail < num_bits) ? avail : num_bits;
            uint8_t mask = static_cast<uint8_t>((1u << chunk) - 1);
            value |= static_cast<uint32_t>((buf[byte_idx] >> bit_off) & mask) << shift;
            shift += chunk;
            bit_pos += chunk;
            num_bits -= chunk;
        }
        return value;
    }

    static void write_bits_64(std::vector<uint8_t>& buf, size_t bit_pos,
                              uint64_t value, uint8_t num_bits) {
        while (num_bits > 0) {
            size_t byte_idx = bit_pos / 8;
            uint8_t bit_off = bit_pos % 8;
            uint8_t avail = 8 - bit_off;
            uint8_t chunk = (avail < num_bits) ? avail : num_bits;
            uint8_t mask = static_cast<uint8_t>((1u << chunk) - 1);
            buf[byte_idx] |= static_cast<uint8_t>((value & mask) << bit_off);
            value >>= chunk;
            bit_pos += chunk;
            num_bits -= chunk;
        }
    }

    static uint64_t read_bits_64(const std::vector<uint8_t>& buf, size_t bit_pos,
                                 uint8_t num_bits) {
        uint64_t value = 0;
        uint8_t shift = 0;
        while (num_bits > 0) {
            size_t byte_idx = bit_pos / 8;
            uint8_t bit_off = bit_pos % 8;
            uint8_t avail = 8 - bit_off;
            uint8_t chunk = (avail < num_bits) ? avail : num_bits;
            uint8_t mask = static_cast<uint8_t>((1u << chunk) - 1);
            value |= static_cast<uint64_t>((buf[byte_idx] >> bit_off) & mask) << shift;
            shift += chunk;
            bit_pos += chunk;
            num_bits -= chunk;
        }
        return value;
    }
};

} // namespace tundra
