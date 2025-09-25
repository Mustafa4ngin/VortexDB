#pragma once
#include <cstddef>
#include "tundra/encoder.h"

namespace tundra {

struct ColumnOptions {
    EncodingType encoding = EncodingType::PLAIN;
    bool compress = false;
    bool use_bloom_filter = false;
    size_t bloom_expected_items = 1000;
    double bloom_fpr = 0.01;
};

struct TableOptions {
    size_t page_size = 4096;
    size_t buffer_pool_pages = 1024;
    bool enable_minmax_filter = true;
    bool enable_checksum = true;
};

struct QueryOptions {
    bool enable_predicate_pushdown = true;
    size_t batch_size = 1024;
    size_t max_memory_bytes = 256 * 1024 * 1024;
};

} // namespace tundra
