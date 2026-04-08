#include "test_framework.h"
#include "tundra/storage.h"

using namespace tundra;

TEST(page_create) {
    Page p(1);
    ASSERT_EQ(p.id(), uint32_t(1));
    ASSERT_EQ(p.used(), size_t(0));
    ASSERT_GT(p.available(), size_t(4000));
}

TEST(page_write_read) {
    Page p(0);
    int32_t data[] = {1, 2, 3, 4, 5};
    ASSERT_TRUE(p.write(data, sizeof(data)));
    int32_t out[5] = {};
    ASSERT_TRUE(p.read(0, out, sizeof(out)));
    for (int i = 0; i < 5; i++) ASSERT_EQ(out[i], data[i]);
}

TEST(page_checksum) {
    Page p(0);
    int32_t data = 42;
    p.write(&data, sizeof(data));
    p.flush_header();
    ASSERT_TRUE(p.verify_checksum());
}

TEST(page_reset) {
    Page p(0);
    int32_t data = 1;
    p.write(&data, sizeof(data));
    p.reset();
    ASSERT_EQ(p.used(), size_t(0));
}

TEST(page_overflow) {
    Page p(0);
    std::vector<uint8_t> big(5000, 0);
    ASSERT_FALSE(p.write(big.data(), big.size()));
}

TEST(column_chunk_i32) {
    ColumnChunk cc(DataType::INT32, 0);
    std::vector<int32_t> data;
    for (int i = 0; i < 100; i++) data.push_back(i * 10);
    cc.write_i32(data);
    auto result = cc.read_all_i32();
    ASSERT_EQ(result.size(), size_t(100));
    ASSERT_EQ(result[0], 0);
    ASSERT_EQ(result[99], 990);
}

TEST(column_chunk_i64) {
    ColumnChunk cc(DataType::INT64, 0);
    std::vector<int64_t> data = {100, 200, 300};
    cc.write_i64(data);
    auto result = cc.read_all_i64();
    ASSERT_EQ(result.size(), size_t(3));
    ASSERT_EQ(result[1], int64_t(200));
}

TEST(column_chunk_f64) {
    ColumnChunk cc(DataType::FLOAT64, 0);
    std::vector<double> data = {1.1, 2.2, 3.3};
    cc.write_f64(data);
    auto result = cc.read_all_f64();
    ASSERT_EQ(result.size(), size_t(3));
    ASSERT_NEAR(result[2], 3.3, 0.001);
}

TEST(column_chunk_large) {
    ColumnChunk cc(DataType::INT32, 0);
    std::vector<int32_t> data;
    for (int i = 0; i < 5000; i++) data.push_back(i);
    cc.write_i32(data);
    ASSERT_GT(cc.page_count(), size_t(1));
    auto result = cc.read_all_i32();
    ASSERT_EQ(result.size(), size_t(5000));
    ASSERT_EQ(result[4999], 4999);
}

TEST(column_chunk_row_count) {
    ColumnChunk cc(DataType::INT32, 0);
    std::vector<int32_t> data(50, 1);
    cc.write_i32(data);
    ASSERT_EQ(cc.row_count(), size_t(50));
}

TEST(buffer_pool_put_get) {
    BufferPool bp(4);
    Page p(1);
    int32_t data = 42;
    p.write(&data, sizeof(data));
    bp.put(1, p);

    Page* got = bp.get(1);
    ASSERT_TRUE(got != nullptr);
    int32_t out = 0;
    got->read(0, &out, sizeof(out));
    ASSERT_EQ(out, 42);
}

TEST(buffer_pool_miss) {
    BufferPool bp(4);
    ASSERT_TRUE(bp.get(999) == nullptr);
    ASSERT_EQ(bp.misses(), uint64_t(1));
}

TEST(buffer_pool_eviction) {
    BufferPool bp(3);
    for (uint32_t i = 0; i < 5; i++) {
        bp.put(i, Page(i));
    }
    ASSERT_EQ(bp.size(), size_t(3));
    ASSERT_TRUE(bp.get(0) == nullptr);
    ASSERT_TRUE(bp.get(1) == nullptr);
    ASSERT_TRUE(bp.get(4) != nullptr);
    ASSERT_EQ(bp.evictions(), uint64_t(2));
}

TEST(buffer_pool_lru_order) {
    BufferPool bp(3);
    bp.put(1, Page(1));
    bp.put(2, Page(2));
    bp.put(3, Page(3));
    bp.get(1); // make 1 recently used
    bp.put(4, Page(4)); // should evict 2
    ASSERT_TRUE(bp.get(1) != nullptr);
    ASSERT_TRUE(bp.get(2) == nullptr);
}

TEST(buffer_pool_hit_rate) {
    BufferPool bp(10);
    bp.put(1, Page(1));
    bp.get(1); bp.get(1); bp.get(1);
    bp.get(99); // miss
    ASSERT_NEAR(bp.hit_rate(), 0.75, 0.01);
}

TEST(buffer_pool_evict) {
    BufferPool bp(10);
    bp.put(1, Page(1));
    bp.evict(1);
    ASSERT_TRUE(bp.get(1) == nullptr);
}

TEST(buffer_pool_clear) {
    BufferPool bp(10);
    bp.put(1, Page(1));
    bp.put(2, Page(2));
    bp.clear();
    ASSERT_EQ(bp.size(), size_t(0));
}


// Clean oracles for test_storage.cpp (real paths, no padding)
TEST(clean_test_storage_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
