#pragma once
#include <list>
#include <unordered_map>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace tundra {

/// Generic LRU (Least Recently Used) cache.
/// Uses std::list for recency ordering + std::unordered_map for O(1) lookup.
template <typename K, typename V>
class LRUCache {
public:
    explicit LRUCache(size_t capacity)
        : capacity_(capacity), hits_(0), misses_(0) {
        if (capacity == 0)
            throw std::invalid_argument("LRUCache capacity must be > 0");
    }

    /// Lookup key. Returns pointer to value (nullptr on miss).
    /// On hit, moves entry to front (most-recently-used).
    V* get(const K& key) {
        auto it = map_.find(key);
        if (it == map_.end()) {
            ++misses_;
            return nullptr;
        }
        ++hits_;
        // Move to front
        list_.splice(list_.begin(), list_, it->second);
        return &(it->second->second);
    }

    /// Insert or update key/value. Evicts LRU entry if at capacity.
    void put(const K& key, const V& value) {
        auto it = map_.find(key);
        if (it != map_.end()) {
            // Update existing: move to front, update value
            it->second->second = value;
            list_.splice(list_.begin(), list_, it->second);
            return;
        }
        // Evict LRU if at capacity
        if (map_.size() >= capacity_) {
            auto& back = list_.back();
            map_.erase(back.first);
            list_.pop_back();
        }
        list_.emplace_front(key, value);
        map_[key] = list_.begin();
    }

    /// Evict a specific key. Returns true if it existed.
    bool evict(const K& key) {
        auto it = map_.find(key);
        if (it == map_.end()) return false;
        list_.erase(it->second);
        map_.erase(it);
        return true;
    }

    /// Check if a key exists (does NOT affect recency).
    bool contains(const K& key) const {
        return map_.find(key) != map_.end();
    }

    /// Current number of entries.
    size_t size() const { return map_.size(); }

    /// Maximum capacity.
    size_t capacity() const { return capacity_; }

    /// Remove all entries and reset stats.
    void clear() {
        list_.clear();
        map_.clear();
        hits_ = 0;
        misses_ = 0;
    }

    /// Hit rate = hits / (hits + misses). Returns 0.0 if no accesses.
    double hit_rate() const {
        uint64_t total = hits_ + misses_;
        if (total == 0) return 0.0;
        return static_cast<double>(hits_) / static_cast<double>(total);
    }

    uint64_t hits() const { return hits_; }
    uint64_t misses() const { return misses_; }

private:
    size_t capacity_;
    uint64_t hits_;
    uint64_t misses_;

    // List: front = most recently used, back = least recently used
    // Each entry is (key, value)
    std::list<std::pair<K, V>> list_;
    // Map: key -> iterator into list_
    std::unordered_map<K, typename std::list<std::pair<K, V>>::iterator> map_;
};

} // namespace tundra
