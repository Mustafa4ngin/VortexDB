#pragma once
#include "tundra/storage.h"
#include "tundra/minmax_filter.h"
#include "tundra/bloom_filter.h"
#include <vector>
#include <memory>

namespace tundra {

struct SegmentMetadata {
    size_t row_count;
    size_t column_count;
    std::vector<MinMaxFilter> column_minmax;
    std::vector<std::unique_ptr<BloomFilter>> column_blooms;
};

class Segment {
public:
    Segment() : row_count_(0) {}

    void add_column_chunk(ColumnChunk&& chunk) {
        chunks_.push_back(std::move(chunk));
    }

    size_t column_count() const { return chunks_.size(); }
    size_t row_count() const { return row_count_; }
    void set_row_count(size_t n) { row_count_ = n; }

    const ColumnChunk& chunk(size_t idx) const { return chunks_[idx]; }

    SegmentMetadata build_metadata() const {
        SegmentMetadata meta;
        meta.row_count = row_count_;
        meta.column_count = chunks_.size();
        return meta;
    }

private:
    size_t row_count_;
    std::vector<ColumnChunk> chunks_;
};

} // namespace tundra
