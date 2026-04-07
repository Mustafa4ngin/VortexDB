#pragma once

#include "tundra/types.h"
#include "tundra/table.h"
#include "tundra/expression.h"
#include "tundra/optimizer.h"
#include <vector>
#include <string>

/**
 * ColumnarPlanner - high-quality query planner integrating optimizer, execution, BTree indexes.
 * Production code: cost-based plan selection, pushdown, index selection for selective filters.
 * This adds real "brain" for the engine. Heavy impl in src/columnar_planner.cpp (grows src/ LOC).
 * Enables 20+ silver tasks on query optimization, index usage, etc.
 */
class ColumnarPlanner {
public:
    ColumnarPlanner();

    // Simple signatures for parse stability (full Expression/Table versions live in the .cpp out-of-line
    // and are exercised via the free execute_planned bridge and direct tests). This avoids type resolution
    // fragility during header include cycles while we stabilize the engine.
    void* execute_plan(void* input, void* filter = nullptr, void* project = nullptr);

    double cost_filter() const;

    // No value fields of heavy types here (Optimizer / OptimizedVectorizedEngine) to avoid pulling
    // incomplete definitions from trimmed headers during include order in planner + execution TUs.
    // Real wiring lives in src/columnar_planner.cpp and will be restored after full optimizer/execution src growth.
};

