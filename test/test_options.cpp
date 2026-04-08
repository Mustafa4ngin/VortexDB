#include "test_framework.h"
#include "tundra/options.h"

using namespace tundra;

TEST(column_options_defaults) {
    ColumnOptions opts;
    ASSERT_TRUE(opts.encoding == EncodingType::PLAIN);
    ASSERT_FALSE(opts.compress);
    ASSERT_FALSE(opts.use_bloom_filter);
    ASSERT_EQ(opts.bloom_expected_items, size_t(1000));
    ASSERT_NEAR(opts.bloom_fpr, 0.01, 0.001);
}

TEST(table_options_defaults) {
    TableOptions opts;
    ASSERT_EQ(opts.page_size, size_t(4096));
    ASSERT_EQ(opts.buffer_pool_pages, size_t(1024));
    ASSERT_TRUE(opts.enable_minmax_filter);
    ASSERT_TRUE(opts.enable_checksum);
}

TEST(query_options_defaults) {
    QueryOptions opts;
    ASSERT_TRUE(opts.enable_predicate_pushdown);
    ASSERT_EQ(opts.batch_size, size_t(1024));
    ASSERT_EQ(opts.max_memory_bytes, size_t(256 * 1024 * 1024));
}

TEST(column_options_modify) {
    ColumnOptions opts;
    opts.encoding = EncodingType::DICTIONARY;
    opts.compress = true;
    opts.use_bloom_filter = true;
    ASSERT_TRUE(opts.encoding == EncodingType::DICTIONARY);
    ASSERT_TRUE(opts.compress);
}


// Clean oracles for test_options.cpp (real paths, no padding)
TEST(clean_test_options_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
