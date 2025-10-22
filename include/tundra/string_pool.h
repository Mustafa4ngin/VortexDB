#pragma once
#include "tundra/arena.h"
#include <string>
#include <unordered_map>

namespace tundra {

class StringPool {
public:
    explicit StringPool(size_t arena_block_size = 8192)
        : arena_(arena_block_size) {}

    const char* intern(const std::string& s) {
        auto it = index_.find(s);
        if (it != index_.end()) return it->second;
        char* p = arena_.allocate_string(s.c_str(), s.size());
        // Use arena-allocated string as key to avoid extra copy
        index_.emplace(std::string(p, s.size()), p);
        return p;
    }

    const char* find(const std::string& s) const {
        auto it = index_.find(s);
        return (it != index_.end()) ? it->second : nullptr;
    }

    size_t size() const { return index_.size(); }
    size_t memory_usage() const { return arena_.memory_usage(); }

    void clear() {
        index_.clear();
        arena_.reset();
    }

private:
    Arena arena_;
    std::unordered_map<std::string, const char*> index_;
};

} // namespace tundra
