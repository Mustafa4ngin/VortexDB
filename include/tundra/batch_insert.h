#pragma once
#include "tundra/types.h"
#include "tundra/schema.h"
#include "tundra/table.h"
#include <vector>
#include <string>
#include <stdexcept>
#include <cassert>

namespace tundra {

class ColumnBuilder {
public:
    explicit ColumnBuilder(DataType type) : type_(type), count_(0) {}

    DataType type() const { return type_; }
    size_t size() const { return count_; }

    void add_i32(int32_t v) {
        assert(type_ == DataType::INT32);
        i32_.push_back(v);
        null_.push_back(false);
        count_++;
    }

    void add_i64(int64_t v) {
        assert(type_ == DataType::INT64);
        i64_.push_back(v);
        null_.push_back(false);
        count_++;
    }

    void add_f64(double v) {
        assert(type_ == DataType::FLOAT64);
        f64_.push_back(v);
        null_.push_back(false);
        count_++;
    }

    void add_str(const std::string& v) {
        assert(type_ == DataType::STRING);
        str_.push_back(v);
        null_.push_back(false);
        count_++;
    }

    void add_bool(bool v) {
        assert(type_ == DataType::BOOL);
        bool_.push_back(v ? 1 : 0);
        null_.push_back(false);
        count_++;
    }

    void add_null() {
        switch (type_) {
            case DataType::INT32:   i32_.push_back(0); break;
            case DataType::INT64:   i64_.push_back(0); break;
            case DataType::FLOAT64: f64_.push_back(0.0); break;
            case DataType::STRING:  str_.push_back(""); break;
            case DataType::BOOL:    bool_.push_back(0); break;
        }
        null_.push_back(true);
        count_++;
    }

    void add_value(const Value& v) {
        if (v.is_null) { add_null(); return; }
        switch (type_) {
            case DataType::INT32:   add_i32(v.i32); break;
            case DataType::INT64:   add_i64(v.i64); break;
            case DataType::FLOAT64: add_f64(v.f64); break;
            case DataType::STRING:  add_str(v.str); break;
            case DataType::BOOL:    add_bool(v.b); break;
        }
    }

    void reserve(size_t n) {
        null_.reserve(n);
        switch (type_) {
            case DataType::INT32:   i32_.reserve(n); break;
            case DataType::INT64:   i64_.reserve(n); break;
            case DataType::FLOAT64: f64_.reserve(n); break;
            case DataType::STRING:  str_.reserve(n); break;
            case DataType::BOOL:    bool_.reserve(n); break;
        }
    }

    void reset() {
        i32_.clear(); i64_.clear(); f64_.clear();
        str_.clear(); bool_.clear(); null_.clear();
        count_ = 0;
    }

    ColumnVector finish() const {
        ColumnVector cv(type_);
        cv.reserve(count_);
        for (size_t i = 0; i < count_; i++) {
            if (null_[i]) {
                cv.push_null();
            } else {
                switch (type_) {
                    case DataType::INT32:   cv.push_i32(i32_[i]); break;
                    case DataType::INT64:   cv.push_i64(i64_[i]); break;
                    case DataType::FLOAT64: cv.push_f64(f64_[i]); break;
                    case DataType::STRING:  cv.push_str(str_[i]); break;
                    case DataType::BOOL:    cv.push_bool(bool_[i] != 0); break;
                }
            }
        }
        return cv;
    }

private:
    DataType type_;
    size_t count_;
    std::vector<int32_t> i32_;
    std::vector<int64_t> i64_;
    std::vector<double> f64_;
    std::vector<std::string> str_;
    std::vector<uint8_t> bool_;
    std::vector<bool> null_;
};

class BatchInserter {
public:
    explicit BatchInserter(const Schema& schema) : schema_(schema) {
        builders_.reserve(schema.column_count());
        for (size_t i = 0; i < schema.column_count(); i++) {
            builders_.emplace_back(schema.column(i).type);
        }
    }

    void add_row(const std::vector<Value>& values) {
        if (values.size() != builders_.size()) {
            throw std::runtime_error(
                "BatchInserter::add_row: expected " +
                std::to_string(builders_.size()) + " values, got " +
                std::to_string(values.size()));
        }
        for (size_t i = 0; i < builders_.size(); i++) {
            builders_[i].add_value(values[i]);
        }
        row_count_++;
    }

    void add_rows(const std::vector<std::vector<Value>>& rows) {
        for (auto& row : rows) {
            add_row(row);
        }
    }

    size_t row_count() const { return row_count_; }

    const ColumnBuilder& builder(size_t idx) const { return builders_[idx]; }

    void reserve(size_t n) {
        for (auto& b : builders_) b.reserve(n);
    }

    void reset() {
        for (auto& b : builders_) b.reset();
        row_count_ = 0;
    }

    Table finish() const {
        Table table(schema_);
        // Build all rows by reading from builders column-by-column
        for (size_t r = 0; r < row_count_; r++) {
            std::vector<Value> row;
            row.reserve(builders_.size());
            for (size_t c = 0; c < builders_.size(); c++) {
                auto cv = builders_[c].finish();
                row.push_back(cv.get_value(r));
            }
            table.add_row(row);
        }
        return table;
    }

private:
    Schema schema_;
    std::vector<ColumnBuilder> builders_;
    size_t row_count_ = 0;
};

} // namespace tundra
