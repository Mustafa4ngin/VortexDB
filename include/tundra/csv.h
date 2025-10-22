#pragma once
#include "tundra/table.h"
#include <string>
#include <sstream>
#include <fstream>
#include <stdexcept>

namespace tundra {

class CsvReader {
public:
    CsvReader() : delimiter_(','), has_header_(true) {}

    CsvReader& delimiter(char d) { delimiter_ = d; return *this; }
    CsvReader& has_header(bool h) { has_header_ = h; return *this; }

    Table read(std::istream& input, const Schema& schema) {
        Table table(schema);
        std::string line;

        if (has_header_ && std::getline(input, line)) {
            // skip header
        }

        while (std::getline(input, line)) {
            if (line.empty()) continue;
            auto fields = parse_line(line);
            if (fields.size() != schema.column_count()) continue;

            std::vector<Value> row;
            for (size_t i = 0; i < schema.column_count(); ++i) {
                row.push_back(parse_field(fields[i], schema.column(i).type));
            }
            table.add_row(row);
        }
        return table;
    }

    Table read_file(const std::string& path, const Schema& schema) {
        std::ifstream f(path);
        if (!f.is_open())
            throw std::runtime_error("Cannot open file: " + path);
        return read(f, schema);
    }

private:
    std::vector<std::string> parse_line(const std::string& line) {
        std::vector<std::string> fields;
        fields.reserve(16);
        std::string field;
        field.reserve(64);
        bool in_quotes = false;

        for (size_t i = 0; i < line.size(); ++i) {
            char c = line[i];
            if (in_quotes) {
                if (c == '"') {
                    if (i + 1 < line.size() && line[i + 1] == '"') {
                        field += '"';
                        i++;
                    } else {
                        in_quotes = false;
                    }
                } else {
                    field += c;
                }
            } else {
                if (c == '"') {
                    in_quotes = true;
                } else if (c == delimiter_) {
                    fields.push_back(std::move(field));
                    field.clear();
                } else {
                    field += c;
                }
            }
        }
        fields.push_back(std::move(field));
        return fields;
    }

    Value parse_field(const std::string& s, DataType type) {
        if (s.empty() || s == "NULL" || s == "null") {
            return Value::null(type);
        }
        switch (type) {
            case DataType::INT32: return Value::make_i32(std::stoi(s));
            case DataType::INT64: return Value::make_i64(std::stoll(s));
            case DataType::FLOAT64: return Value::make_f64(std::stod(s));
            case DataType::STRING: return Value::make_str(s);
            case DataType::BOOL:
                return Value::make_bool(s == "true" || s == "1" || s == "yes");
        }
        return Value::null(type);
    }

    char delimiter_;
    bool has_header_;
};

class CsvWriter {
public:
    CsvWriter() : delimiter_(','), write_header_(true) {}

    CsvWriter& delimiter(char d) { delimiter_ = d; return *this; }
    CsvWriter& write_header(bool h) { write_header_ = h; return *this; }

    void write(const Table& table, std::ostream& output) {
        auto& schema = table.schema();

        if (write_header_) {
            for (size_t i = 0; i < schema.column_count(); ++i) {
                if (i > 0) output << delimiter_;
                output << schema.column(i).name;
            }
            output << "\n";
        }

        for (size_t r = 0; r < table.row_count(); ++r) {
            for (size_t c = 0; c < schema.column_count(); ++c) {
                if (c > 0) output << delimiter_;
                Value v = table.get_value(r, c);
                if (v.is_null) {
                    // empty field
                } else {
                    write_field(v, output);
                }
            }
            output << "\n";
        }
    }

    void write_file(const Table& table, const std::string& path) {
        std::ofstream f(path);
        if (!f.is_open())
            throw std::runtime_error("Cannot open file: " + path);
        write(table, f);
    }

private:
    void write_field(const Value& v, std::ostream& os) {
        switch (v.type) {
            case DataType::INT32: os << v.i32; break;
            case DataType::INT64: os << v.i64; break;
            case DataType::FLOAT64: os << v.f64; break;
            case DataType::STRING: {
                bool needs_quote = v.str.find(delimiter_) != std::string::npos ||
                                   v.str.find('"') != std::string::npos ||
                                   v.str.find('\n') != std::string::npos;
                if (needs_quote) {
                    os << '"';
                    for (char c : v.str) {
                        if (c == '"') os << '"';
                        os << c;
                    }
                    os << '"';
                } else {
                    os << v.str;
                }
                break;
            }
            case DataType::BOOL: os << (v.b ? "true" : "false"); break;
        }
    }

    char delimiter_;
    bool write_header_;
};

} // namespace tundra
