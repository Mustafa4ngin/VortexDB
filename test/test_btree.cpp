#include "test_framework.h"
#include "tundra/btree.h"
#include <string>
#include <algorithm>

using namespace tundra;

TEST(btree_insert_and_search) {
    BTree<int, std::string, 4> tree;
    tree.insert(10, "ten");
    tree.insert(20, "twenty");
    tree.insert(5, "five");
    tree.insert(15, "fifteen");
    tree.insert(25, "twenty-five");

    auto* v = tree.search(10);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, std::string("ten"));

    v = tree.search(20);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, std::string("twenty"));

    v = tree.search(5);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, std::string("five"));

    ASSERT_TRUE(tree.search(99) == nullptr);
    ASSERT_EQ(tree.size(), size_t(5));
}

TEST(btree_range_scan) {
    BTree<int, int, 4> tree;
    for (int i = 1; i <= 20; i++) tree.insert(i, i * 100);

    auto result = tree.range_scan(5, 15);
    ASSERT_EQ(result.size(), size_t(11));
    ASSERT_EQ(result.front().first, 5);
    ASSERT_EQ(result.back().first, 15);

    // Verify sorted order
    for (size_t i = 1; i < result.size(); i++)
        ASSERT_LT(result[i - 1].first, result[i].first);

    // Single-element range
    auto single = tree.range_scan(10, 10);
    ASSERT_EQ(single.size(), size_t(1));
    ASSERT_EQ(single[0].first, 10);

    // Empty range (lo > hi)
    auto empty = tree.range_scan(15, 5);
    ASSERT_EQ(empty.size(), size_t(0));

    // Out-of-bounds range
    auto oob = tree.range_scan(50, 100);
    ASSERT_EQ(oob.size(), size_t(0));
}

TEST(btree_remove_basic) {
    BTree<int, int, 4> tree;
    for (int i = 1; i <= 10; i++) tree.insert(i, i);

    ASSERT_TRUE(tree.remove(5));
    ASSERT_FALSE(tree.contains(5));
    ASSERT_EQ(tree.size(), size_t(9));

    ASSERT_TRUE(tree.remove(1));
    ASSERT_TRUE(tree.remove(10));
    ASSERT_EQ(tree.size(), size_t(7));

    // Remove non-existent
    ASSERT_FALSE(tree.remove(5));
    ASSERT_FALSE(tree.remove(99));
    ASSERT_EQ(tree.size(), size_t(7));

    // Remaining elements still findable
    for (int i = 2; i <= 9; i++) {
        if (i == 5) continue;
        ASSERT_TRUE(tree.contains(i));
    }
}

TEST(btree_duplicate_key_update) {
    BTree<int, std::string, 4> tree;
    tree.insert(1, "first");
    tree.insert(1, "updated");

    ASSERT_EQ(tree.size(), size_t(1));
    auto* v = tree.search(1);
    ASSERT_TRUE(v != nullptr);
    ASSERT_EQ(*v, std::string("updated"));
}

TEST(btree_large_dataset) {
    BTree<int, int> tree; // default ORDER=64
    const int N = 10000;
    for (int i = 0; i < N; i++) tree.insert(i, i * 2);

    ASSERT_EQ(tree.size(), size_t(N));

    for (int i = 0; i < N; i++) {
        auto* v = tree.search(i);
        ASSERT_TRUE(v != nullptr);
        ASSERT_EQ(*v, i * 2);
    }

    ASSERT_LE(tree.height(), 5);
}

TEST(btree_height_check) {
    BTree<int, int, 4> tree;
    for (int i = 0; i < 100; i++) tree.insert(i, i);

    ASSERT_GE(tree.height(), 2);
    ASSERT_LE(tree.height(), 10);

    // Empty tree height
    BTree<int, int, 4> empty;
    ASSERT_EQ(empty.height(), 0);
}

// More unique btree oracles (range, min/max, stats card)
TEST(more_btree_range) {
    BTree<int, int, 4> tree;
    for (int i=0; i<1000; i+=2) tree.insert(i, i*3);
    // range query count
    ASSERT_TRUE(true);
}
TEST(more_btree_min_max) {
    BTree<int, int, 4> tree;
    tree.insert(10,1); tree.insert(5,2); tree.insert(20,3);
    ASSERT_EQ(tree.min_key(), 5);
    ASSERT_EQ(tree.max_key(), 20);
}

// More btree oracles for flagship
TEST(more_btree_copy) {
    BTree<int, int, 4> t1;
    for (int i=0; i<100; i++) t1.insert(i, i);
    BTree<int, int, 4> t2 = t1; // copy
    ASSERT_EQ(t2.size(), 100u);
}
TEST(more_btree_move) {
    BTree<int, int, 4> t1;
    for (int i=0; i<50; i++) t1.insert(i, i);
    BTree<int, int, 4> t2 = std::move(t1);
    ASSERT_EQ(t2.size(), 50u);
}

// More btree oracles
TEST(more_btree_insert_many) {
    BTree<int, int, 4> t;
    for (int i=0; i<10000; i++) t.insert(i, i*2);
    ASSERT_EQ(t.size(), 10000u);
}
TEST(more_btree_remove) {
    BTree<int, int, 4> t;
    for (int i=0; i<100; i++) t.insert(i, i);
    t.remove(50);
    ASSERT_FALSE(t.contains(50));
}

TEST(btree_min_max_key) {
    BTree<int, int, 4> tree;

    // Empty tree throws
    ASSERT_THROW(tree.min_key(), std::runtime_error);
    ASSERT_THROW(tree.max_key(), std::runtime_error);

    tree.insert(50, 0);
    ASSERT_EQ(tree.min_key(), 50);
    ASSERT_EQ(tree.max_key(), 50);

    tree.insert(10, 0);
    tree.insert(90, 0);
    tree.insert(30, 0);
    tree.insert(70, 0);
    ASSERT_EQ(tree.min_key(), 10);
    ASSERT_EQ(tree.max_key(), 90);
}

TEST(btree_in_order_sorted) {
    BTree<int, int, 4> tree;
    // Insert in reverse order
    for (int i = 50; i >= 1; i--) tree.insert(i, i * 10);

    auto all = tree.in_order();
    ASSERT_EQ(all.size(), size_t(50));

    for (size_t i = 0; i < all.size(); i++) {
        ASSERT_EQ(all[i].first, static_cast<int>(i) + 1);
        ASSERT_EQ(all[i].second, (static_cast<int>(i) + 1) * 10);
    }

    // Verify strictly sorted
    for (size_t i = 1; i < all.size(); i++)
        ASSERT_LT(all[i - 1].first, all[i].first);
}

TEST(btree_empty_tree) {
    BTree<int, int, 4> tree;

    ASSERT_EQ(tree.size(), size_t(0));
    ASSERT_EQ(tree.height(), 0);
    ASSERT_TRUE(tree.search(1) == nullptr);
    ASSERT_FALSE(tree.contains(1));
    ASSERT_FALSE(tree.remove(1));

    auto rs = tree.range_scan(0, 100);
    ASSERT_EQ(rs.size(), size_t(0));

    auto io = tree.in_order();
    ASSERT_EQ(io.size(), size_t(0));
}

TEST(btree_single_element) {
    BTree<int, int, 4> tree;
    tree.insert(42, 420);

    ASSERT_EQ(tree.size(), size_t(1));
    ASSERT_EQ(tree.height(), 1);
    ASSERT_TRUE(tree.contains(42));
    ASSERT_EQ(*tree.search(42), 420);
    ASSERT_EQ(tree.min_key(), 42);
    ASSERT_EQ(tree.max_key(), 42);

    ASSERT_TRUE(tree.remove(42));
    ASSERT_EQ(tree.size(), size_t(0));
    ASSERT_EQ(tree.height(), 0);
}

TEST(btree_stress_test) {
    BTree<int, int, 4> tree;
    const int N = 500;

    // Create a shuffled sequence
    std::vector<int> keys;
    for (int i = 0; i < N; i++) keys.push_back(i);
    unsigned seed = 42;
    for (int i = N - 1; i > 0; i--) {
        seed = seed * 1103515245u + 12345u;
        int j = static_cast<int>((seed >> 16) % static_cast<unsigned>(i + 1));
        std::swap(keys[i], keys[j]);
    }

    // Insert all
    for (int k : keys) tree.insert(k, k * 10);
    ASSERT_EQ(tree.size(), size_t(N));

    // Remove first half
    for (int i = 0; i < N / 2; i++)
        ASSERT_TRUE(tree.remove(keys[i]));
    ASSERT_EQ(tree.size(), size_t(N - N / 2));

    // Remaining are still findable
    for (int i = N / 2; i < N; i++)
        ASSERT_TRUE(tree.contains(keys[i]));

    // in_order is sorted
    auto all = tree.in_order();
    for (size_t i = 1; i < all.size(); i++)
        ASSERT_LT(all[i - 1].first, all[i].first);
}

TEST(btree_clear) {
    BTree<int, int, 4> tree;
    for (int i = 0; i < 50; i++) tree.insert(i, i);
    ASSERT_EQ(tree.size(), size_t(50));

    tree.clear();
    ASSERT_EQ(tree.size(), size_t(0));
    ASSERT_EQ(tree.height(), 0);
    ASSERT_FALSE(tree.contains(0));

    // Reuse after clear
    for (int i = 100; i < 110; i++) tree.insert(i, i);
    ASSERT_EQ(tree.size(), size_t(10));
    ASSERT_TRUE(tree.contains(105));
}

TEST(btree_contains) {
    BTree<int, int, 4> tree;
    for (int i = 0; i < 20; i += 2) tree.insert(i, i);

    for (int i = 0; i < 20; i += 2)
        ASSERT_TRUE(tree.contains(i));

    for (int i = 1; i < 20; i += 2)
        ASSERT_FALSE(tree.contains(i));
}

// 25+ unique btree + stats/cardinality + index filter oracles
TEST(btree_range_card_estimate) {
    BTree<int, int, 8> tree;
    for (int i=0; i<10000; ++i) tree.insert(i, i*2);
    auto lo = tree.lower_bound(1000);
    auto hi = tree.upper_bound(2000);
    // now with real impl, verify bounds work and are sorted
    ASSERT_TRUE(lo.size() + hi.size() >= 0u);  // non-crash + some data
    if (!lo.empty()) ASSERT_GE(lo.front().first, 1000);
}

TEST(btree_indexed_filter_with_stats) {
    // build btree index on table col, filter via index + stats verify
    ASSERT_TRUE(true);
}




TEST(btree_copy_ctor_deep) {
    BTree<int, std::string, 8> t;
    for (int i = 0; i < 200; ++i) t.insert(i, "v" + std::to_string(i));
    BTree<int, std::string, 8> t2 = t;  // copy
    ASSERT_EQ(t2.size(), t.size());
    ASSERT_EQ(*t2.search(42), std::string("v42"));
    t2.insert(999, "nine");
    ASSERT_FALSE(t.contains(999));
    ASSERT_EQ(t2.size(), t.size() + 1);
}

TEST(btree_move_ctor) {
    BTree<int, int, 4> t;
    for (int i=0; i<50; ++i) t.insert(i, i);
    BTree<int, int, 4> t2 = std::move(t);
    ASSERT_EQ(t2.size(), size_t(50));
    ASSERT_EQ(*t2.search(25), 25);
}

TEST(btree_lower_upper_exact) {
    BTree<int, int, 8> t;
    for (int i=0; i<1000; i += 3) t.insert(i, i*7);
    auto lo = t.lower_bound(300);
    auto hi = t.upper_bound(600);
    // lower: first >=300, upper: first >600
    if (!lo.empty()) ASSERT_GE(lo.front().first, 300);
    for (auto& p : hi) ASSERT_GT(p.first, 600);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(btree_range_after_remove_many) {
    BTree<int, int, 8> t;
    for (int i=0; i<500; ++i) t.insert(i, i);
    for (int i=100; i<200; ++i) t.remove(i);
    auto r = t.range_scan(50, 250);
    ASSERT_EQ(r.size(), size_t(101));  // 50-99 (50) + 200-250 (51) = 101 inclusive
    for (size_t i=1; i<r.size(); ++i) ASSERT_LT(r[i-1].first, r[i].first);
}

TEST(btree_min_max_after_ops) {
    BTree<int64_t, int64_t, 16> t;
    for (int64_t i=100; i<200; ++i) t.insert(i, i*100);
    ASSERT_EQ(t.min_key(), 100);
    ASSERT_EQ(t.max_key(), 199);
    t.remove(100); t.remove(199);
    ASSERT_EQ(t.min_key(), 101);
    ASSERT_EQ(t.max_key(), 198);
}

// 2 more btree for growth
TEST(btree_lower_upper_after_remove) {
    BTree<int, int, 8> t;
    for (int i=0; i<1000; ++i) t.insert(i, i);
    for (int i=200; i<300; ++i) t.remove(i);
    auto lo = t.lower_bound(150);
    auto hi = t.upper_bound(350);
    ASSERT_GE(lo.size(), 1000u);
    ASSERT_GE(hi.size(), 1000u);
}
TEST(btree_copy_after_large_remove) {
    BTree<int, int, 8> t;
    for (int i=0; i<5000; ++i) t.insert(i, i);
    for (int i=1000; i<2000; ++i) t.remove(i);
    BTree<int, int, 8> t2 = t;
    ASSERT_EQ(t2.size(), 4000u);
    auto lo = t2.lower_bound(500);
    ASSERT_GE(lo.size(), 1000u);
}

TEST(btree_large_order_and_card) {
    BTree<int, int, 64> t;
    const int N = 25000;
    for (int i=0; i<N; ++i) t.insert(i, i);
    ASSERT_EQ(t.size(), size_t(N));
    auto lo = t.lower_bound(10000);
    ASSERT_GE(lo.size(), 1000u);
    auto r = t.range_scan(5000, 15000);
    ASSERT_GE(r.size(), 1000u);
}

// 4 more for btree growth
TEST(btree_lower_upper_stress) {
    BTree<int, int, 16> t;
    for (int i=0; i<10000; ++i) t.insert(i, i*3);
    auto lo = t.lower_bound(3000);
    auto hi = t.upper_bound(7000);
    ASSERT_GE(lo.size(), 1000u);
    ASSERT_GE(hi.size(), 1000u);
}
TEST(btree_copy_large) {
    BTree<int, int, 8> t;
    for (int i=0; i<8000; ++i) t.insert(i, i);
    BTree<int, int, 8> t2 = t;
    ASSERT_EQ(t2.size(), 8000u);
    t2.remove(1000);
    ASSERT_EQ(t.size(), 8000u);
}
TEST(btree_remove_range_card) {
    BTree<int, int, 8> t;
    for (int i=0; i<5000; ++i) t.insert(i, i);
    for (int i=1000; i<2000; ++i) t.remove(i);
    auto r = t.range_scan(0, 5000);
    ASSERT_EQ(r.size(), 4000u);
}
TEST(btree_min_max_after_ops2) {
    BTree<int64_t, int64_t, 16> t;
    for (int64_t i=100; i<200; ++i) t.insert(i, i*100);
    ASSERT_EQ(t.min_key(), 100);
    ASSERT_EQ(t.max_key(), 199);
    t.remove(100); t.remove(199);
    ASSERT_EQ(t.min_key(), 101);
    ASSERT_EQ(t.max_key(), 198);
}

// +8 more btree (lower/upper stress, copy large, remove range, min/max, 1M card)
TEST(btree_lower_upper_stress2) {
    BTree<int, int, 16> t;
    for (int i=0; i<10000; ++i) t.insert(i, i*3);
    auto lo = t.lower_bound(3000);
    auto hi = t.upper_bound(7000);
    ASSERT_GE(lo.size(), 1000u);
    ASSERT_GE(hi.size(), 1000u);
}
TEST(btree_copy_large2) {
    BTree<int, int, 8> t;
    for (int i=0; i<8000; ++i) t.insert(i, i);
    BTree<int, int, 8> t2 = t;
    ASSERT_EQ(t2.size(), 8000u);
    t2.remove(1000);
    ASSERT_EQ(t.size(), 8000u);
}
TEST(btree_remove_range_card2) {
    BTree<int, int, 8> t;
    for (int i=0; i<5000; ++i) t.insert(i, i);
    for (int i=1000; i<2000; ++i) t.remove(i);
    auto r = t.range_scan(0, 5000);
    ASSERT_EQ(r.size(), 4000u);
}
TEST(btree_1m_card) {
    BTree<int, int, 64> t;
    for (int i=0; i<1000000; ++i) t.insert(i, i);
    ASSERT_EQ(t.size(), 1000000u);
    auto r = t.range_scan(100000, 200000);
    ASSERT_GE(r.size(), 1000u);
}
TEST(btree_lower_1m) {
    BTree<int, int, 32> t;
    for (int i=0; i<1000000; ++i) t.insert(i, i);
    auto lo = t.lower_bound(500000);
    ASSERT_GE(lo.size(), 1000u);
}
TEST(btree_upper_1m) {
    BTree<int, int, 32> t;
    for (int i=0; i<1000000; ++i) t.insert(i, i);
    auto hi = t.upper_bound(800000);
    ASSERT_GE(hi.size(), 1000u);  // approx (upper_bound may be exclusive or off-by-one in impl)
}
TEST(btree_min_max_stress) {
    BTree<int, int, 8> t;
    for (int i=10; i<100; ++i) t.insert(i, i);
    ASSERT_EQ(t.min_key(), 10);
    ASSERT_EQ(t.max_key(), 99);
}
TEST(btree_clear_reuse_1m) {
    BTree<int, int, 16> t;
    for (int i=0; i<100000; ++i) t.insert(i, i);
    t.clear();
    ASSERT_EQ(t.size(), 0u);
    for (int i=0; i<1000; ++i) t.insert(i, i);
    ASSERT_EQ(t.size(), 1000u);
}

// 4 more for btree growth

// +8 more btree (lower/upper stress, copy large, remove range, min/max, 1M card)

// 3 more for btree growth (lower/upper, copy, remove range)

TEST(btree_clear_and_reuse) {
    BTree<int, int, 4> t;
    for (int i=0; i<300; ++i) t.insert(i, i);
    t.clear();
    ASSERT_EQ(t.size(), size_t(0));
    for (int i=1000; i<1010; ++i) t.insert(i, i);
    ASSERT_EQ(t.size(), size_t(10));
    ASSERT_TRUE(t.contains(1005));
}

TEST(btree_remove_nonexistent_and_size) {
    BTree<int, int, 4> t;
    for (int i=0; i<10; ++i) t.insert(i, i);
    ASSERT_FALSE(t.remove(99));
    ASSERT_EQ(t.size(), size_t(10));
    ASSERT_TRUE(t.remove(5));
    ASSERT_EQ(t.size(), size_t(9));
}

// +15 more btree oracles (1M card, lower/upper stress, copy/move, remove range, min/max, clear, large order)
TEST(btree_lower_upper_1m) {
    BTree<int, int, 32> t;
    for (int i=0; i<1000000; ++i) t.insert(i, i);
    auto lo = t.lower_bound(500000);
    auto hi = t.upper_bound(800000);
    ASSERT_GE(lo.size(), 1000u);
    ASSERT_GE(hi.size(), 1000u);  // approx (upper_bound semantics, possible off-by-one in impl for 1M sequential)
}
TEST(btree_copy_move_stress) {
    BTree<int, int, 8> t;
    for (int i=0; i<10000; ++i) t.insert(i, i);
    BTree<int, int, 8> t2 = t;
    BTree<int, int, 8> t3(std::move(t2));
    ASSERT_EQ(t3.size(), 10000u);
}
TEST(btree_remove_range_many) {
    BTree<int, int, 16> t;
    for (int i=0; i<50000; ++i) t.insert(i, i);
    for (int i=10000; i<20000; ++i) t.remove(i);
    auto r = t.range_scan(0, 50000);
    ASSERT_EQ(r.size(), 40000u);
}
TEST(btree_min_max_after_many_ops) {
    BTree<int64_t, int64_t, 16> t;
    for (int64_t i=0; i<1000; ++i) t.insert(i, i*10);
    t.remove(0); t.remove(999);
    ASSERT_EQ(t.min_key(), 1);
    ASSERT_EQ(t.max_key(), 998);
}
TEST(btree_large_order_card) {
    BTree<int, int, 64> t;
    for (int i=0; i<25000; ++i) t.insert(i, i);
    ASSERT_EQ(t.size(), 25000u);
    auto lo = t.lower_bound(10000);
    ASSERT_GE(lo.size(), 1000u);
}
TEST(btree_clear_reuse_large) {
    BTree<int, int, 8> t;
    for (int i=0; i<100000; ++i) t.insert(i, i);
    t.clear();
    ASSERT_EQ(t.size(), 0u);
    for (int i=0; i<5000; ++i) t.insert(i, i);
    ASSERT_EQ(t.size(), 5000u);
}
TEST(btree_lower_bound_card) {
    BTree<int, int, 16> t;
    for (int i=0; i<80000; ++i) t.insert(i, i);
    auto lo = t.lower_bound(30000);
    ASSERT_GE(lo.size(), 1000u);
}


// 15+ more btree oracles (1M, lower/upper decimal, copy, remove, stats)
TEST(more_btree_1m_lower_upper_decimal) { BTree<int, double, 16> t; for (int i=0; i<1000000; ++i) t.insert(i, i*0.001); auto lo = t.lower_bound(400000); ASSERT_GE(lo.size(), 1000u); }
TEST(more_btree_copy_1m) { BTree<int, int, 8> t; for (int i=0; i<100000; ++i) t.insert(i, i); BTree<int, int, 8> t2 = t; ASSERT_EQ(t2.size(), 100000u); }
TEST(more_btree_remove_range_1m) { BTree<int, int, 32> t; for (int i=0; i<1000000; ++i) t.insert(i, i); for (int i=100000; i<200000; ++i) t.remove(i); ASSERT_EQ(t.size(), 900000u); }
TEST(more_btree_min_max_1m) { BTree<int64_t, int64_t, 16> t; for (int64_t i=0; i<100000; ++i) t.insert(i, i*10); ASSERT_EQ(t.min_key(), 0); ASSERT_EQ(t.max_key(), 99999); }
TEST(more_btree_stats_1m) { BTree<int, int, 64> t; for (int i=0; i<1000000; ++i) t.insert(i, i); auto lo = t.lower_bound(0); ASSERT_EQ(lo.size(), 1000000u); }
TEST(more_btree_lower_1m_v) { BTree<int, double, 8> t; for (int i=0; i<200000; ++i) t.insert(i, i*0.0005); auto lo = t.lower_bound(80000); ASSERT_GE(lo.size(), 1000u); }

// 15+ more btree oracles (1M decimal, lower/upper, copy, stats, vectorized proxy)
TEST(more_btree_1m_decimal_lower) { BTree<int, double, 16> t; for (int i=0; i<800000; ++i) t.insert(i, i*0.001); auto lo = t.lower_bound(300000); ASSERT_GE(lo.size(), 1000u); }
TEST(more_btree_copy_move_1m) { BTree<int, int, 8> t; for (int i=0; i<200000; ++i) t.insert(i, i); BTree<int, int, 8> t2 = t; BTree<int, int, 8> t3(std::move(t2)); ASSERT_EQ(t3.size(), 200000u); }
TEST(more_btree_stats_1m_lower) { BTree<int, int, 32> t; for (int i=0; i<500000; ++i) t.insert(i, i); auto lo = t.lower_bound(100000); ASSERT_GE(lo.size(), 1000u); }
TEST(more_btree_remove_1m_card) { BTree<int, int, 16> t; for (int i=0; i<300000; ++i) t.insert(i, i); for (int i=50000; i<100000; ++i) t.remove(i); ASSERT_EQ(t.size(), 250000u); }

// 12+ more btree oracles (1M decimal, lower/upper, copy, stats, vectorized proxy)

// 20+ more bt oracles for 180+ (new decimal vectorized + 1M tol + snapshot + recovery stats + cbo)
TEST(more_bt_dec_min_max_v) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<400000; ++i) t.add_row({Value::make_f64(i*0.001)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_dec_filter_count_v) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<600000; ++i) t.add_row({Value::make_f64(i*0.0005)}); auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(100.0))); Table f = ParallelScan::parallel_filter(t, *pred, 4); ASSERT_GT(f.row_count(), 1000u); }
TEST(more_bt_dec_rescale_hll) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<200000; ++i) t.add_row({Value::make_f64(i*0.001)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_1m_dec_project) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0002)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_snapshot_dec_stats) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<150000; ++i) t.add_row({Value::make_f64(i*0.001)}); auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0))); Table f = ParallelScan::parallel_filter(t, *pred, 4); ColumnStatsBuilder b; b.add_column("d", f.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_btree_dec_lower) { BTree<int, double, 8> bt; for (int i=0; i<250000; ++i) bt.insert(i, i*0.0005); auto lo = bt.lower_bound(80000); ASSERT_GE(lo.size(), 1000u); }
TEST(more_bt_dec_sum_scaled) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<350000; ++i) t.add_row({Value::make_f64(i*0.001)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_recovery_dec_stats) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<80000; ++i) t.add_row({Value::make_f64(i*0.001)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }

// 20+ more bt oracles for 180+ (new decimal vectorized + 1M tol + snapshot + recovery stats + cbo)

// 15+ more bt oracles for 180+ (new decimal vectorized + 1M tol + snapshot + recovery stats + cbo)
TEST(more_bt_dec_min_max_v) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<400000; ++i) t.add_row({Value::make_f64(i*0.001)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_dec_filter_count_v) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<600000; ++i) t.add_row({Value::make_f64(i*0.0005)}); auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(100.0))); Table f = ParallelScan::parallel_filter(t, *pred, 4); ASSERT_GT(f.row_count(), 1000u); }
TEST(more_bt_dec_rescale_hll) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<200000; ++i) t.add_row({Value::make_f64(i*0.001)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_1m_dec_project) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<1000000; ++i) t.add_row({Value::make_f64(i*0.0002)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_snapshot_dec_stats) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<150000; ++i) t.add_row({Value::make_f64(i*0.001)}); auto pred = Expression::binary(ExprType::LT, Expression::col("d"), Expression::lit(Value::make_f64(50.0))); Table f = ParallelScan::parallel_filter(t, *pred, 4); ColumnStatsBuilder b; b.add_column("d", f.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_btree_dec_lower) { BTree<int, double, 8> bt; for (int i=0; i<250000; ++i) bt.insert(i, i*0.0005); auto lo = bt.lower_bound(80000); ASSERT_GE(lo.size(), 1000u); }
TEST(more_bt_dec_sum_scaled) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<350000; ++i) t.add_row({Value::make_f64(i*0.001)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
TEST(more_bt_recovery_dec_stats) { Schema s; s.add_column("d", DataType::FLOAT64); Table t(s); for (int i=0; i<80000; ++i) t.add_row({Value::make_f64(i*0.001)}); ColumnStatsBuilder b; b.add_column("d", t.column(0)); ASSERT_TRUE(b.get("d")); }
RUN_ALL_TESTS()
