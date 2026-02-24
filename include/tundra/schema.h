#pragma once
#include "tundra/types.h"
#include <string>
#include <vector>
#include <unordered_map>

namespace tundra {

struct ColumnDef {
    std::string name;
    DataType type;
    bool nullable;

    ColumnDef() : type(DataType::INT32), nullable(false) {}
    ColumnDef(const std::string& n, DataType t, bool null = false)
        : name(n), type(t), nullable(null) {}
};

class Schema {
public:
    Schema() = default;
    explicit Schema(std::vector<ColumnDef> cols);

    void add_column(const std::string& name, DataType type, bool nullable = false);
    size_t column_count() const noexcept { return columns_.size(); }
    const ColumnDef& column(size_t idx) const { return columns_[idx]; }
    int find_column(const std::string& name) const;
    const std::vector<ColumnDef>& columns() const { return columns_; }

    Schema project(const std::vector<std::string>& col_names) const;

private:
    std::vector<ColumnDef> columns_;
    std::unordered_map<std::string, size_t> name_index_;
    void rebuild_index();
};

} // namespace tundra
