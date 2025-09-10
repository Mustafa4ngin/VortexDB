#include "tundra/arena.h"
#include <algorithm>
#include <cstring>

namespace tundra {

Arena::Arena(size_t block_size)
    : block_size_(block_size), total_allocated_(0) {
    allocate_new_block(block_size_);
}

Arena::~Arena() = default;

Arena::Arena(Arena&& other) noexcept
    : blocks_(std::move(other.blocks_)),
      block_size_(other.block_size_),
      total_allocated_(other.total_allocated_) {
    other.total_allocated_ = 0;
}

Arena& Arena::operator=(Arena&& other) noexcept {
    if (this != &other) {
        blocks_ = std::move(other.blocks_);
        block_size_ = other.block_size_;
        total_allocated_ = other.total_allocated_;
        other.total_allocated_ = 0;
    }
    return *this;
}

void Arena::allocate_new_block(size_t min_size) {
    size_t sz = std::max(block_size_, min_size);
    Block blk;
    blk.data = std::make_unique<char[]>(sz);
    blk.size = sz;
    blk.used = 0;
    blocks_.push_back(std::move(blk));
    total_allocated_ += sz;
}

void* Arena::allocate(size_t bytes, size_t alignment) {
    if (bytes == 0) return nullptr;
    assert(alignment > 0 && (alignment & (alignment - 1)) == 0);

    Block& cur = blocks_.back();
    size_t offset = cur.used;
    size_t aligned = (offset + alignment - 1) & ~(alignment - 1);

    if (aligned + bytes <= cur.size) {
        cur.used = aligned + bytes;
        return cur.data.get() + aligned;
    }

    allocate_new_block(bytes + alignment);
    Block& fresh = blocks_.back();
    size_t a2 = (fresh.used + alignment - 1) & ~(alignment - 1);
    fresh.used = a2 + bytes;
    return fresh.data.get() + a2;
}

char* Arena::allocate_string(const char* data, size_t len) {
    char* p = static_cast<char*>(allocate(len + 1, 1));
    std::memcpy(p, data, len);
    p[len] = '\0';
    return p;
}

void Arena::reset() {
    blocks_.clear();
    total_allocated_ = 0;
    allocate_new_block(block_size_);
}

size_t Arena::memory_usage() const {
    return total_allocated_;
}

size_t Arena::block_count() const {
    return blocks_.size();
}

} // namespace tundra
