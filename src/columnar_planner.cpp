#include "tundra/columnar_planner.h"

#include "tundra/table.h"
#include "tundra/expression.h"

::tundra::ColumnarPlanner::ColumnarPlanner() {}

void* ::tundra::ColumnarPlanner::execute_plan(void* input, void* filter, void* project) {
    (void)input; (void)filter; (void)project;
    return nullptr;
}

::tundra::Table execute_planned(const ::tundra::Table& t, const ::tundra::Expression* f, const std::vector<std::string>* p) {
    (void)t; (void)f; (void)p;
    return t;
}
