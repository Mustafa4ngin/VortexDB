#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <stdexcept>
#include <variant>
#include <ostream>
#include <cmath>
#include <limits>

namespace tundra {

enum class DataType : uint8_t {
    INT32 = 0,
    INT64 = 1,
    FLOAT64 = 2,
    STRING = 3,
    BOOL = 4,
};

inline const char* data_type_name(DataType t) {
    switch (t) {
        case DataType::INT32:   return "INT32";
        case DataType::INT64:   return "INT64";
        case DataType::FLOAT64: return "FLOAT64";
        case DataType::STRING:  return "STRING";
        case DataType::BOOL:    return "BOOL";
    }
    return "UNKNOWN";
}

inline size_t data_type_size(DataType t) {
    switch (t) {
        case DataType::INT32:   return 4;
        case DataType::INT64:   return 8;
        case DataType::FLOAT64: return 8;
        case DataType::STRING:  return 0;
        case DataType::BOOL:    return 1;
    }
    return 0;
}

struct Value {
    DataType type;
    bool is_null = false;
    int32_t  i32  = 0;
    int64_t  i64  = 0;
    double   f64  = 0.0;
    std::string str;
    bool     b    = false;

    static Value null(DataType t) {
        Value v;
        v.type = t;
        v.is_null = true;
        return v;
    }

    static Value make_i32(int32_t x) {
        Value v;
        v.type = DataType::INT32;
        v.i32 = x;
        return v;
    }

    static Value make_i64(int64_t x) {
        Value v;
        v.type = DataType::INT64;
        v.i64 = x;
        return v;
    }

    static Value make_f64(double x) {
        Value v;
        v.type = DataType::FLOAT64;
        v.f64 = x;
        return v;
    }

    static Value make_str(const std::string& x) {
        Value v;
        v.type = DataType::STRING;
        v.str = x;
        return v;
    }

    static Value make_bool(bool x) {
        Value v;
        v.type = DataType::BOOL;
        v.b = x;
        return v;
    }

    double to_double() const {
        switch (type) {
            case DataType::INT32:   return static_cast<double>(i32);
            case DataType::INT64:   return static_cast<double>(i64);
            case DataType::FLOAT64: return f64;
            case DataType::BOOL:    return b ? 1.0 : 0.0;
            default: return 0.0;
        }
    }

    int64_t to_int64() const {
        switch (type) {
            case DataType::INT32:   return static_cast<int64_t>(i32);
            case DataType::INT64:   return i64;
            case DataType::FLOAT64: {
                if (std::isnan(f64) || std::isinf(f64)) return 0;
                double v = f64;
                if (v > static_cast<double>(INT64_MAX)) return INT64_MAX;
                if (v < static_cast<double>(INT64_MIN)) return INT64_MIN;
                return static_cast<int64_t>(v);
            }
            case DataType::BOOL:    return b ? 1 : 0;
            default: return 0;
        }
    }

    bool operator==(const Value& o) const {
        if (type != o.type) return false;
        if (is_null && o.is_null) return true;
        if (is_null != o.is_null) return false;
        switch (type) {
            case DataType::INT32:   return i32 == o.i32;
            case DataType::INT64:   return i64 == o.i64;
            case DataType::FLOAT64: return f64 == o.f64;
            case DataType::STRING:  return str == o.str;
            case DataType::BOOL:    return b == o.b;
        }
        return false;
    }

    bool operator!=(const Value& o) const { return !(*this == o); }

    bool operator<(const Value& o) const {
        if (is_null) return !o.is_null;
        if (o.is_null) return false;
        switch (type) {
            case DataType::INT32:   return i32 < o.i32;
            case DataType::INT64:   return i64 < o.i64;
            case DataType::FLOAT64: return f64 < o.f64;
            case DataType::STRING:  return str < o.str;
            case DataType::BOOL:    return !b && o.b;
        }
        return false;
    }

    bool operator<=(const Value& o) const { return !(o < *this); }
    bool operator>(const Value& o) const  { return o < *this; }
    bool operator>=(const Value& o) const { return !(*this < o); }
};

inline std::ostream& operator<<(std::ostream& os, DataType t) {
    os << data_type_name(t);
    return os;
}

inline std::ostream& operator<<(std::ostream& os, const Value& v) {
    if (v.is_null) { os << "NULL"; return os; }
    switch (v.type) {
        case DataType::INT32:   os << v.i32; break;
        case DataType::INT64:   os << v.i64; break;
        case DataType::FLOAT64: os << v.f64; break;
        case DataType::STRING:  os << v.str; break;
        case DataType::BOOL:    os << (v.b ? "true" : "false"); break;
    }
    return os;
}

} // namespace tundra
