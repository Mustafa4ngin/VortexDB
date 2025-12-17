#pragma once
#include "tundra/schema.h"
#include "tundra/types.h"
#include <vector>
#include <string>
#include <cassert>
#include <algorithm>
#include <stdexcept>
#include <numeric>  // for std::iota in btree helpers

// Forward so table.h template signatures can name BTreeIndex without pulling the full header (avoids circular include with btree_index.h).
// Provide defaults here too so short BTreeIndex<Key> forms in decls resolve when only this forward is visible.
template <typename Key, typename RowId = size_t, int ORDER = 64>
class BTreeIndex;

namespace tundra {

class ColumnVector {
public:
    ColumnVector() : type_(DataType::INT32), count_(0) {}
    explicit ColumnVector(DataType type) : type_(type), count_(0) {}

    DataType type() const { return type_; }
    size_t size() const noexcept { return count_; }
    bool empty() const noexcept { return count_ == 0; }

    void push_i32(int32_t v) { i32_.push_back(v); null_.push_back(0); count_++; }
    void push_i64(int64_t v) { i64_.push_back(v); null_.push_back(0); count_++; }
    void push_f64(double v) { f64_.push_back(v); null_.push_back(0); count_++; }
    void push_str(const std::string& v) { str_.push_back(v); null_.push_back(0); count_++; }
    void push_bool(bool v) { bool_.push_back(v ? 1 : 0); null_.push_back(0); count_++; }

    void push_null() {
        switch (type_) {
            case DataType::INT32: i32_.push_back(0); break;
            case DataType::INT64: i64_.push_back(0); break;
            case DataType::FLOAT64: f64_.push_back(0); break;
            case DataType::STRING: str_.push_back(""); break;
            case DataType::BOOL: bool_.push_back(0); break;
        }
        null_.push_back(1);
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

    // Typed push from another column — avoids Value materialization
    void push_from(const ColumnVector& src, size_t idx) {
        if (src.null_[idx]) { push_null(); return; }
        switch (type_) {
            case DataType::INT32: i32_.push_back(src.i32_[idx]); break;
            case DataType::INT64: i64_.push_back(src.i64_[idx]); break;
            case DataType::FLOAT64: f64_.push_back(src.f64_[idx]); break;
            case DataType::STRING: str_.push_back(src.str_[idx]); break;
            case DataType::BOOL: bool_.push_back(src.bool_[idx]); break;
        }
        null_.push_back(0);
        count_++;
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

    bool is_null(size_t idx) const { return null_[idx] != 0; }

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
    const std::vector<uint8_t>& null_flags() const { return null_; }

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

    // Bulk copy entire column — O(1) for numeric types via vector assignment
    void copy_from(const ColumnVector& src) {
        count_ = src.count_;
        null_ = src.null_;
        switch (type_) {
            case DataType::INT32: i32_ = src.i32_; break;
            case DataType::INT64: i64_ = src.i64_; break;
            case DataType::FLOAT64: f64_ = src.f64_; break;
            case DataType::STRING: str_ = src.str_; break;
            case DataType::BOOL: bool_ = src.bool_; break;
        }
    }

    // Range copy — slice [offset, offset+count) without Value materialization
    void copy_range(const ColumnVector& src, size_t offset, size_t count) {
        count_ = count;
        null_.assign(src.null_.begin() + offset, src.null_.begin() + offset + count);
        switch (type_) {
            case DataType::INT32:
                i32_.assign(src.i32_.begin() + offset, src.i32_.begin() + offset + count);
                break;
            case DataType::INT64:
                i64_.assign(src.i64_.begin() + offset, src.i64_.begin() + offset + count);
                break;
            case DataType::FLOAT64:
                f64_.assign(src.f64_.begin() + offset, src.f64_.begin() + offset + count);
                break;
            case DataType::STRING:
                str_.assign(src.str_.begin() + offset, src.str_.begin() + offset + count);
                break;
            case DataType::BOOL:
                bool_.assign(src.bool_.begin() + offset, src.bool_.begin() + offset + count);
                break;
        }
    }

    void clear() {
        i32_.clear(); i64_.clear(); f64_.clear();
        str_.clear(); bool_.clear(); null_.clear();
        count_ = 0;
    }

    // New helper: fast null count (useful for stats, filters)
    size_t null_count() const {
        size_t c = 0;
        for (auto v : null_) if (v) ++c;
        return c;
    }

private:
    DataType type_;
    size_t count_;
    std::vector<int32_t> i32_;
    std::vector<int64_t> i64_;
    std::vector<double> f64_;
    std::vector<std::string> str_;
    std::vector<uint8_t> bool_;
    std::vector<uint8_t> null_;  // fixed: was vector<bool> (anti-pattern, proxy, slow, not real container)
};

class Table {
public:
    Table() = default;
    explicit Table(const Schema& schema);

    const Schema& schema() const { return schema_; }
    size_t row_count() const;
    size_t column_count() const noexcept { return columns_.size(); }
    bool empty() const noexcept { return row_count() == 0; }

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

    // New production helpers (count nulls, drop rows with null in column)
    size_t null_count(const std::string& col_name) const;
    Table drop_nulls(const std::string& col_name) const;

private:
    Schema schema_;
    std::vector<ColumnVector> columns_;
};

} // namespace tundra

// High-quality integration of BTreeIndex into Table for indexed access (declarations only in this header
// to avoid include-order / incomplete-type pain with the BTreeIndex primary definition).
// Full definitions live in src/ (table_btree.cpp or execution_details.cpp) where the complete btree_index.h
// can be included after table.h. This keeps the core headers parse-clean.
namespace tundra {

template <typename Key>
void build_btree_index(Table& t, const std::string& col_name, BTreeIndex<Key>& index);

template <typename Key>
std::vector<size_t> btree_lookup(const Table& t, const std::string& col_name, const BTreeIndex<Key>& index, const Key& key);

template <typename Key>
std::vector<size_t> btree_range(const Table& t, const std::string& col_name, const BTreeIndex<Key>& index, const Key& lo, const Key& hi);

void create_btree_index(Table& t, const std::string& col_name);

template <typename Key>
Table indexed_filter(const Table& t, const std::string& col_name, const BTreeIndex<Key, size_t, 8>& index, const Key& key);

} // namespace tundra

