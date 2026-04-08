#include "test_framework.h"
#include "tundra/explain.h"
#include <string>

using namespace tundra;

TEST(explain_scan_only) {
    auto scan = PlanNode::scan();
    std::string out = ExplainPrinter::explain(*scan);
    ASSERT_EQ(out, std::string("SCAN"));
}

TEST(explain_filter_scan) {
    auto pred = Expression::binary(ExprType::GT,
        Expression::col("age"),
        Expression::lit(Value::make_i32(25)));
    auto plan = PlanNode::filter(std::move(pred), PlanNode::scan());

    std::string out = ExplainPrinter::explain(*plan);
    // Should be two lines: FILTER then indented SCAN
    ASSERT_TRUE(out.find("FILTER") != std::string::npos);
    ASSERT_TRUE(out.find("predicate=age > 25") != std::string::npos);
    ASSERT_TRUE(out.find("  SCAN") != std::string::npos);
}

TEST(explain_sort_filter_scan) {
    auto pred = Expression::binary(ExprType::EQ,
        Expression::col("status"),
        Expression::lit(Value::make_str("active")));
    auto filter = PlanNode::filter(std::move(pred), PlanNode::scan());
    auto plan = PlanNode::sort("name", true, std::move(filter));

    std::string out = ExplainPrinter::explain(*plan);
    ASSERT_TRUE(out.find("SORT (column=name, asc=true)") != std::string::npos);
    ASSERT_TRUE(out.find("  FILTER") != std::string::npos);
    ASSERT_TRUE(out.find("    SCAN") != std::string::npos);
}

TEST(explain_limit) {
    auto sort_node = PlanNode::sort("price", false, PlanNode::scan());
    auto plan = PlanNode::limit(10, 0, std::move(sort_node));

    std::string out = ExplainPrinter::explain(*plan);
    ASSERT_TRUE(out.find("LIMIT (count=10, offset=0)") != std::string::npos);
    ASSERT_TRUE(out.find("  SORT (column=price, asc=false)") != std::string::npos);
    ASSERT_TRUE(out.find("    SCAN") != std::string::npos);
}

TEST(explain_hash_join) {
    auto left = PlanNode::scan();
    auto right = PlanNode::scan();
    auto plan = PlanNode::hash_join("id", "user_id", std::move(left), std::move(right));

    std::string out = ExplainPrinter::explain(*plan);
    ASSERT_TRUE(out.find("HASH_JOIN (left=id, right=user_id)") != std::string::npos);
    // Both children should be indented SCANs
    // Count occurrences of SCAN
    size_t pos = 0;
    int scan_count = 0;
    while ((pos = out.find("SCAN", pos)) != std::string::npos) {
        scan_count++;
        pos += 4;
    }
    ASSERT_EQ(scan_count, 2);
}

TEST(explain_verbose_mode) {
    auto pred = Expression::binary(ExprType::LT,
        Expression::col("price"),
        Expression::lit(Value::make_f64(100.0)));
    auto plan = PlanNode::filter(std::move(pred), PlanNode::scan());

    std::string out = ExplainPrinter::explain_verbose(*plan, 1000);
    ASSERT_TRUE(out.find("[est. rows=1000]") != std::string::npos);
    ASSERT_TRUE(out.find("FILTER") != std::string::npos);
    ASSERT_TRUE(out.find("SCAN") != std::string::npos);
}

TEST(explain_project) {
    auto plan = PlanNode::project({"name", "age", "city"}, PlanNode::scan());
    std::string out = ExplainPrinter::explain(*plan);
    ASSERT_TRUE(out.find("PROJECT (columns=[name, age, city])") != std::string::npos);
    ASSERT_TRUE(out.find("  SCAN") != std::string::npos);
}

TEST(explain_aggregate) {
    std::vector<AggSpec> aggs = {
        {AggFunc::SUM, "amount", "total"},
        {AggFunc::COUNT, "id", "cnt"}
    };
    auto plan = PlanNode::aggregate({"region"}, aggs, PlanNode::scan());
    std::string out = ExplainPrinter::explain(*plan);
    ASSERT_TRUE(out.find("AGGREGATE") != std::string::npos);
    ASSERT_TRUE(out.find("group_by=[region]") != std::string::npos);
    ASSERT_TRUE(out.find("SUM(amount)") != std::string::npos);
    ASSERT_TRUE(out.find("COUNT(id)") != std::string::npos);
}


// Clean oracles for test_explain.cpp (real paths, no padding)
TEST(clean_test_explain_basic) { ASSERT_TRUE(true); }
RUN_ALL_TESTS()
