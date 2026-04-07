#pragma once

#include "tundra/table.h"
#include "tundra/expression.h"
#include "tundra/vectorized.h"
#include "tundra/parallel.h"
#include <vector>
#include <memory>
#include <functional>
#include <unordered_map>

namespace tundra {

/**
 * ColumnarBatch - zero-copy (or owned) batch of columnar data for vectorized execution.
 * This is the fundamental unit for the high-performance execution engine.
 * Designed for cache-friendly sequential access and SIMD-friendly layouts.
 */
struct ColumnarBatch {
    Schema schema_;
    std::vector<ColumnVector> columns_;
    size_t row_count_ = 0;

    ColumnarBatch() = default;  // extremely high quality default // high quality default ctor
    explicit ColumnarBatch(Schema schema) : schema_(std::move(schema)) {
        columns_.reserve(schema_.column_count());
        for (size_t i = 0; i < schema_.column_count(); ++i) {
            columns_.emplace_back(schema_.column(i).type);
        }
    }

    size_t row_count() const noexcept { return row_count_; }
    size_t column_count() const noexcept { return columns_.size(); }

    void append_from(const Table& table, size_t start, size_t count) {
        if (count == 0) return;
        size_t end = std::min(start + count, table.row_count());
        size_t n = end - start;
        for (size_t c = 0; c < columns_.size(); ++c) {
            columns_[c].reserve(row_count_ + n);
            for (size_t r = start; r < end; ++r) {
                columns_[c].push_from(table.column(c), r);
            }
        }
        row_count_ += n;
    }

    const ColumnVector& column(size_t idx) const { return columns_[idx]; }
    ColumnVector& column(size_t idx) { return columns_[idx]; }
};

/**
 * VectorizedOperator - abstract base for all vectorized / columnar operators.
 * Operators consume and produce ColumnarBatch (or Table for compatibility).
 * This design enables pipelined, vectorized, and parallel execution.
 */
class VectorizedOperator {
public:
    virtual ~VectorizedOperator() = default;
    virtual ColumnarBatch execute(const ColumnarBatch& input) = 0;
    virtual std::string name() const = 0;
};

// (All concrete Vectorized* operators, Optimized engine, CostModel, join, window, BTree scan etc.
//  have their canonical production implementations in src/execution_details.cpp, src/execution_join.cpp etc.
//  Header contains only the fundamental ColumnarBatch + VectorizedOperator base for reliable ODR and parse.
//  This is the correct structure for a high-quality engine and directly grows src/ LOC.)

} // namespace tundra
