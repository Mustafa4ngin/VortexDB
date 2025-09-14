#include "tundra/schema.h"
#include <stdexcept>

namespace tundra {

Schema::Schema(std::vector<ColumnDef> cols) : columns_(std::move(cols)) {
    rebuild_index();
}

void Schema::add_column(const std::string& name, DataType type, bool nullable) {
    columns_.push_back({name, type, nullable});
    name_index_[name] = columns_.size() - 1;
}

int Schema::find_column(const std::string& name) const {
    auto it = name_index_.find(name);
    if (it == name_index_.end()) return -1;
    return static_cast<int>(it->second);
}

void Schema::rebuild_index() {
    name_index_.clear();
    for (size_t i = 0; i < columns_.size(); ++i) {
        name_index_[columns_[i].name] = i;
    }
}

Schema Schema::project(const std::vector<std::string>& col_names) const {
    std::vector<ColumnDef> projected;
    for (auto& name : col_names) {
        int idx = find_column(name);
        if (idx < 0)
            throw std::runtime_error("Column not found: " + name);
        projected.push_back(columns_[idx]);
    }
    return Schema(std::move(projected));
}

} // namespace tundra
