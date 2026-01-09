#include "tundra/table.h"
#include <numeric>
#include <stdexcept>

namespace tundra {

Table::Table(const Schema& schema) : schema_(schema) {
    columns_.reserve(schema.column_count());
    for (size_t i = 0; i < schema.column_count(); ++i) {
        columns_.emplace_back(schema.column(i).type);
    }
}

size_t Table::row_count() const {
    if (columns_.empty()) return 0;
    return columns_[0].size();
}

void Table::add_row(const std::vector<Value>& values) {
    if (values.size() != columns_.size()) {
        throw std::runtime_error("Row size mismatch: expected " +
            std::to_string(columns_.size()) + ", got " +
            std::to_string(values.size()));
    }
    for (size_t i = 0; i < columns_.size(); ++i) {
        columns_[i].push_value(values[i]);
    }
}

Value Table::get_value(size_t row, size_t col) const {
    return columns_[col].get_value(row);
}

Value Table::get_value(size_t row, const std::string& col_name) const {
    int idx = schema_.find_column(col_name);
    if (idx < 0) throw std::runtime_error("Column not found: " + col_name);
    return columns_[idx].get_value(row);
}

ColumnVector& Table::column(const std::string& name) {
    int idx = schema_.find_column(name);
    if (idx < 0) throw std::runtime_error("Column not found: " + name);
    return columns_[idx];
}

const ColumnVector& Table::column(const std::string& name) const {
    int idx = schema_.find_column(name);
    if (idx < 0) throw std::runtime_error("Column not found: " + name);
    return columns_[idx];
}

std::vector<Value> Table::get_row(size_t row) const {
    std::vector<Value> result;
    result.reserve(columns_.size());
    for (auto& col : columns_) {
        result.push_back(col.get_value(row));
    }
    return result;
}

Table Table::project(const std::vector<std::string>& col_names) const {
    Schema proj_schema = schema_.project(col_names);
    Table result(proj_schema);

    for (size_t c = 0; c < col_names.size(); ++c) {
        int src_idx = schema_.find_column(col_names[c]);
        result.columns_[c].copy_from(columns_[src_idx]);
    }
    return result;
}

Table Table::slice(size_t offset, size_t limit) const {
    Table result(schema_);
    size_t end = std::min(offset + limit, row_count());
    if (end <= offset) return result;
    size_t count = end - offset;
    for (size_t c = 0; c < columns_.size(); ++c) {
        result.columns_[c].copy_range(columns_[c], offset, count);
    }
    return result;
}

void Table::sort_by(const std::string& col_name, bool ascending) {
    int col_idx = schema_.find_column(col_name);
    if (col_idx < 0) throw std::runtime_error("Column not found: " + col_name);

    size_t n = row_count();
    std::vector<size_t> indices(n);
    std::iota(indices.begin(), indices.end(), 0);

    // Typed sort: dispatch once on type, then use raw arrays for O(n log n) comparisons
    // Avoids creating 2 Value objects (~96 bytes each) per comparison
    const ColumnVector& sort_col = columns_[col_idx];
    const auto& nulls = sort_col.null_flags();

    auto typed_sort = [&](const auto& data) {
        std::sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
            bool na = nulls[a] != 0, nb = nulls[b] != 0;
            if (na || nb) return na && !nb;
            return ascending ? data[a] < data[b] : data[b] < data[a];
        });
    };

    switch (sort_col.type()) {
        case DataType::INT32:   typed_sort(sort_col.i32_data()); break;
        case DataType::INT64:   typed_sort(sort_col.i64_data()); break;
        case DataType::FLOAT64: typed_sort(sort_col.f64_data()); break;
        case DataType::STRING:  typed_sort(sort_col.str_data()); break;
        case DataType::BOOL:    typed_sort(sort_col.bool_data()); break;
    }

    // Rebuild columns using permutation with typed push (no Value intermediary)
    std::vector<ColumnVector> new_cols;
    new_cols.reserve(columns_.size());
    for (size_t c = 0; c < columns_.size(); ++c) {
        ColumnVector nv(schema_.column(c).type);
        nv.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            nv.push_from(columns_[c], indices[i]);
        }
        new_cols.push_back(std::move(nv));
    }
    columns_ = std::move(new_cols);
}

size_t Table::null_count(const std::string& col_name) const {
    int idx = schema_.find_column(col_name);
    if (idx < 0) throw std::runtime_error("Column not found: " + col_name);
    return columns_[idx].null_count();
}

Table Table::drop_nulls(const std::string& col_name) const {
    int idx = schema_.find_column(col_name);
    if (idx < 0) throw std::runtime_error("Column not found: " + col_name);

    const auto& col = columns_[idx];
    const auto& nulls = col.null_flags();

    std::vector<size_t> keep;
    keep.reserve(row_count());
    for (size_t r = 0; r < row_count(); ++r) {
        if (!nulls[r]) keep.push_back(r);
    }

    Table result(schema_);
    for (size_t c = 0; c < columns_.size(); ++c) {
        result.columns_[c].reserve(keep.size());
        for (size_t k : keep) {
            result.columns_[c].push_from(columns_[c], k);
        }
    }
    return result;
}

} // namespace tundra
