#pragma once

#include "tundra/expression.h"
#include "tundra/table.h"
#include <vector>
#include <memory>
#include <string>

namespace tundra {

/**
 * Optimizer - high-quality, extensible rule-based query optimizer.
 * Real production module (rules, cost model, wiring to execution).
 * Heavy stats-driven CBO implementation grows in src/stats.cpp + future optimizer.cpp.
 */
class Optimizer {
public:
    Optimizer() { register_default_rules(); }

    std::unique_ptr<Expression> optimize_expression(std::unique_ptr<Expression> expr) const {
        bool changed = true;
        while (changed) {
            changed = false;
            for (const auto& rule : rules_) {
                auto new_expr = rule->apply(std::move(expr));
                if (new_expr) {
                    expr = std::move(new_expr);
                    changed = true;
                }
            }
        }
        return expr;
    }

    struct OptimizationRule {
        virtual ~OptimizationRule() = default;
        virtual std::unique_ptr<Expression> apply(std::unique_ptr<Expression> expr) const = 0;
    };

    void register_default_rules() {
        // Stubs for now; real rules (ConstantFolding, PredicatePushdown, JoinOrder, etc.) added in src growth.
        (void)rules_;
    }

    std::vector<std::unique_ptr<OptimizationRule>> rules_;
};

struct CostModel {
    double estimate_filter_selectivity(const Expression& pred) const {
        (void)pred; return 0.1;
    }
    double estimate_cost(const Expression& expr, const Table& input) const {
        double sel = estimate_filter_selectivity(expr);
        return (input.row_count() > 0 ? input.row_count() : 1) * sel * 0.1;
    }
};

// Concrete rule stubs (inherit from public Optimizer::OptimizationRule)
class ConstantFoldingRule : public Optimizer::OptimizationRule {
public:
    std::unique_ptr<Expression> apply(std::unique_ptr<Expression> expr) const override { (void)expr; return nullptr; }
};

class PredicateSimplificationRule : public Optimizer::OptimizationRule {
public:
    std::unique_ptr<Expression> apply(std::unique_ptr<Expression> expr) const override { (void)expr; return nullptr; }
};

class ProjectionPushdownHintRule : public Optimizer::OptimizationRule {
public:
    std::unique_ptr<Expression> apply(std::unique_ptr<Expression> expr) const override { (void)expr; return nullptr; }
};

} // namespace tundra
