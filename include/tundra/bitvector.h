#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <algorithm>

namespace tundra {

class BitVector {
public:
    BitVector() : size_(0) {}
    explicit BitVector(size_t n, bool val = false)
        : size_(n), data_((n + 63) / 64, val ? ~uint64_t(0) : 0) {}

    size_t size() const { return size_; }

    bool get(size_t idx) const {
        return (data_[idx / 64] >> (idx % 64)) & 1;
    }

    void set(size_t idx) {
        data_[idx / 64] |= (uint64_t(1) << (idx % 64));
    }

    void clear(size_t idx) {
        data_[idx / 64] &= ~(uint64_t(1) << (idx % 64));
    }

    void set(size_t idx, bool val) {
        if (val) set(idx); else clear(idx);
    }

    void resize(size_t n, bool val = false) {
        size_ = n;
        data_.resize((n + 63) / 64, val ? ~uint64_t(0) : 0);
    }

    size_t popcount() const {
        size_t cnt = 0;
        for (auto w : data_) {
            cnt += __builtin_popcountll(w);
        }
        // mask off excess bits in last word
        if (size_ % 64 != 0) {
            size_t last_idx = data_.size() - 1;
            uint64_t mask = (uint64_t(1) << (size_ % 64)) - 1;
            cnt -= __builtin_popcountll(data_[last_idx] & ~mask);
        }
        return cnt;
    }

    void clear_all() {
        std::fill(data_.begin(), data_.end(), 0);
    }

    void set_all() {
        std::fill(data_.begin(), data_.end(), ~uint64_t(0));
    }

    BitVector operator&(const BitVector& o) const {
        size_t n = std::min(data_.size(), o.data_.size());
        BitVector result;
        result.size_ = std::min(size_, o.size_);
        result.data_.resize(n);
        for (size_t i = 0; i < n; ++i)
            result.data_[i] = data_[i] & o.data_[i];
        return result;
    }

    BitVector operator|(const BitVector& o) const {
        size_t n = std::max(data_.size(), o.data_.size());
        BitVector result;
        result.size_ = std::max(size_, o.size_);
        result.data_.resize(n, 0);
        for (size_t i = 0; i < data_.size(); ++i) result.data_[i] |= data_[i];
        for (size_t i = 0; i < o.data_.size(); ++i) result.data_[i] |= o.data_[i];
        return result;
    }

    BitVector operator~() const {
        BitVector result;
        result.size_ = size_;
        result.data_.resize(data_.size());
        for (size_t i = 0; i < data_.size(); ++i)
            result.data_[i] = ~data_[i];
        return result;
    }

private:
    size_t size_;
    std::vector<uint64_t> data_;
};

} // namespace tundra
