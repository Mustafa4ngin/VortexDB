#pragma once
#include "tundra/parser.h"
#include "tundra/types.h"
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tundra {

class PredicatePushdown {
public:
    // A single column-scoped predicate suitable for zone-map / index pruning
    struct ColumnPredicate {
        std::string column;
        std::string op;                         // "=", "<", ">", "<=", ">=", "BETWEEN"
        Value value  = Value::make_i32(0);
        Value value2 = Value::make_i32(0);      // second bound for BETWEEN
    };

    // ── extract ─────────────────────────────────────────────────
    // Flatten all column-specific predicates out of a WHERE tree.
    // AND nodes are recursed; OR nodes are skipped (can't prune zones).
    static std::vector<ColumnPredicate> extract(const WhereClause& where) {
        std::vector<ColumnPredicate> out;
        extract_impl(where, out);
        return out;
    }

    // ── is_pushable ─────────────────────────────────────────────
    // True if the entire clause can be decomposed into column predicates.
    static bool is_pushable(const WhereClause& where) {
        if (where.is_compound) {
            if (where.logic_op == "OR") return false;
            return is_pushable(*where.left) && is_pushable(*where.right);
        }
        return is_simple_pushable(where.op);
    }

    // ── split ───────────────────────────────────────────────────
    // Partition into (pushable predicates, remaining non-pushable clause).
    // If everything is pushable the second element is nullptr.
    static std::pair<std::vector<ColumnPredicate>, std::unique_ptr<WhereClause>>
    split(const WhereClause& where) {
        std::vector<ColumnPredicate> pushable;
        std::unique_ptr<WhereClause> remaining;

        if (where.is_compound && where.logic_op == "AND") {
            bool lp = is_pushable(*where.left);
            bool rp = is_pushable(*where.right);

            if (lp && rp) {
                extract_impl(where, pushable);
            } else if (lp) {
                extract_impl(*where.left, pushable);
                remaining = clone(*where.right);
            } else if (rp) {
                extract_impl(*where.right, pushable);
                remaining = clone(*where.left);
            } else {
                remaining = clone(where);
            }
        } else if (is_pushable(where)) {
            extract_impl(where, pushable);
        } else {
            remaining = clone(where);
        }

        return {std::move(pushable), std::move(remaining)};
    }

private:
    static bool is_simple_pushable(const std::string& op) {
        return op == "=" || op == "<" || op == ">" ||
               op == "<=" || op == ">=" || op == "BETWEEN";
    }

    static void extract_impl(const WhereClause& w,
                              std::vector<ColumnPredicate>& out) {
        if (w.is_compound) {
            if (w.logic_op == "AND") {
                extract_impl(*w.left, out);
                extract_impl(*w.right, out);
            }
            // OR — not extractable at leaf level
            return;
        }
        if (is_simple_pushable(w.op)) {
            ColumnPredicate cp;
            cp.column = w.column;
            cp.op     = w.op;
            cp.value  = w.value;
            cp.value2 = w.value2;
            out.push_back(cp);
        }
    }

    // Deep-copy a WhereClause tree (unique_ptr members prevent implicit copy).
    static std::unique_ptr<WhereClause> clone(const WhereClause& w) {
        auto c = std::make_unique<WhereClause>();
        c->column      = w.column;
        c->op          = w.op;
        c->value       = w.value;
        c->value2      = w.value2;
        c->is_compound = w.is_compound;
        c->logic_op    = w.logic_op;
        if (w.left)  c->left  = clone(*w.left);
        if (w.right) c->right = clone(*w.right);
        return c;
    }
};

} // namespace tundra
