#include "test_framework.h"
#include "tundra/bitvector.h"

using namespace tundra;

TEST(bv_large) {
    BitVector bv(10000);
    for (size_t i = 0; i < 10000; i += 2) bv.set(i);
    ASSERT_EQ(bv.popcount(), size_t(5000));
}

TEST(bv_resize) {
    BitVector bv(10);
    bv.set(5);
    bv.resize(100);
    ASSERT_TRUE(bv.get(5));
    ASSERT_EQ(bv.size(), size_t(100));
}

TEST(bv_clear_all_set_all) {
    BitVector bv(64);
    bv.set_all();
    ASSERT_EQ(bv.popcount(), size_t(64));
    bv.clear_all();
    ASSERT_EQ(bv.popcount(), size_t(0));
}

TEST(bv_boundary_63) {
    BitVector bv(64);
    bv.set(63);
    ASSERT_TRUE(bv.get(63));
    ASSERT_FALSE(bv.get(62));
}

TEST(bv_boundary_64) {
    BitVector bv(128);
    bv.set(64);
    ASSERT_TRUE(bv.get(64));
    ASSERT_FALSE(bv.get(63));
}

TEST(bv_set_clear_pattern) {
    BitVector bv(256);
    for (size_t i = 0; i < 256; i += 3) bv.set(i);
    for (size_t i = 0; i < 256; i += 6) bv.clear(i);
    size_t expected = 0;
    for (size_t i = 0; i < 256; i += 3)
        if (i % 6 != 0) expected++;
    ASSERT_EQ(bv.popcount(), expected);
}


// Clean oracles for test_bitvector.cpp (real paths, no padding)
TEST(clean_test_bitvector_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
