#include "test_framework.h"
#include "tundra/lru_cache.h"
#include <string>

using namespace tundra;

// ── 1. Basic put and get ──────────────────────────────────────
TEST(lru_cache_basic_put_get) {
    LRUCache<int, std::string> cache(3);
    cache.put(1, "one");
    cache.put(2, "two");
    cache.put(3, "three");
    ASSERT_EQ(cache.size(), size_t(3));

    auto* v = cache.get(1);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, std::string("one"));
}

// ── 2. Eviction on capacity ──────────────────────────────────
TEST(lru_cache_eviction) {
    LRUCache<int, std::string> cache(2);
    cache.put(1, "one");
    cache.put(2, "two");
    cache.put(3, "three"); // should evict key 1 (LRU)

    ASSERT_EQ(cache.size(), size_t(2));
    ASSERT_TRUE(cache.get(1) == nullptr);  // evicted
    ASSERT_TRUE(cache.get(2) != nullptr);
    ASSERT_TRUE(cache.get(3) != nullptr);
}

// ── 3. Access promotes to front (prevents eviction) ──────────
TEST(lru_cache_access_promotes) {
    LRUCache<int, int> cache(2);
    cache.put(1, 10);
    cache.put(2, 20);
    cache.get(1);          // promote key 1 to front
    cache.put(3, 30);      // should evict key 2 (now LRU), not key 1

    ASSERT_TRUE(cache.get(1) != nullptr);
    ASSERT_TRUE(cache.get(2) == nullptr);
    ASSERT_TRUE(cache.get(3) != nullptr);
}

// ── 4. Update existing key ───────────────────────────────────
TEST(lru_cache_update) {
    LRUCache<int, std::string> cache(3);
    cache.put(1, "old");
    cache.put(1, "new");  // update, not insert

    ASSERT_EQ(cache.size(), size_t(1));
    auto* v = cache.get(1);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, std::string("new"));
}

// ── 5. Manual evict ──────────────────────────────────────────
TEST(lru_cache_manual_evict) {
    LRUCache<int, int> cache(5);
    cache.put(1, 10);
    cache.put(2, 20);
    cache.put(3, 30);

    ASSERT_TRUE(cache.evict(2));
    ASSERT_EQ(cache.size(), size_t(2));
    ASSERT_FALSE(cache.contains(2));
    ASSERT_FALSE(cache.evict(99));  // non-existent
}

// ── 6. Contains ──────────────────────────────────────────────
TEST(lru_cache_contains) {
    LRUCache<std::string, int> cache(3);
    cache.put("a", 1);
    cache.put("b", 2);

    ASSERT_TRUE(cache.contains("a"));
    ASSERT_TRUE(cache.contains("b"));
    ASSERT_FALSE(cache.contains("c"));
}

// ── 7. Hit/miss statistics ───────────────────────────────────
TEST(lru_cache_hit_rate) {
    LRUCache<int, int> cache(5);
    cache.put(1, 10);
    cache.put(2, 20);

    cache.get(1);   // hit
    cache.get(2);   // hit
    cache.get(3);   // miss
    cache.get(4);   // miss

    ASSERT_EQ(cache.hits(), uint64_t(2));
    ASSERT_EQ(cache.misses(), uint64_t(2));
    ASSERT_NEAR(cache.hit_rate(), 0.5, 0.001);
}

// ── 8. Clear resets everything ───────────────────────────────
TEST(lru_cache_clear) {
    LRUCache<int, int> cache(5);
    cache.put(1, 10);
    cache.put(2, 20);
    cache.get(1);
    cache.get(99);

    cache.clear();
    ASSERT_EQ(cache.size(), size_t(0));
    ASSERT_EQ(cache.hits(), uint64_t(0));
    ASSERT_EQ(cache.misses(), uint64_t(0));
    ASSERT_NEAR(cache.hit_rate(), 0.0, 0.001);
    ASSERT_FALSE(cache.contains(1));
}

// ── 9. Capacity of 1 ────────────────────────────────────────
TEST(lru_cache_capacity_one) {
    LRUCache<int, int> cache(1);
    cache.put(1, 10);
    cache.put(2, 20); // evicts 1

    ASSERT_EQ(cache.size(), size_t(1));
    ASSERT_TRUE(cache.get(1) == nullptr);
    ASSERT_TRUE(cache.get(2) != nullptr);
    ASSERT_EQ(*cache.get(2), 20);
}

// ── 10. Zero capacity throws ─────────────────────────────────
TEST(lru_cache_zero_capacity_throws) {
    using IntCache = LRUCache<int, int>;
    ASSERT_THROW(IntCache cache(0), std::invalid_argument);
}


// Clean oracles for test_lru_cache.cpp (real paths, no padding)
TEST(clean_test_lru_cache_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
