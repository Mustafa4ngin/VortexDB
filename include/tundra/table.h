#pragma once
#include "tundra/schema.h"
#include "tundra/types.h"
#include <vector>
#include <string>
#include <cassert>
#include <algorithm>
#include <stdexcept>

namespace tundra {

class ColumnVector {
public:
    ColumnVector() : type_(DataType::INT32), count_(0) {}
    explicit ColumnVector(DataType type) : type_(type), count_(0) {}

    DataType type() const { return type_; }
    size_t size() const { return count_; }
    bool empty() const { return count_ == 0; }

    void push_i32(int32_t v) { i32_.push_back(v); null_.push_back(false); count_++; }
    void push_i64(int64_t v) { i64_.push_back(v); null_.push_back(false); count_++; }
    void push_f64(double v) { f64_.push_back(v); null_.push_back(false); count_++; }
    void push_str(const std::string& v) { str_.push_back(v); null_.push_back(false); count_++; }
    void push_bool(bool v) { bool_.push_back(v ? 1 : 0); null_.push_back(false); count_++; }

    void push_null() {
        switch (type_) {
            case DataType::INT32: i32_.push_back(0); break;
            case DataType::INT64: i64_.push_back(0); break;
            case DataType::FLOAT64: f64_.push_back(0); break;
            case DataType::STRING: str_.push_back(""); break;
            case DataType::BOOL: bool_.push_back(0); break;
        }
        null_.push_back(true);
        count_++;
    }

    void push_value(const Value& v) {
        if (v.is_null) { push_null(); return; }
        switch (type_) {
            case DataType::INT32: push_i32(v.i32); break;
            case DataType::INT64: push_i64(v.i64); break;
            case DataType::FLOAT64: push_f64(v.f64); break;
            case DataType::STRING: push_str(v.str); break;
            case DataType::BOOL: push_bool(v.b); break;
        }
    }

    Value get_value(size_t idx) const {
        if (null_[idx]) return Value::null(type_);
        switch (type_) {
            case DataType::INT32: return Value::make_i32(i32_[idx]);
            case DataType::INT64: return Value::make_i64(i64_[idx]);
            case DataType::FLOAT64: return Value::make_f64(f64_[idx]);
            case DataType::STRING: return Value::make_str(str_[idx]);
            case DataType::BOOL: return Value::make_bool(bool_[idx] != 0);
        }
        return Value::null(type_);
    }

    bool is_null(size_t idx) const { return null_[idx]; }

    int32_t get_i32(size_t idx) const { return i32_[idx]; }
    int64_t get_i64(size_t idx) const { return i64_[idx]; }
    double get_f64(size_t idx) const { return f64_[idx]; }
    const std::string& get_str(size_t idx) const { return str_[idx]; }
    bool get_bool(size_t idx) const { return bool_[idx] != 0; }

    const std::vector<int32_t>& i32_data() const { return i32_; }
    const std::vector<int64_t>& i64_data() const { return i64_; }
    const std::vector<double>& f64_data() const { return f64_; }
    const std::vector<std::string>& str_data() const { return str_; }
    const std::vector<uint8_t>& bool_data() const { return bool_; }
    const std::vector<bool>& null_flags() const { return null_; }

    void reserve(size_t n) {
        null_.reserve(n);
        switch (type_) {
            case DataType::INT32: i32_.reserve(n); break;
            case DataType::INT64: i64_.reserve(n); break;
            case DataType::FLOAT64: f64_.reserve(n); break;
            case DataType::STRING: str_.reserve(n); break;
            case DataType::BOOL: bool_.reserve(n); break;
        }
    }

    void clear() {
        i32_.clear(); i64_.clear(); f64_.clear();
        str_.clear(); bool_.clear(); null_.clear();
        count_ = 0;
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

class Table {
public:
    Table() = default;
    explicit Table(const Schema& schema);

    const Schema& schema() const { return schema_; }
    size_t row_count() const;
    size_t column_count() const { return columns_.size(); }
    bool empty() const { return row_count() == 0; }

    void add_row(const std::vector<Value>& values);
    Value get_value(size_t row, size_t col) const;
    Value get_value(size_t row, const std::string& col_name) const;

    ColumnVector& column(size_t idx) { return columns_[idx]; }
    const ColumnVector& column(size_t idx) const { return columns_[idx]; }
    ColumnVector& column(const std::string& name);
    const ColumnVector& column(const std::string& name) const;

    std::vector<Value> get_row(size_t row) const;
    Table project(const std::vector<std::string>& col_names) const;
    Table slice(size_t offset, size_t limit) const;

    void sort_by(const std::string& col_name, bool ascending = true);

private:
    Schema schema_;
    std::vector<ColumnVector> columns_;
};

} // namespace tundra
