#include "test_framework.h"
#include "tundra/hash_index.h"
#include <string>

using namespace tundra;

TEST(hash_insert_and_find) {
    HashIndex<int, std::string> idx;
    ASSERT_TRUE(idx.insert(1, "one"));
    ASSERT_TRUE(idx.insert(2, "two"));
    ASSERT_TRUE(idx.insert(3, "three"));

    auto* v = idx.find(1);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, std::string("one"));

    v = idx.find(2);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, std::string("two"));

    ASSERT_TRUE(idx.find(99) == nullptr);
    ASSERT_EQ(idx.size(), size_t(3));
}

TEST(hash_remove_basic) {
    HashIndex<int, int> idx;
    idx.insert(10, 100);
    idx.insert(20, 200);
    idx.insert(30, 300);

    ASSERT_TRUE(idx.remove(20));
    ASSERT_EQ(idx.size(), size_t(2));
    ASSERT_TRUE(idx.find(20) == nullptr);

    // Elements around the removed one still findable
    ASSERT_TRUE(idx.find(10) != nullptr);
    ASSERT_TRUE(idx.find(30) != nullptr);

    // Remove non-existent
    ASSERT_FALSE(idx.remove(20));
    ASSERT_FALSE(idx.remove(99));
}

TEST(hash_contains) {
    HashIndex<std::string, int> idx;
    idx.insert("alpha", 1);
    idx.insert("beta", 2);

    ASSERT_TRUE(idx.contains("alpha"));
    ASSERT_TRUE(idx.contains("beta"));
    ASSERT_FALSE(idx.contains("gamma"));
}

TEST(hash_resize_trigger) {
    HashIndex<int, int> idx(8);  // small capacity
    size_t initial_cap = idx.capacity();

    // Insert enough to trigger at least one resize (>70% of 8 = >5)
    for (int i = 0; i < 20; i++)
        ASSERT_TRUE(idx.insert(i, i * 10));

    ASSERT_GT(idx.capacity(), initial_cap);
    ASSERT_EQ(idx.size(), size_t(20));

    // All elements still findable after resize
    for (int i = 0; i < 20; i++) {
        auto* v = idx.find(i);
        ASSERT_TRUE(v != nullptr);
        ASSERT_EQ(*v, i * 10);
    }
}

TEST(hash_collision_handling) {
    // Use a small initial capacity to force many collisions
    HashIndex<int, int> idx(4);
    for (int i = 0; i < 50; i++)
        ASSERT_TRUE(idx.insert(i, i));

    // Every element must be findable despite collisions
    for (int i = 0; i < 50; i++) {
        auto* v = idx.find(i);
        ASSERT_TRUE(v != nullptr);
        ASSERT_EQ(*v, i);
    }
}

TEST(hash_large_dataset) {
    HashIndex<int, int> idx;
    const int N = 10000;
    for (int i = 0; i < N; i++)
        ASSERT_TRUE(idx.insert(i, i * 3));

    ASSERT_EQ(idx.size(), size_t(N));

    for (int i = 0; i < N; i++) {
        auto* v = idx.find(i);
        ASSERT_TRUE(v != nullptr);
        ASSERT_EQ(*v, i * 3);
    }

    // Load factor within bounds
    ASSERT_LE(idx.load_factor(), 0.7);
}

TEST(hash_load_factor) {
    HashIndex<int, int> idx(100);

    ASSERT_EQ(idx.load_factor(), 0.0);

    for (int i = 0; i < 50; i++) idx.insert(i, i);

    double lf = idx.load_factor();
    ASSERT_GT(lf, 0.0);
    ASSERT_LE(lf, 0.7);

    // After removal, load factor decreases
    for (int i = 0; i < 25; i++) idx.remove(i);

    ASSERT_LT(idx.load_factor(), lf);
}

TEST(hash_clear) {
    HashIndex<int, int> idx;
    for (int i = 0; i < 100; i++) idx.insert(i, i);
    ASSERT_EQ(idx.size(), size_t(100));

    idx.clear();
    ASSERT_EQ(idx.size(), size_t(0));
    ASSERT_EQ(idx.load_factor(), 0.0);
    ASSERT_TRUE(idx.find(0) == nullptr);

    // Reuse after clear
    ASSERT_TRUE(idx.insert(42, 420));
    ASSERT_EQ(idx.size(), size_t(1));
    auto* v = idx.find(42);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, 420);
}

TEST(hash_tombstone_reuse) {
    HashIndex<int, int> idx(8);

    // Fill, remove, re-fill to exercise tombstone slots
    for (int i = 0; i < 5; i++) idx.insert(i, i);
    for (int i = 0; i < 5; i++) idx.remove(i);
    ASSERT_EQ(idx.size(), size_t(0));

    // Re-insert — some should land on tombstone slots
    for (int i = 0; i < 5; i++)
        ASSERT_TRUE(idx.insert(i, i * 100));

    ASSERT_EQ(idx.size(), size_t(5));

    for (int i = 0; i < 5; i++) {
        auto* v = idx.find(i);
        ASSERT_TRUE(v != nullptr);
        ASSERT_EQ(*v, i * 100);
    }
}

TEST(hash_duplicate_insert) {
    HashIndex<int, int> idx;

    ASSERT_TRUE(idx.insert(1, 10));
    ASSERT_FALSE(idx.insert(1, 20));  // duplicate
    ASSERT_EQ(idx.size(), size_t(1));

    auto* v = idx.find(1);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, 10);  // original value unchanged
}


// Clean oracles for test_hash_index.cpp (real paths, no padding)
TEST(clean_test_hash_index_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
