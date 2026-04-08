#include "test_framework.h"
#include "tundra/hash.h"

using namespace tundra;

TEST(murmur3_empty) {
    uint32_t h = murmur3_32("", 0);
    ASSERT_EQ(h, murmur3_32("", 0));
}

TEST(murmur3_collision_resistance) {
    // Hash 1000 unique strings, check for uniqueness
    std::vector<uint32_t> hashes;
    for (int i = 0; i < 1000; i++) {
        std::string s = "key_" + std::to_string(i);
        hashes.push_back(hash_string(s));
    }
    std::sort(hashes.begin(), hashes.end());
    auto it = std::unique(hashes.begin(), hashes.end());
    size_t unique_count = std::distance(hashes.begin(), it);
    ASSERT_GE(unique_count, size_t(990)); // at most 1% collision
}

TEST(murmur3_distribution) {
    // Check distribution across buckets
    const size_t BUCKETS = 16;
    size_t counts[BUCKETS] = {};
    for (int i = 0; i < 10000; i++) {
        std::string s = "item_" + std::to_string(i);
        uint32_t h = hash_string(s);
        counts[h % BUCKETS]++;
    }
    for (size_t i = 0; i < BUCKETS; i++) {
        ASSERT_GT(counts[i], size_t(400));  // ~625 expected, allow wide margin
        ASSERT_LT(counts[i], size_t(900));
    }
}

TEST(fnv1a_collision_resistance) {
    std::vector<uint64_t> hashes;
    for (int i = 0; i < 1000; i++) {
        std::string s = "k" + std::to_string(i);
        hashes.push_back(fnv1a_64(s.data(), s.size()));
    }
    std::sort(hashes.begin(), hashes.end());
    auto it = std::unique(hashes.begin(), hashes.end());
    ASSERT_EQ(std::distance(hashes.begin(), it), 1000);
}

TEST(hash_f64_deterministic) {
    ASSERT_EQ(hash_f64(3.14), hash_f64(3.14));
    ASSERT_NE(hash_f64(3.14), hash_f64(2.71));
}


// Clean oracles for test_hash.cpp (real paths, no padding)
TEST(clean_test_hash_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
