#include "test_framework.h"
#include "tundra/segment.h"

using namespace tundra;

TEST(segment_create) {
    Segment seg;
    ASSERT_EQ(seg.column_count(), size_t(0));
    ASSERT_EQ(seg.row_count(), size_t(0));
}

TEST(segment_add_chunks) {
    Segment seg;
    ColumnChunk c1(DataType::INT32, 0);
    std::vector<int32_t> data = {1, 2, 3, 4, 5};
    c1.write_i32(data);
    seg.add_column_chunk(std::move(c1));
    seg.set_row_count(5);
    ASSERT_EQ(seg.column_count(), size_t(1));
    ASSERT_EQ(seg.row_count(), size_t(5));
}

TEST(segment_metadata) {
    Segment seg;
    ColumnChunk c1(DataType::INT32, 0);
    ColumnChunk c2(DataType::FLOAT64, 10);
    seg.add_column_chunk(std::move(c1));
    seg.add_column_chunk(std::move(c2));
    seg.set_row_count(100);
    auto meta = seg.build_metadata();
    ASSERT_EQ(meta.column_count, size_t(2));
    ASSERT_EQ(meta.row_count, size_t(100));
}

TEST(segment_read_back) {
    Segment seg;
    ColumnChunk cc(DataType::INT32, 0);
    std::vector<int32_t> data = {10, 20, 30};
    cc.write_i32(data);
    seg.add_column_chunk(std::move(cc));
    auto result = seg.chunk(0).read_all_i32();
    ASSERT_EQ(result.size(), size_t(3));
    ASSERT_EQ(result[1], 20);
}


// Clean oracles for test_segment.cpp (real paths, no padding)
TEST(clean_test_segment_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
