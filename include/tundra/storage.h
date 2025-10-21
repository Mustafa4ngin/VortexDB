#pragma once
#include <vector>
#include <cstdint>
#include <cstring>
#include <list>
#include <unordered_map>
#include <memory>
#include "tundra/types.h"
#include "tundra/crc32.h"

namespace tundra {

static constexpr size_t PAGE_SIZE = 4096;

struct PageHeader {
    uint32_t page_id;
    uint32_t data_size;
    uint32_t checksum;
    uint8_t  flags;
};

class Page {
public:
    Page() : id_(0), used_(0) { data_.resize(PAGE_SIZE, 0); }
    explicit Page(uint32_t id) : id_(id), used_(0) { data_.resize(PAGE_SIZE, 0); }

    uint32_t id() const { return id_; }
    size_t used() const { return used_; }
    size_t available() const { return PAGE_SIZE - sizeof(PageHeader) - used_; }

    bool write(const void* src, size_t len) {
        if (len > available()) return false;
        std::memcpy(data_.data() + sizeof(PageHeader) + used_, src, len);
        used_ += len;
        return true;
    }

    bool read(size_t offset, void* dst, size_t len) const {
        if (offset + len > used_) return false;
        std::memcpy(dst, data_.data() + sizeof(PageHeader) + offset, len);
        return true;
    }

    uint32_t compute_checksum() const {
        return CRC32::compute(data_.data() + sizeof(PageHeader), used_);
    }

    void flush_header() {
        PageHeader hdr;
        hdr.page_id = id_;
        hdr.data_size = static_cast<uint32_t>(used_);
        hdr.checksum = compute_checksum();
        hdr.flags = 0;
        std::memcpy(data_.data(), &hdr, sizeof(hdr));
    }

    bool verify_checksum() const {
        PageHeader hdr;
        std::memcpy(&hdr, data_.data(), sizeof(hdr));
        return hdr.checksum == CRC32::compute(data_.data() + sizeof(PageHeader), hdr.data_size);
    }

    void reset() { used_ = 0; std::fill(data_.begin(), data_.end(), 0); }
    const uint8_t* raw_data() const { return data_.data(); }
    size_t raw_size() const { return PAGE_SIZE; }

private:
    uint32_t id_;
    size_t used_;
    std::vector<uint8_t> data_;
};

class ColumnChunk {
public:
    ColumnChunk() : type_(DataType::INT32), row_count_(0) {}
    ColumnChunk(DataType type, uint32_t start_page_id)
        : type_(type), row_count_(0), next_page_id_(start_page_id) {}

    void write_i32(const std::vector<int32_t>& data) {
        write_raw(data.data(), data.size() * sizeof(int32_t));
        row_count_ += data.size();
    }

    void write_i64(const std::vector<int64_t>& data) {
        write_raw(data.data(), data.size() * sizeof(int64_t));
        row_count_ += data.size();
    }

    void write_f64(const std::vector<double>& data) {
        write_raw(data.data(), data.size() * sizeof(double));
        row_count_ += data.size();
    }

    std::vector<int32_t> read_all_i32() const {
        std::vector<uint8_t> raw = read_all_raw();
        size_t n = raw.size() / sizeof(int32_t);
        std::vector<int32_t> result(n);
        std::memcpy(result.data(), raw.data(), n * sizeof(int32_t));
        return result;
    }

    std::vector<int64_t> read_all_i64() const {
        std::vector<uint8_t> raw = read_all_raw();
        size_t n = raw.size() / sizeof(int64_t);
        std::vector<int64_t> result(n);
        std::memcpy(result.data(), raw.data(), n * sizeof(int64_t));
        return result;
    }

    std::vector<double> read_all_f64() const {
        std::vector<uint8_t> raw = read_all_raw();
        size_t n = raw.size() / sizeof(double);
        std::vector<double> result(n);
        std::memcpy(result.data(), raw.data(), n * sizeof(double));
        return result;
    }

    size_t page_count() const { return pages_.size(); }
    size_t row_count() const { return row_count_; }
    DataType type() const { return type_; }

    const Page& page(size_t idx) const { return pages_[idx]; }

private:
    void write_raw(const void* data, size_t len) {
        const uint8_t* ptr = static_cast<const uint8_t*>(data);
        size_t remaining = len;

        while (remaining > 0) {
            if (pages_.empty() || pages_.back().available() == 0) {
                pages_.emplace_back(next_page_id_++);
            }
            size_t to_write = std::min(remaining, pages_.back().available());
            pages_.back().write(ptr, to_write);
            ptr += to_write;
            remaining -= to_write;
        }
    }

    std::vector<uint8_t> read_all_raw() const {
        // Pre-compute total size to avoid repeated reallocation
        size_t total = 0;
        for (auto& p : pages_) total += p.used();
        std::vector<uint8_t> result;
        result.reserve(total);
        for (auto& p : pages_) {
            size_t old_size = result.size();
            result.resize(old_size + p.used());
            p.read(0, result.data() + old_size, p.used());
        }
        return result;
    }

    DataType type_;
    size_t row_count_;
    uint32_t next_page_id_ = 0;
    std::vector<Page> pages_;
};

class BufferPool {
public:
    explicit BufferPool(size_t max_pages) : max_pages_(max_pages) {}

    Page* get(uint32_t page_id) {
        auto it = index_.find(page_id);
        if (it != index_.end()) {
            hits_++;
            lru_.splice(lru_.begin(), lru_, it->second);
            return &it->second->second;
        }
        misses_++;
        return nullptr;
    }

    void put(uint32_t page_id, const Page& page) {
        put_impl(page_id, page);
    }

    void put(uint32_t page_id, Page&& page) {
        put_impl(page_id, std::move(page));
    }

private:
    template<typename P>
    void put_impl(uint32_t page_id, P&& page) {
        auto it = index_.find(page_id);
        if (it != index_.end()) {
            it->second->second = std::forward<P>(page);
            lru_.splice(lru_.begin(), lru_, it->second);
            return;
        }

        while (lru_.size() >= max_pages_) {
            auto last = std::prev(lru_.end());
            index_.erase(last->first);
            evictions_++;
            lru_.pop_back();
        }

        lru_.emplace_front(page_id, std::forward<P>(page));
        index_[page_id] = lru_.begin();
    }

public:

    void evict(uint32_t page_id) {
        auto it = index_.find(page_id);
        if (it != index_.end()) {
            lru_.erase(it->second);
            index_.erase(it);
        }
    }

    size_t size() const { return lru_.size(); }
    size_t capacity() const { return max_pages_; }
    uint64_t hits() const { return hits_; }
    uint64_t misses() const { return misses_; }
    uint64_t evictions() const { return evictions_; }

    double hit_rate() const {
        uint64_t total = hits_ + misses_;
        return total > 0 ? static_cast<double>(hits_) / total : 0.0;
    }

    void clear() {
        lru_.clear();
        index_.clear();
    }

private:
    size_t max_pages_;
    std::list<std::pair<uint32_t, Page>> lru_;
    std::unordered_map<uint32_t, decltype(lru_)::iterator> index_;
    uint64_t hits_ = 0;
    uint64_t misses_ = 0;
    uint64_t evictions_ = 0;
};

} // namespace tundra
