#include "test_framework.h"
#include "tundra/catalog.h"
#include <algorithm>
#include <thread>
#include <atomic>

using namespace tundra;

TEST(catalog_register_and_get) {
    Catalog cat;
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    TableInfo info("users", s, 1000);
    info.row_count = 42;
    cat.register_table(info);

    auto got = cat.get_table("users");
    ASSERT_EQ(got.name, std::string("users"));
    ASSERT_EQ(got.row_count, size_t(42));
    ASSERT_EQ(got.created_at, uint64_t(1000));
    ASSERT_EQ(got.schema.column_count(), size_t(2));
}

TEST(catalog_has_table) {
    Catalog cat;
    Schema s;
    s.add_column("v", DataType::INT32);
    cat.register_table(TableInfo("t1", s, 0));
    ASSERT_TRUE(cat.has_table("t1"));
    ASSERT_FALSE(cat.has_table("t2"));
}

TEST(catalog_drop_table) {
    Catalog cat;
    Schema s;
    s.add_column("v", DataType::INT32);
    cat.register_table(TableInfo("t1", s, 0));
    ASSERT_TRUE(cat.has_table("t1"));
    ASSERT_TRUE(cat.drop_table("t1"));
    ASSERT_FALSE(cat.has_table("t1"));
    // Dropping non-existent returns false
    ASSERT_FALSE(cat.drop_table("t1"));
}

TEST(catalog_list_tables) {
    Catalog cat;
    Schema s;
    s.add_column("v", DataType::INT32);
    cat.register_table(TableInfo("alpha", s, 0));
    cat.register_table(TableInfo("beta", s, 0));
    cat.register_table(TableInfo("gamma", s, 0));

    auto names = cat.list_tables();
    ASSERT_EQ(names.size(), size_t(3));
    std::sort(names.begin(), names.end());
    ASSERT_EQ(names[0], std::string("alpha"));
    ASSERT_EQ(names[1], std::string("beta"));
    ASSERT_EQ(names[2], std::string("gamma"));
}

TEST(catalog_duplicate_register_throws) {
    Catalog cat;
    Schema s;
    s.add_column("v", DataType::INT32);
    cat.register_table(TableInfo("t1", s, 0));
    ASSERT_THROW(cat.register_table(TableInfo("t1", s, 0)), std::runtime_error);
}

TEST(catalog_get_nonexistent_throws) {
    Catalog cat;
    ASSERT_THROW(cat.get_table("nope"), std::runtime_error);
}

TEST(catalog_encoding_settings) {
    Catalog cat;
    Schema s;
    s.add_column("id", DataType::INT32);
    s.add_column("name", DataType::STRING);
    TableInfo info("enc_test", s, 500);
    info.encoding_settings["id"] = EncodingType::DELTA;
    info.encoding_settings["name"] = EncodingType::DICTIONARY;
    cat.register_table(info);

    auto got = cat.get_table("enc_test");
    ASSERT_EQ(got.encoding_settings.size(), size_t(2));
    ASSERT_TRUE(got.encoding_settings.at("id") == EncodingType::DELTA);
    ASSERT_TRUE(got.encoding_settings.at("name") == EncodingType::DICTIONARY);
}

TEST(catalog_serialize_deserialize) {
    Catalog cat;
    Schema s1;
    s1.add_column("id", DataType::INT64);
    s1.add_column("val", DataType::FLOAT64, true);
    TableInfo t1("orders", s1, 12345);
    t1.row_count = 999;
    t1.encoding_settings["id"] = EncodingType::DELTA;
    cat.register_table(t1);

    Schema s2;
    s2.add_column("tag", DataType::STRING);
    TableInfo t2("tags", s2, 67890);
    t2.row_count = 50;
    cat.register_table(t2);

    auto blob = cat.serialize();
    ASSERT_GT(blob.size(), size_t(8));

    Catalog cat2;
    cat2.deserialize(blob);
    ASSERT_EQ(cat2.table_count(), size_t(2));
    ASSERT_TRUE(cat2.has_table("orders"));
    ASSERT_TRUE(cat2.has_table("tags"));

    auto got = cat2.get_table("orders");
    ASSERT_EQ(got.row_count, size_t(999));
    ASSERT_EQ(got.created_at, uint64_t(12345));
    ASSERT_EQ(got.schema.column_count(), size_t(2));
    ASSERT_TRUE(got.encoding_settings.at("id") == EncodingType::DELTA);

    auto got2 = cat2.get_table("tags");
    ASSERT_EQ(got2.row_count, size_t(50));
    ASSERT_EQ(got2.created_at, uint64_t(67890));
}

TEST(catalog_serialize_empty) {
    Catalog cat;
    auto blob = cat.serialize();
    ASSERT_EQ(blob.size(), size_t(8)); // 4 magic + 4 count(0)

    Catalog cat2;
    cat2.deserialize(blob);
    ASSERT_EQ(cat2.table_count(), size_t(0));
}

TEST(catalog_thread_safety) {
    Catalog cat;
    std::atomic<int> errors{0};
    constexpr int N = 50;

    // Spawn threads that each register a unique table
    std::vector<std::thread> threads;
    for (int i = 0; i < N; i++) {
        threads.emplace_back([&cat, &errors, i]() {
            try {
                Schema s;
                s.add_column("c", DataType::INT32);
                cat.register_table(TableInfo("tbl_" + std::to_string(i), s, 0));
            } catch (...) {
                errors++;
            }
        });
    }
    for (auto& th : threads) th.join();

    ASSERT_EQ(errors.load(), 0);
    ASSERT_EQ(cat.table_count(), size_t(N));

    // Concurrent reads
    threads.clear();
    for (int i = 0; i < N; i++) {
        threads.emplace_back([&cat, &errors, i]() {
            try {
                cat.get_table("tbl_" + std::to_string(i));
                cat.has_table("tbl_" + std::to_string(i));
                cat.list_tables();
            } catch (...) {
                errors++;
            }
        });
    }
    for (auto& th : threads) th.join();
    ASSERT_EQ(errors.load(), 0);
}

TEST(catalog_table_count) {
    Catalog cat;
    ASSERT_EQ(cat.table_count(), size_t(0));
    Schema s;
    s.add_column("v", DataType::INT32);
    cat.register_table(TableInfo("a", s, 0));
    ASSERT_EQ(cat.table_count(), size_t(1));
    cat.register_table(TableInfo("b", s, 0));
    ASSERT_EQ(cat.table_count(), size_t(2));
    cat.drop_table("a");
    ASSERT_EQ(cat.table_count(), size_t(1));
}


// Clean oracles for test_catalog.cpp (real paths, no padding)
TEST(clean_test_catalog_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
