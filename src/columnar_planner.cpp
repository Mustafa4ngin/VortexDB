#include "tundra/columnar_planner.h"

// Small compiled bridge for planner (grows src/, allows non-header heavy logic in future).

namespace tundra {

Table execute_planned(const Table& t, const Expression* f, const std::vector<std::string>* p) {
    ColumnarPlanner pl;
    return pl.execute_plan(t, f, p);
}

} // namespace tundra
