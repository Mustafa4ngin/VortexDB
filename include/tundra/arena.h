#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <memory>
#include <cassert>

namespace tundra {

class Arena {
public:
    static constexpr size_t DEFAULT_BLOCK_SIZE = 4096;

    explicit Arena(size_t block_size = DEFAULT_BLOCK_SIZE);
    ~Arena();

    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    Arena(Arena&&) noexcept;
    Arena& operator=(Arena&&) noexcept;

    void* allocate(size_t bytes, size_t alignment = 8);
    char* allocate_string(const char* data, size_t len);
    void reset();
    size_t memory_usage() const;
    size_t block_count() const;

private:
    struct Block {
        std::unique_ptr<char[]> data;
        size_t size;
        size_t used;
    };

    void allocate_new_block(size_t min_size);

    std::vector<Block> blocks_;
    size_t block_size_;
    size_t total_allocated_;
};

} // namespace tundra
