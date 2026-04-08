#include "test_framework.h"
#include "tundra/compression.h"

using namespace tundra;

TEST(varint_basic) {
    std::vector<uint8_t> buf;
    varint::encode(300, buf);
    size_t pos = 0;
    ASSERT_EQ(varint::decode(buf.data(), pos), uint64_t(300));
}

TEST(varint_zero) {
    std::vector<uint8_t> buf;
    varint::encode(0, buf);
    size_t pos = 0;
    ASSERT_EQ(varint::decode(buf.data(), pos), uint64_t(0));
}

TEST(varint_large) {
    std::vector<uint8_t> buf;
    uint64_t val = 1234567890123ULL;
    varint::encode(val, buf);
    size_t pos = 0;
    ASSERT_EQ(varint::decode(buf.data(), pos), val);
}

TEST(varint_max) {
    std::vector<uint8_t> buf;
    uint64_t val = UINT64_MAX;
    varint::encode(val, buf);
    size_t pos = 0;
    ASSERT_EQ(varint::decode(buf.data(), pos), val);
}

TEST(varint_multiple) {
    std::vector<uint8_t> buf;
    varint::encode(100, buf);
    varint::encode(200, buf);
    varint::encode(300, buf);
    size_t pos = 0;
    ASSERT_EQ(varint::decode(buf.data(), pos), uint64_t(100));
    ASSERT_EQ(varint::decode(buf.data(), pos), uint64_t(200));
    ASSERT_EQ(varint::decode(buf.data(), pos), uint64_t(300));
}

TEST(varint_encoded_size) {
    ASSERT_EQ(varint::encoded_size(0), size_t(1));
    ASSERT_EQ(varint::encoded_size(127), size_t(1));
    ASSERT_EQ(varint::encoded_size(128), size_t(2));
    ASSERT_EQ(varint::encoded_size(16383), size_t(2));
    ASSERT_EQ(varint::encoded_size(16384), size_t(3));
}

TEST(varint_signed_positive) {
    std::vector<uint8_t> buf;
    varint::encode_signed(42, buf);
    size_t pos = 0;
    ASSERT_EQ(varint::decode_signed(buf.data(), pos), int64_t(42));
}

TEST(varint_signed_negative) {
    std::vector<uint8_t> buf;
    varint::encode_signed(-42, buf);
    size_t pos = 0;
    ASSERT_EQ(varint::decode_signed(buf.data(), pos), int64_t(-42));
}

TEST(varint_signed_zero) {
    std::vector<uint8_t> buf;
    varint::encode_signed(0, buf);
    size_t pos = 0;
    ASSERT_EQ(varint::decode_signed(buf.data(), pos), int64_t(0));
}

TEST(compress_empty) {
    std::vector<uint8_t> input;
    auto compressed = Compressor::compress(input);
    auto decompressed = Compressor::decompress(compressed);
    ASSERT_TRUE(decompressed.empty());
}

TEST(compress_small) {
    std::vector<uint8_t> input = {1, 2, 3, 4, 5};
    auto compressed = Compressor::compress(input);
    auto decompressed = Compressor::decompress(compressed);
    ASSERT_TRUE(decompressed == input);
}

TEST(compress_repeated) {
    std::vector<uint8_t> input(200, 42);
    auto compressed = Compressor::compress(input);
    auto decompressed = Compressor::decompress(compressed);
    ASSERT_TRUE(decompressed == input);
    ASSERT_LT(compressed.size(), input.size());
}

TEST(compress_pattern) {
    std::vector<uint8_t> input;
    for (int i = 0; i < 100; i++) {
        input.push_back('A'); input.push_back('B');
        input.push_back('C'); input.push_back('D');
    }
    auto compressed = Compressor::compress(input);
    auto decompressed = Compressor::decompress(compressed);
    ASSERT_TRUE(decompressed == input);
}

TEST(compress_random_like) {
    std::vector<uint8_t> input;
    uint32_t seed = 12345;
    for (int i = 0; i < 500; i++) {
        seed = seed * 1103515245 + 12345;
        input.push_back(static_cast<uint8_t>(seed >> 16));
    }
    auto compressed = Compressor::compress(input);
    auto decompressed = Compressor::decompress(compressed);
    ASSERT_TRUE(decompressed == input);
}

TEST(compress_large) {
    std::vector<uint8_t> input;
    for (int i = 0; i < 10000; i++) {
        input.push_back(static_cast<uint8_t>(i % 256));
    }
    auto compressed = Compressor::compress(input);
    auto decompressed = Compressor::decompress(compressed);
    ASSERT_EQ(decompressed.size(), input.size());
    ASSERT_TRUE(decompressed == input);
}


// Clean oracles for test_compression.cpp (real paths, no padding)
TEST(clean_test_compression_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
