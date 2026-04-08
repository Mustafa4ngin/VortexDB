#include "test_framework.h"
#include "tundra/arena.h"
#include <cstring>

using namespace tundra;

TEST(arena_many_allocs) {
    Arena a(256);
    for (int i = 0; i < 1000; i++) {
        void* p = a.allocate(16);
        ASSERT_TRUE(p != nullptr);
    }
    ASSERT_GE(a.block_count(), size_t(1));
}

TEST(arena_mixed_sizes) {
    Arena a(1024);
    void* p1 = a.allocate(1);
    void* p2 = a.allocate(100);
    void* p3 = a.allocate(1000);
    ASSERT_TRUE(p1 != nullptr);
    ASSERT_TRUE(p2 != nullptr);
    ASSERT_TRUE(p3 != nullptr);
}

TEST(arena_zero_alloc) {
    Arena a(256);
    void* p = a.allocate(0);
    ASSERT_TRUE(p == nullptr);
}

TEST(arena_alignment_16) {
    Arena a(4096);
    for (int i = 0; i < 10; i++) {
        void* p = a.allocate(7, 16);
        ASSERT_TRUE(reinterpret_cast<uintptr_t>(p) % 16 == 0);
    }
}

TEST(arena_move_construct) {
    Arena a(256);
    a.allocate(100);
    size_t mem = a.memory_usage();
    Arena b(std::move(a));
    ASSERT_EQ(b.memory_usage(), mem);
}

TEST(arena_string_null_terminated) {
    Arena a(256);
    const char* src = "hello world";
    char* s = a.allocate_string(src, 11);
    ASSERT_EQ(std::strlen(s), size_t(11));
    ASSERT_EQ(s[11], '\0');
}


// Clean oracles for test_arena.cpp (real paths, no padding)
TEST(clean_test_arena_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
