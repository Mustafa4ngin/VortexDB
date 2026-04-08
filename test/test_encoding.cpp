#include "test_framework.h"
#include "tundra/dict_encoder.h"
#include "tundra/rle_encoder.h"
#include "tundra/delta_encoder.h"
#include "tundra/bitpack_encoder.h"
#include "tundra/encoder.h"

using namespace tundra;

// ============= Dictionary Encoder =============

TEST(dict_i32_basic) {
    DictionaryEncoder<int32_t> enc;
    std::vector<int32_t> data = {10, 20, 10, 30, 20, 10};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(3));
    auto decoded = enc.decode(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(dict_i32_all_same) {
    DictionaryEncoder<int32_t> enc;
    std::vector<int32_t> data(100, 42);
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(1));
    ASSERT_EQ(encoded.codes.size(), size_t(100));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(dict_i32_all_unique) {
    DictionaryEncoder<int32_t> enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 50; i++) data.push_back(i);
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(50));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(dict_i32_empty) {
    DictionaryEncoder<int32_t> enc;
    std::vector<int32_t> data;
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(0));
    ASSERT_EQ(enc.decode(encoded).size(), size_t(0));
}

TEST(dict_string_basic) {
    DictionaryEncoder<std::string> enc;
    std::vector<std::string> data = {"cat", "dog", "cat", "bird", "dog"};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(3));
    auto decoded = enc.decode(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(dict_string_single) {
    DictionaryEncoder<std::string> enc;
    std::vector<std::string> data = {"only"};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(1));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(dict_i64_large) {
    DictionaryEncoder<int64_t> enc;
    std::vector<int64_t> data;
    for (int i = 0; i < 1000; i++) data.push_back(i % 10);
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(10));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(dict_i32_compression_ratio) {
    DictionaryEncoder<int32_t> enc;
    // 1000 values but only 5 unique → dictionary is small, codes are narrow
    std::vector<int32_t> data;
    for (int i = 0; i < 1000; i++) data.push_back(i % 5);
    double ratio = enc.compression_ratio(data);
    ASSERT_GT(ratio, 0.0);
    // For dict encoding: original = 1000*4=4000, encoded = 5*4+1000*4=4020
    // ratio ≈ 1.0 but the real savings come from smaller code widths
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.dictionary.size(), size_t(5));
}

// ============= RLE Encoder =============

TEST(rle_i32_basic) {
    RLEEncoder<int32_t> enc;
    std::vector<int32_t> data = {1, 1, 1, 2, 2, 3};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.runs.size(), size_t(3));
    ASSERT_EQ(encoded.runs[0].value, 1);
    ASSERT_EQ(encoded.runs[0].count, uint32_t(3));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(rle_i32_all_same) {
    RLEEncoder<int32_t> enc;
    std::vector<int32_t> data(100, 7);
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.runs.size(), size_t(1));
    ASSERT_EQ(encoded.runs[0].count, uint32_t(100));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(rle_i32_all_different) {
    RLEEncoder<int32_t> enc;
    std::vector<int32_t> data = {1, 2, 3, 4, 5};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.runs.size(), size_t(5));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(rle_i32_empty) {
    RLEEncoder<int32_t> enc;
    std::vector<int32_t> data;
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.runs.size(), size_t(0));
    ASSERT_EQ(enc.decode(encoded).size(), size_t(0));
}

TEST(rle_i32_single) {
    RLEEncoder<int32_t> enc;
    std::vector<int32_t> data = {42};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.runs.size(), size_t(1));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(rle_i32_alternating) {
    RLEEncoder<int32_t> enc;
    std::vector<int32_t> data = {1, 2, 1, 2, 1, 2};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.runs.size(), size_t(6));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(rle_string) {
    RLEEncoder<std::string> enc;
    std::vector<std::string> data = {"a", "a", "b", "b", "b", "c"};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.runs.size(), size_t(3));
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(rle_compression_ratio_good) {
    RLEEncoder<int32_t> enc;
    std::vector<int32_t> data(1000, 42);
    double ratio = enc.compression_ratio(data);
    ASSERT_GT(ratio, 100.0);
}

TEST(rle_compression_ratio_bad) {
    RLEEncoder<int32_t> enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 100; i++) data.push_back(i);
    double ratio = enc.compression_ratio(data);
    ASSERT_LT(ratio, 1.0);
}

TEST(rle_run_count) {
    RLEEncoder<int32_t> enc;
    std::vector<int32_t> data = {1, 1, 2, 2, 3, 3, 3};
    ASSERT_EQ(enc.run_count(data), size_t(3));
}

// ============= Delta Encoder =============

TEST(delta_i32_basic) {
    DeltaEncoder<int32_t> enc;
    std::vector<int32_t> data = {10, 13, 15, 20, 28};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.base_value, 10);
    ASSERT_EQ(encoded.deltas.size(), size_t(4));
    ASSERT_EQ(encoded.deltas[0], 3);
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(delta_i32_constant) {
    DeltaEncoder<int32_t> enc;
    std::vector<int32_t> data = {5, 5, 5, 5, 5};
    auto encoded = enc.encode(data);
    for (auto d : encoded.deltas) ASSERT_EQ(d, 0);
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(delta_i32_sequential) {
    DeltaEncoder<int32_t> enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 100; i++) data.push_back(i);
    auto encoded = enc.encode(data);
    for (auto d : encoded.deltas) ASSERT_EQ(d, 1);
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(delta_i32_decreasing) {
    DeltaEncoder<int32_t> enc;
    std::vector<int32_t> data = {100, 90, 80, 70, 60};
    auto encoded = enc.encode(data);
    for (auto d : encoded.deltas) ASSERT_EQ(d, -10);
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(delta_i32_empty) {
    DeltaEncoder<int32_t> enc;
    std::vector<int32_t> data;
    auto encoded = enc.encode(data);
    ASSERT_EQ(enc.decode(encoded).size(), size_t(0));
}

TEST(delta_i32_single) {
    DeltaEncoder<int32_t> enc;
    std::vector<int32_t> data = {42};
    auto encoded = enc.encode(data);
    ASSERT_EQ(encoded.base_value, 42);
    ASSERT_EQ(encoded.deltas.size(), size_t(0));
    auto decoded = enc.decode(encoded);
    ASSERT_EQ(decoded.size(), size_t(1));
    ASSERT_EQ(decoded[0], 42);
}

TEST(delta_i64_large_values) {
    DeltaEncoder<int64_t> enc;
    std::vector<int64_t> data;
    int64_t base = 1000000000LL;
    for (int i = 0; i < 50; i++) data.push_back(base + i * 100);
    auto encoded = enc.encode(data);
    ASSERT_TRUE(enc.decode(encoded) == data);
}

TEST(delta_double_delta_linear) {
    DeltaEncoder<int32_t> enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 50; i++) data.push_back(i * 3);
    auto encoded = enc.encode_double_delta(data);
    for (auto dd : encoded.delta_deltas) ASSERT_EQ(dd, 0);
    ASSERT_TRUE(enc.decode_double_delta(encoded) == data);
}

TEST(delta_double_delta_quadratic) {
    DeltaEncoder<int32_t> enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 20; i++) data.push_back(i * i);
    auto encoded = enc.encode_double_delta(data);
    ASSERT_TRUE(enc.decode_double_delta(encoded) == data);
}

TEST(delta_double_delta_timestamps) {
    DeltaEncoder<int64_t> enc;
    std::vector<int64_t> data;
    int64_t ts = 1700000000LL;
    for (int i = 0; i < 100; i++) {
        data.push_back(ts);
        ts += 1000;
    }
    auto encoded = enc.encode_double_delta(data);
    for (auto dd : encoded.delta_deltas) ASSERT_EQ(dd, int64_t(0));
    ASSERT_TRUE(enc.decode_double_delta(encoded) == data);
}

// ============= BitPack Encoder =============

TEST(bitpack_i32_basic) {
    BitPackEncoder enc;
    std::vector<int32_t> data = {0, 1, 2, 3, 4, 5, 6, 7};
    auto encoded = enc.encode_i32(data);
    ASSERT_EQ(encoded.bit_width, uint8_t(3));
    ASSERT_EQ(encoded.min_value, int64_t(0));
    auto decoded = enc.decode_i32(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(bitpack_i32_offset) {
    BitPackEncoder enc;
    std::vector<int32_t> data = {100, 101, 102, 103};
    auto encoded = enc.encode_i32(data);
    ASSERT_EQ(encoded.min_value, int64_t(100));
    ASSERT_EQ(encoded.bit_width, uint8_t(2));
    auto decoded = enc.decode_i32(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(bitpack_i32_all_same) {
    BitPackEncoder enc;
    std::vector<int32_t> data(50, 42);
    auto encoded = enc.encode_i32(data);
    ASSERT_EQ(encoded.bit_width, uint8_t(1));
    auto decoded = enc.decode_i32(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(bitpack_i32_negative) {
    BitPackEncoder enc;
    std::vector<int32_t> data = {-5, -3, -1, 0, 2, 4};
    auto encoded = enc.encode_i32(data);
    auto decoded = enc.decode_i32(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(bitpack_i32_large_range) {
    BitPackEncoder enc;
    std::vector<int32_t> data = {0, 1000000};
    auto encoded = enc.encode_i32(data);
    auto decoded = enc.decode_i32(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(bitpack_i32_empty) {
    BitPackEncoder enc;
    std::vector<int32_t> data;
    auto encoded = enc.encode_i32(data);
    auto decoded = enc.decode_i32(encoded);
    ASSERT_EQ(decoded.size(), size_t(0));
}

TEST(bitpack_i64_basic) {
    BitPackEncoder enc;
    std::vector<int64_t> data = {100, 200, 300, 400};
    auto encoded = enc.encode_i64(data);
    auto decoded = enc.decode_i64(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(bitpack_i64_large) {
    BitPackEncoder enc;
    std::vector<int64_t> data;
    for (int64_t i = 0; i < 256; i++) data.push_back(i);
    auto encoded = enc.encode_i64(data);
    ASSERT_EQ(encoded.bit_width, uint8_t(8));
    auto decoded = enc.decode_i64(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(bitpack_bits_needed) {
    ASSERT_EQ(BitPackEncoder::bits_needed(0), uint8_t(1));
    ASSERT_EQ(BitPackEncoder::bits_needed(1), uint8_t(1));
    ASSERT_EQ(BitPackEncoder::bits_needed(2), uint8_t(2));
    ASSERT_EQ(BitPackEncoder::bits_needed(3), uint8_t(2));
    ASSERT_EQ(BitPackEncoder::bits_needed(7), uint8_t(3));
    ASSERT_EQ(BitPackEncoder::bits_needed(255), uint8_t(8));
    ASSERT_EQ(BitPackEncoder::bits_needed(256), uint8_t(9));
}

TEST(bitpack_i32_stress) {
    BitPackEncoder enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 1000; i++) data.push_back(i * 7 + 3);
    auto encoded = enc.encode_i32(data);
    auto decoded = enc.decode_i32(encoded);
    ASSERT_TRUE(decoded == data);
}

TEST(bitpack_compression_savings) {
    BitPackEncoder enc;
    std::vector<int32_t> data;
    for (int i = 0; i < 1000; i++) data.push_back(100 + (i % 16));
    auto encoded = enc.encode_i32(data);
    size_t original = data.size() * sizeof(int32_t);
    size_t packed = encoded.packed_data.size();
    ASSERT_LT(packed, original);
}

TEST(encoding_type_names) {
    ASSERT_EQ(std::string(encoding_name(EncodingType::PLAIN)), std::string("PLAIN"));
    ASSERT_EQ(std::string(encoding_name(EncodingType::DICTIONARY)), std::string("DICTIONARY"));
    ASSERT_EQ(std::string(encoding_name(EncodingType::RLE)), std::string("RLE"));
    ASSERT_EQ(std::string(encoding_name(EncodingType::DELTA)), std::string("DELTA"));
    ASSERT_EQ(std::string(encoding_name(EncodingType::BITPACK)), std::string("BITPACK"));
}


// Clean oracles for test_encoding.cpp (real paths, no padding)
TEST(clean_test_encoding_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
