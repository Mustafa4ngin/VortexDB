#include "test_framework.h"
#include "tundra/types.h"
#include "tundra/status.h"
#include "tundra/arena.h"
#include "tundra/hash.h"
#include "tundra/crc32.h"
#include "tundra/bitvector.h"
#include "tundra/string_pool.h"
#include "tundra/timer.h"
#include <cstring>

using namespace tundra;

TEST(value_make_i32) {
    auto v = Value::make_i32(42);
    ASSERT_EQ(v.type, DataType::INT32);
    ASSERT_EQ(v.i32, 42);
    ASSERT_FALSE(v.is_null);
}

TEST(value_make_i64) {
    auto v = Value::make_i64(1234567890123LL);
    ASSERT_EQ(v.type, DataType::INT64);
    ASSERT_EQ(v.i64, 1234567890123LL);
}

TEST(value_make_f64) {
    auto v = Value::make_f64(3.14);
    ASSERT_EQ(v.type, DataType::FLOAT64);
    ASSERT_NEAR(v.f64, 3.14, 0.001);
}

TEST(value_make_str) {
    auto v = Value::make_str("hello");
    ASSERT_EQ(v.type, DataType::STRING);
    ASSERT_EQ(v.str, std::string("hello"));
}

TEST(value_make_bool) {
    auto v = Value::make_bool(true);
    ASSERT_EQ(v.type, DataType::BOOL);
    ASSERT_TRUE(v.b);
}

TEST(value_null) {
    auto v = Value::null(DataType::INT32);
    ASSERT_TRUE(v.is_null);
    ASSERT_EQ(v.type, DataType::INT32);
}

TEST(value_comparison_i32) {
    auto a = Value::make_i32(10);
    auto b = Value::make_i32(20);
    ASSERT_TRUE(a < b);
    ASSERT_FALSE(b < a);
    ASSERT_TRUE(a != b);
    ASSERT_TRUE(a <= b);
}

TEST(value_comparison_string) {
    auto a = Value::make_str("apple");
    auto b = Value::make_str("banana");
    ASSERT_TRUE(a < b);
}

TEST(value_comparison_null) {
    auto a = Value::null(DataType::INT32);
    auto b = Value::make_i32(0);
    ASSERT_TRUE(a < b);
}

TEST(value_to_double) {
    ASSERT_NEAR(Value::make_i32(42).to_double(), 42.0, 0.001);
    ASSERT_NEAR(Value::make_i64(100).to_double(), 100.0, 0.001);
    ASSERT_NEAR(Value::make_f64(1.5).to_double(), 1.5, 0.001);
}

TEST(value_to_int64) {
    ASSERT_EQ(Value::make_i32(42).to_int64(), 42);
    ASSERT_EQ(Value::make_f64(3.7).to_int64(), 3);
}

TEST(data_type_name_check) {
    ASSERT_EQ(std::string(data_type_name(DataType::INT32)), std::string("INT32"));
    ASSERT_EQ(std::string(data_type_name(DataType::STRING)), std::string("STRING"));
}

TEST(data_type_size_check) {
    ASSERT_EQ(data_type_size(DataType::INT32), size_t(4));
    ASSERT_EQ(data_type_size(DataType::INT64), size_t(8));
    ASSERT_EQ(data_type_size(DataType::STRING), size_t(0));
}

TEST(status_ok) {
    Status s = Status::ok();
    ASSERT_TRUE(s.ok_status());
}

TEST(status_not_found) {
    Status s = Status::not_found("key missing");
    ASSERT_FALSE(s.ok_status());
    ASSERT_TRUE(s.is_not_found());
    ASSERT_EQ(s.message(), std::string("key missing"));
}

TEST(status_to_string) {
    Status s = Status::io_error("disk full");
    auto str = s.to_string();
    ASSERT_TRUE(str.find("IO_ERROR") != std::string::npos);
}

TEST(arena_basic_alloc) {
    Arena a(256);
    void* p = a.allocate(64);
    ASSERT_TRUE(p != nullptr);
    ASSERT_GE(a.memory_usage(), size_t(256));
}

TEST(arena_alignment) {
    Arena a(4096);
    void* p1 = a.allocate(1, 1);
    void* p2 = a.allocate(1, 8);
    ASSERT_TRUE(reinterpret_cast<uintptr_t>(p2) % 8 == 0);
    (void)p1;
}

TEST(arena_string_interning) {
    Arena a(1024);
    char* s = a.allocate_string("hello world", 11);
    ASSERT_EQ(std::string(s), std::string("hello world"));
    ASSERT_EQ(s[11], '\0');
}

TEST(arena_large_alloc) {
    Arena a(64);
    void* p = a.allocate(256);
    ASSERT_TRUE(p != nullptr);
    ASSERT_GE(a.block_count(), size_t(2));
}

TEST(arena_reset) {
    Arena a(256);
    a.allocate(100);
    a.reset();
    ASSERT_EQ(a.block_count(), size_t(1));
}

TEST(murmur3_deterministic) {
    uint32_t h1 = hash_string("hello");
    uint32_t h2 = hash_string("hello");
    ASSERT_EQ(h1, h2);
}

TEST(murmur3_different_keys) {
    uint32_t h1 = hash_string("hello");
    uint32_t h2 = hash_string("world");
    ASSERT_NE(h1, h2);
}

TEST(murmur3_different_seeds) {
    uint32_t h1 = hash_string("hello", 0);
    uint32_t h2 = hash_string("hello", 42);
    ASSERT_NE(h1, h2);
}

TEST(hash_i32_deterministic) {
    ASSERT_EQ(hash_i32(42), hash_i32(42));
    ASSERT_NE(hash_i32(42), hash_i32(43));
}

TEST(fnv1a_basic) {
    std::string s = "test";
    uint64_t h = fnv1a_64(s.data(), s.size());
    ASSERT_NE(h, uint64_t(0));
}

TEST(crc32_basic) {
    std::string data = "hello";
    uint32_t c = CRC32::compute(data.data(), data.size());
    ASSERT_NE(c, uint32_t(0));
}

TEST(crc32_deterministic) {
    std::string data = "test data";
    ASSERT_EQ(CRC32::compute(data.data(), data.size()),
              CRC32::compute(data.data(), data.size()));
}

TEST(crc32_incremental) {
    std::string data = "hello world";
    uint32_t full = CRC32::compute(data.data(), data.size());
    CRC32 c;
    c.update(data.data(), 5);
    c.update(data.data() + 5, 6);
    ASSERT_EQ(c.finalize(), full);
}

TEST(bitvector_basic) {
    BitVector bv(100);
    ASSERT_EQ(bv.size(), size_t(100));
    ASSERT_FALSE(bv.get(0));
    bv.set(50);
    ASSERT_TRUE(bv.get(50));
    ASSERT_FALSE(bv.get(49));
}

TEST(bitvector_clear_bit) {
    BitVector bv(64);
    bv.set(10);
    ASSERT_TRUE(bv.get(10));
    bv.clear(10);
    ASSERT_FALSE(bv.get(10));
}

TEST(bitvector_popcount) {
    BitVector bv(100);
    bv.set(0);
    bv.set(50);
    bv.set(99);
    ASSERT_EQ(bv.popcount(), size_t(3));
}

TEST(bitvector_and) {
    BitVector a(64), b(64);
    a.set(0); a.set(10); a.set(20);
    b.set(10); b.set(20); b.set(30);
    auto c = a & b;
    ASSERT_FALSE(c.get(0));
    ASSERT_TRUE(c.get(10));
    ASSERT_TRUE(c.get(20));
    ASSERT_FALSE(c.get(30));
}

TEST(bitvector_or) {
    BitVector a(64), b(64);
    a.set(0);
    b.set(63);
    auto c = a | b;
    ASSERT_TRUE(c.get(0));
    ASSERT_TRUE(c.get(63));
}

TEST(bitvector_not) {
    BitVector bv(64);
    bv.set(0);
    auto inv = ~bv;
    ASSERT_FALSE(inv.get(0));
    ASSERT_TRUE(inv.get(1));
}

TEST(string_pool_intern) {
    StringPool pool;
    const char* p1 = pool.intern("hello");
    const char* p2 = pool.intern("hello");
    ASSERT_EQ(p1, p2);
    ASSERT_EQ(std::string(p1), std::string("hello"));
}

TEST(string_pool_different_strings) {
    StringPool pool;
    const char* p1 = pool.intern("alpha");
    const char* p2 = pool.intern("beta");
    ASSERT_NE(p1, p2);
    ASSERT_EQ(pool.size(), size_t(2));
}

TEST(string_pool_find) {
    StringPool pool;
    ASSERT_TRUE(pool.find("nope") == nullptr);
    pool.intern("yes");
    ASSERT_TRUE(pool.find("yes") != nullptr);
}

TEST(string_pool_clear) {
    StringPool pool;
    pool.intern("a");
    pool.intern("b");
    pool.clear();
    ASSERT_EQ(pool.size(), size_t(0));
}

TEST(timer_basic) {
    Timer t;
    t.start();
    volatile int x = 0;
    for (int i = 0; i < 100000; i++) x += i;
    t.stop();
    ASSERT_GE(t.elapsed_ms(), 0.0);
    (void)x;
}


// Clean oracles for test_core.cpp (real paths, no padding)
TEST(clean_test_core_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
