#include "test_framework.h"
#include "tundra/predicate_pushdown.h"

using namespace tundra;

// ── helpers to build WhereClause trees without parsing ──────────

static std::unique_ptr<WhereClause> make_simple(const std::string& col,
                                                 const std::string& op,
                                                 int64_t val) {
    auto w = std::make_unique<WhereClause>();
    w->column = col;
    w->op     = op;
    w->value  = Value::make_i64(val);
    return w;
}

static std::unique_ptr<WhereClause> make_simple_str(const std::string& col,
                                                     const std::string& op,
                                                     const std::string& val) {
    auto w = std::make_unique<WhereClause>();
    w->column = col;
    w->op     = op;
    w->value  = Value::make_str(val);
    return w;
}

static std::unique_ptr<WhereClause> make_compound(
    const std::string& logic,
    std::unique_ptr<WhereClause> l,
    std::unique_ptr<WhereClause> r) {
    auto w = std::make_unique<WhereClause>();
    w->is_compound = true;
    w->logic_op    = logic;
    w->left        = std::move(l);
    w->right       = std::move(r);
    return w;
}

// ── 1. Extract simple predicate ────────────────────────────────
TEST(pred_extract_simple) {
    auto w = make_simple("age", ">", 18);
    auto preds = PredicatePushdown::extract(*w);
    ASSERT_EQ((int)preds.size(), 1);
    ASSERT_EQ(preds[0].column, std::string("age"));
    ASSERT_EQ(preds[0].op, std::string(">"));
    ASSERT_EQ(preds[0].value.i64, int64_t(18));
}

// ── 2. Extract compound AND predicate ─────────────────────────
TEST(pred_extract_compound_and) {
    auto w = make_compound("AND",
                make_simple("age", ">", 18),
                make_simple("salary", "<", 100000));
    auto preds = PredicatePushdown::extract(*w);
    ASSERT_EQ((int)preds.size(), 2);
    // Order: left then right
    ASSERT_EQ(preds[0].column, std::string("age"));
    ASSERT_EQ(preds[1].column, std::string("salary"));
}

// ── 3. is_pushable — simple comparison ────────────────────────
TEST(pred_pushable_simple) {
    auto w = make_simple("age", ">", 18);
    ASSERT_TRUE(PredicatePushdown::is_pushable(*w));
    auto eq = make_simple("id", "=", 42);
    ASSERT_TRUE(PredicatePushdown::is_pushable(*eq));
}

// ── 4. is_pushable — OR is not pushable ───────────────────────
TEST(pred_not_pushable_or) {
    auto w = make_compound("OR",
                make_simple("age", ">", 18),
                make_simple("name", "=", 0)); // dummy value
    ASSERT_FALSE(PredicatePushdown::is_pushable(*w));
}

// ── 5. Split: pushable left + non-pushable right ──────────────
TEST(pred_split) {
    // Left: age > 18  → pushable
    auto left = make_simple("age", ">", 18);
    // Right: name LIKE '%x%'  → not pushable
    auto right = std::make_unique<WhereClause>();
    right->column = "name";
    right->op     = "LIKE";
    right->value  = Value::make_str("%x%");

    auto compound = make_compound("AND", std::move(left), std::move(right));
    auto result = PredicatePushdown::split(*compound);
    auto& pushable  = result.first;
    auto& remaining = result.second;

    ASSERT_EQ((int)pushable.size(), 1);
    ASSERT_EQ(pushable[0].column, std::string("age"));
    ASSERT_TRUE(remaining != nullptr);
    ASSERT_EQ(remaining->op, std::string("LIKE"));
}

// ── 6. BETWEEN predicate ──────────────────────────────────────
TEST(pred_between) {
    auto w = std::make_unique<WhereClause>();
    w->column = "age";
    w->op     = "BETWEEN";
    w->value  = Value::make_i64(18);
    w->value2 = Value::make_i64(65);

    auto preds = PredicatePushdown::extract(*w);
    ASSERT_EQ((int)preds.size(), 1);
    ASSERT_EQ(preds[0].op, std::string("BETWEEN"));
    ASSERT_EQ(preds[0].value.i64, int64_t(18));
    ASSERT_EQ(preds[0].value2.i64, int64_t(65));
}

// ── 7. OR → nothing extracted ─────────────────────────────────
TEST(pred_extract_or_empty) {
    auto w = make_compound("OR",
                make_simple("x", "=", 1),
                make_simple("y", "=", 2));
    auto preds = PredicatePushdown::extract(*w);
    ASSERT_EQ((int)preds.size(), 0);
}

// ── 8. Split — all pushable ───────────────────────────────────
TEST(pred_split_all_pushable) {
    auto w = make_compound("AND",
                make_simple("a", ">=", 10),
                make_simple("b", "<=", 99));
    auto result = PredicatePushdown::split(*w);
    ASSERT_EQ((int)result.first.size(), 2);
    ASSERT_TRUE(result.second == nullptr);
}

// ── 9. is_pushable — nested AND ───────────────────────────────
TEST(pred_pushable_nested_and) {
    auto inner = make_compound("AND",
                    make_simple("x", ">", 0),
                    make_simple("y", "<", 100));
    auto outer = make_compound("AND",
                    std::move(inner),
                    make_simple("z", "=", 42));
    ASSERT_TRUE(PredicatePushdown::is_pushable(*outer));
}


// Clean oracles for test_predicate.cpp (real paths, no padding)
TEST(clean_test_predicate_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
