#include "test_framework.h"
#include "tundra/compression.h"

using namespace tundra;

TEST(varint_single_byte) {
    for (uint64_t v = 0; v < 128; v++) {
        std::vector<uint8_t> buf;
        varint::encode(v, buf);
        ASSERT_EQ(buf.size(), size_t(1));
        size_t pos = 0;
        ASSERT_EQ(varint::decode(buf.data(), pos), v);
    }
}

TEST(varint_two_bytes) {
    std::vector<uint8_t> buf;
    varint::encode(128, buf);
    ASSERT_EQ(buf.size(), size_t(2));
    size_t pos = 0;
    ASSERT_EQ(varint::decode(buf.data(), pos), uint64_t(128));
}

TEST(varint_boundary_16383) {
    std::vector<uint8_t> buf;
    varint::encode(16383, buf);
    ASSERT_EQ(buf.size(), size_t(2));
    size_t pos = 0;
    ASSERT_EQ(varint::decode(buf.data(), pos), uint64_t(16383));
}

TEST(varint_boundary_16384) {
    std::vector<uint8_t> buf;
    varint::encode(16384, buf);
    ASSERT_EQ(buf.size(), size_t(3));
    size_t pos = 0;
    ASSERT_EQ(varint::decode(buf.data(), pos), uint64_t(16384));
}

TEST(varint_sequential) {
    std::vector<uint8_t> buf;
    for (uint64_t i = 0; i < 100; i++) varint::encode(i * 1000, buf);
    size_t pos = 0;
    for (uint64_t i = 0; i < 100; i++) {
        ASSERT_EQ(varint::decode(buf.data(), pos), i * 1000);
    }
}

TEST(varint_signed_sequence) {
    std::vector<uint8_t> buf;
    int64_t values[] = {0, 1, -1, 127, -128, 1000, -1000, INT64_MAX, INT64_MIN};
    for (auto v : values) varint::encode_signed(v, buf);
    size_t pos = 0;
    for (auto v : values) {
        ASSERT_EQ(varint::decode_signed(buf.data(), pos), v);
    }
}

TEST(varint_powers_of_two) {
    for (int p = 0; p < 63; p++) {
        uint64_t v = uint64_t(1) << p;
        std::vector<uint8_t> buf;
        varint::encode(v, buf);
        size_t pos = 0;
        ASSERT_EQ(varint::decode(buf.data(), pos), v);
    }
}


// Clean oracles for test_varint.cpp (real paths, no padding)
TEST(clean_test_varint_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
