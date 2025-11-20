#pragma once
#include "tundra/table.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>
#include <stdexcept>

namespace tundra {

class StringFuncs {
public:
    /// UPPER: convert string column to uppercase, store in result_col.
    static Table upper(const Table& input, const std::string& col,
                       const std::string& result_col) {
        return transform(input, col, result_col, [](const std::string& s) {
            std::string r = s;
            std::transform(r.begin(), r.end(), r.begin(),
                           [](unsigned char c) { return std::toupper(c); });
            return r;
        });
    }

    /// LOWER: convert string column to lowercase.
    static Table lower(const Table& input, const std::string& col,
                       const std::string& result_col) {
        return transform(input, col, result_col, [](const std::string& s) {
            std::string r = s;
            std::transform(r.begin(), r.end(), r.begin(),
                           [](unsigned char c) { return std::tolower(c); });
            return r;
        });
    }

    /// LENGTH: string length as INT32.
    static Table length(const Table& input, const std::string& col,
                        const std::string& result_col) {
        int ci = input.schema().find_column(col);
        if (ci < 0) throw std::runtime_error("StringFuncs: column not found: " + col);

        Schema out = input.schema();
        out.add_column(result_col, DataType::INT32);
        Table result(out);

        for (size_t r = 0; r < input.row_count(); ++r) {
            std::vector<Value> row = input.get_row(r);
            Value v = input.get_value(r, static_cast<size_t>(ci));
            if (v.is_null) {
                row.push_back(Value::null(DataType::INT32));
            } else {
                row.push_back(Value::make_i32(static_cast<int32_t>(v.str.size())));
            }
            result.add_row(row);
        }
        return result;
    }

    /// SUBSTR: extract substring from start position with given length.
    /// start is 0-based.
    static Table substr(const Table& input, const std::string& col,
                        int start, int len, const std::string& result_col) {
        return transform(input, col, result_col, [start, len](const std::string& s) {
            if (start < 0 || static_cast<size_t>(start) >= s.size()) return std::string();
            return s.substr(static_cast<size_t>(start),
                            static_cast<size_t>(len));
        });
    }

    /// CONCAT: concatenate two string columns.
    static Table concat(const Table& input, const std::string& col1,
                        const std::string& col2, const std::string& result_col) {
        int c1i = input.schema().find_column(col1);
        int c2i = input.schema().find_column(col2);
        if (c1i < 0 || c2i < 0)
            throw std::runtime_error("StringFuncs: column not found");

        Schema out = input.schema();
        out.add_column(result_col, DataType::STRING);
        Table result(out);

        for (size_t r = 0; r < input.row_count(); ++r) {
            std::vector<Value> row = input.get_row(r);
            Value v1 = input.get_value(r, static_cast<size_t>(c1i));
            Value v2 = input.get_value(r, static_cast<size_t>(c2i));
            if (v1.is_null || v2.is_null) {
                row.push_back(Value::null(DataType::STRING));
            } else {
                row.push_back(Value::make_str(v1.str + v2.str));
            }
            result.add_row(row);
        }
        return result;
    }

    /// TRIM: remove leading and trailing whitespace.
    static Table trim(const Table& input, const std::string& col,
                      const std::string& result_col) {
        return transform(input, col, result_col, [](const std::string& s) {
            size_t start = 0;
            while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
                ++start;
            size_t end = s.size();
            while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
                --end;
            return s.substr(start, end - start);
        });
    }

    /// CONTAINS: check if each string contains the given pattern.
    /// Returns a bool vector (one per row).
    static std::vector<bool> contains(const Table& input, const std::string& col,
                                      const std::string& pattern) {
        int ci = input.schema().find_column(col);
        if (ci < 0) throw std::runtime_error("StringFuncs: column not found: " + col);

        std::vector<bool> results;
        results.reserve(input.row_count());
        for (size_t r = 0; r < input.row_count(); ++r) {
            Value v = input.get_value(r, static_cast<size_t>(ci));
            if (v.is_null) {
                results.push_back(false);
            } else {
                results.push_back(v.str.find(pattern) != std::string::npos);
            }
        }
        return results;
    }

    /// STARTS_WITH: check if each string starts with prefix.
    static std::vector<bool> starts_with(const Table& input, const std::string& col,
                                         const std::string& prefix) {
        int ci = input.schema().find_column(col);
        if (ci < 0) throw std::runtime_error("StringFuncs: column not found: " + col);

        std::vector<bool> results;
        results.reserve(input.row_count());
        for (size_t r = 0; r < input.row_count(); ++r) {
            Value v = input.get_value(r, static_cast<size_t>(ci));
            if (v.is_null) {
                results.push_back(false);
            } else {
                results.push_back(v.str.size() >= prefix.size() &&
                                  v.str.compare(0, prefix.size(), prefix) == 0);
            }
        }
        return results;
    }

    /// ENDS_WITH: check if each string ends with suffix.
    static std::vector<bool> ends_with(const Table& input, const std::string& col,
                                       const std::string& suffix) {
        int ci = input.schema().find_column(col);
        if (ci < 0) throw std::runtime_error("StringFuncs: column not found: " + col);

        std::vector<bool> results;
        results.reserve(input.row_count());
        for (size_t r = 0; r < input.row_count(); ++r) {
            Value v = input.get_value(r, static_cast<size_t>(ci));
            if (v.is_null) {
                results.push_back(false);
            } else {
                results.push_back(v.str.size() >= suffix.size() &&
                                  v.str.compare(v.str.size() - suffix.size(),
                                                suffix.size(), suffix) == 0);
            }
        }
        return results;
    }

private:
    /// Generic string transform: copy input + append result_col from fn(string).
    template <typename Fn>
    static Table transform(const Table& input, const std::string& col,
                           const std::string& result_col, Fn fn) {
        int ci = input.schema().find_column(col);
        if (ci < 0) throw std::runtime_error("StringFuncs: column not found: " + col);

        Schema out = input.schema();
        out.add_column(result_col, DataType::STRING);
        Table result(out);

        for (size_t r = 0; r < input.row_count(); ++r) {
            std::vector<Value> row = input.get_row(r);
            Value v = input.get_value(r, static_cast<size_t>(ci));
            if (v.is_null) {
                row.push_back(Value::null(DataType::STRING));
            } else {
                row.push_back(Value::make_str(fn(v.str)));
            }
            result.add_row(row);
        }
        return result;
    }
};

} // namespace tundra
