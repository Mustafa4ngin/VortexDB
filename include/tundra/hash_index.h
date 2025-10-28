#pragma once
#include <vector>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>

namespace tundra {

template <typename Key, typename Value>
class HashIndex {
public:
    explicit HashIndex(size_t initial_capacity = 16)
        : capacity_(initial_capacity < 4 ? 4 : initial_capacity),
          size_(0),
          table_(capacity_) {}

    bool insert(const Key& key, const Value& value) {
        if (should_grow()) grow();
        return do_insert(key, value);
    }

    Value* find(const Key& key) {
        if (capacity_ == 0) return nullptr;
        size_t idx = index_for(key);
        for (size_t d = 0; d < capacity_; ++d) {
            Slot& s = table_[(idx + d) % capacity_];
            if (s.state == State::EMPTY) return nullptr;
            if (s.state == State::OCCUPIED && s.key == key)
                return &s.value;
        }
        return nullptr;
    }

    const Value* find(const Key& key) const {
        return const_cast<HashIndex*>(this)->find(key);
    }

    bool remove(const Key& key) {
        if (capacity_ == 0) return false;
        size_t idx = index_for(key);
        for (size_t d = 0; d < capacity_; ++d) {
            Slot& s = table_[(idx + d) % capacity_];
            if (s.state == State::EMPTY) return false;
            if (s.state == State::OCCUPIED && s.key == key) {
                s.state = State::TOMBSTONE;
                size_--;
                return true;
            }
        }
        return false;
    }

    bool contains(const Key& key) const { return find(key) != nullptr; }
    size_t size() const { return size_; }
    size_t capacity() const { return capacity_; }

    double load_factor() const {
        return capacity_ > 0
            ? static_cast<double>(size_) / static_cast<double>(capacity_)
            : 0.0;
    }

    void clear() {
        for (auto& s : table_) s.state = State::EMPTY;
        size_ = 0;
    }

private:
    enum class State : uint8_t { EMPTY, OCCUPIED, TOMBSTONE };

    struct Slot {
        Key key{};
        Value value{};
        State state = State::EMPTY;
        size_t probe_dist = 0;
    };

    size_t capacity_;
    size_t size_;
    std::vector<Slot> table_;

    static constexpr double MAX_LOAD = 0.7;

    size_t index_for(const Key& key) const {
        return std::hash<Key>{}(key) % capacity_;
    }

    bool should_grow() const {
        return static_cast<double>(size_ + 1) >
               static_cast<double>(capacity_) * MAX_LOAD;
    }

    void grow() { rehash(capacity_ * 2); }

    bool do_insert(const Key& key, const Value& value) {
        size_t idx = index_for(key);

        // Duplicate check — scan past tombstones, stop at EMPTY
        for (size_t d = 0; d < capacity_; ++d) {
            const Slot& s = table_[(idx + d) % capacity_];
            if (s.state == State::EMPTY) break;
            if (s.state == State::OCCUPIED && s.key == key) return false;
        }

        // Robin Hood insert
        Key   k    = key;
        Value v    = value;
        size_t dist = 0;

        for (size_t d = 0; d < capacity_; ++d) {
            size_t i = (idx + d) % capacity_;

            if (table_[i].state != State::OCCUPIED) {
                table_[i].key        = std::move(k);
                table_[i].value      = std::move(v);
                table_[i].state      = State::OCCUPIED;
                table_[i].probe_dist = dist;
                size_++;
                return true;
            }

            // Swap with richer (shorter probe) resident
            if (table_[i].probe_dist < dist) {
                std::swap(k,    table_[i].key);
                std::swap(v,    table_[i].value);
                std::swap(dist, table_[i].probe_dist);
            }

            dist++;
        }
        return false; // should not happen with proper load factor
    }

    void rehash(size_t new_cap) {
        std::vector<Slot> old = std::move(table_);
        capacity_ = new_cap;
        table_ = std::vector<Slot>(capacity_);
        size_ = 0;

        for (auto& s : old) {
            if (s.state == State::OCCUPIED)
                do_insert(std::move(s.key), std::move(s.value));
        }
    }
};

} // namespace tundra
