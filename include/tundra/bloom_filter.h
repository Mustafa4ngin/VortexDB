#pragma once
#include <vector>
#include <cstdint>
#include <cmath>
#include <string>
#include "tundra/hash.h"

namespace tundra {

class BloomFilter {
public:
    BloomFilter(size_t expected_items, double false_positive_rate = 0.01) {
        double ln2 = std::log(2.0);
        double m = -(static_cast<double>(expected_items) * std::log(false_positive_rate)) / (ln2 * ln2);
        num_bits_ = static_cast<size_t>(m);
        if (num_bits_ < 64) num_bits_ = 64;

        double k = (static_cast<double>(num_bits_) / expected_items) * ln2;
        num_hashes_ = static_cast<size_t>(k);
        if (num_hashes_ < 1) num_hashes_ = 1;
        if (num_hashes_ > 16) num_hashes_ = 16;

        bits_.resize((num_bits_ + 7) / 8, 0);
        count_ = 0;
    }

    void add(const void* data, size_t len) {
        for (size_t i = 0; i < num_hashes_; ++i) {
            size_t idx = hash_at(data, len, i) % num_bits_;
            bits_[idx / 8] |= (1 << (idx % 8));
        }
        count_++;
    }

    void add(const std::string& key) { add(key.data(), key.size()); }
    void add_i32(int32_t v) { add(&v, sizeof(v)); }
    void add_i64(int64_t v) { add(&v, sizeof(v)); }

    bool may_contain(const void* data, size_t len) const {
        for (size_t i = 0; i < num_hashes_; ++i) {
            size_t idx = hash_at(data, len, i) % num_bits_;
            if (!(bits_[idx / 8] & (1 << (idx % 8)))) return false;
        }
        return true;
    }

    bool may_contain(const std::string& key) const {
        return may_contain(key.data(), key.size());
    }
    bool may_contain_i32(int32_t v) const { return may_contain(&v, sizeof(v)); }
    bool may_contain_i64(int64_t v) const { return may_contain(&v, sizeof(v)); }

    size_t bit_count() const { return num_bits_; }
    size_t hash_count() const { return num_hashes_; }
    size_t item_count() const { return count_; }
    size_t memory_bytes() const { return bits_.size(); }

    double estimated_fpp() const {
        double m = static_cast<double>(num_bits_);
        double k = static_cast<double>(num_hashes_);
        double n = static_cast<double>(count_);
        return std::pow(1.0 - std::exp(-k * n / m), k);
    }

    void clear() {
        std::fill(bits_.begin(), bits_.end(), 0);
        count_ = 0;
    }

private:
    uint32_t hash_at(const void* data, size_t len, size_t idx) const {
        uint32_t seed = static_cast<uint32_t>(idx * 0x9e3779b9);
        return murmur3_32(data, len, seed);
    }

    size_t num_bits_;
    size_t num_hashes_;
    size_t count_;
    std::vector<uint8_t> bits_;
};

} // namespace tundra
