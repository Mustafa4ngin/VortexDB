#pragma once
#include "tundra/schema.h"
#include "tundra/encoder.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <cstdint>
#include <stdexcept>
#include <cstring>

namespace tundra {

struct TableInfo {
    std::string name;
    Schema schema;
    size_t row_count = 0;
    uint64_t created_at = 0;
    std::unordered_map<std::string, EncodingType> encoding_settings;

    TableInfo() = default;
    TableInfo(const std::string& n, const Schema& s, uint64_t ts = 0)
        : name(n), schema(s), row_count(0), created_at(ts) {}
};

class Catalog {
public:
    Catalog() = default;

    void register_table(const TableInfo& info) {
        std::lock_guard<std::mutex> lock(mu_);
        if (tables_.count(info.name)) {
            throw std::runtime_error("Table already exists: " + info.name);
        }
        tables_[info.name] = info;
    }

    bool drop_table(const std::string& name) {
        std::lock_guard<std::mutex> lock(mu_);
        return tables_.erase(name) > 0;
    }

    TableInfo get_table(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = tables_.find(name);
        if (it == tables_.end()) {
            throw std::runtime_error("Table not found: " + name);
        }
        return it->second;
    }

    bool has_table(const std::string& name) const {
        std::lock_guard<std::mutex> lock(mu_);
        return tables_.count(name) > 0;
    }

    std::vector<std::string> list_tables() const {
        std::lock_guard<std::mutex> lock(mu_);
        std::vector<std::string> names;
        names.reserve(tables_.size());
        for (auto& kv : tables_) {
            names.push_back(kv.first);
        }
        return names;
    }

    size_t table_count() const {
        std::lock_guard<std::mutex> lock(mu_);
        return tables_.size();
    }

    // ---- Binary serialization ----
    // Format:
    //   [4 bytes] magic "TCAT"
    //   [4 bytes] table_count (uint32_t)
    //   For each table:
    //     [4 bytes] name_len, [name_len bytes] name
    //     [8 bytes] row_count (uint64_t)
    //     [8 bytes] created_at (uint64_t)
    //     [4 bytes] column_count (uint32_t)
    //     For each column:
    //       [4 bytes] col_name_len, [col_name_len bytes] col_name
    //       [1 byte]  DataType
    //       [1 byte]  nullable
    //     [4 bytes] encoding_count (uint32_t)
    //     For each encoding entry:
    //       [4 bytes] col_name_len, [col_name_len bytes] col_name
    //       [1 byte]  EncodingType

    std::vector<uint8_t> serialize() const {
        std::lock_guard<std::mutex> lock(mu_);
        std::vector<uint8_t> buf;

        auto write_u32 = [&](uint32_t v) {
            buf.push_back(static_cast<uint8_t>(v & 0xFF));
            buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
            buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
            buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
        };
        auto write_u64 = [&](uint64_t v) {
            for (int i = 0; i < 8; i++)
                buf.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
        };
        auto write_str = [&](const std::string& s) {
            write_u32(static_cast<uint32_t>(s.size()));
            buf.insert(buf.end(), s.begin(), s.end());
        };
        auto write_u8 = [&](uint8_t v) { buf.push_back(v); };

        // Magic
        buf.push_back('T'); buf.push_back('C');
        buf.push_back('A'); buf.push_back('T');

        write_u32(static_cast<uint32_t>(tables_.size()));

        for (auto& kv : tables_) {
            auto& info = kv.second;
            write_str(info.name);
            write_u64(static_cast<uint64_t>(info.row_count));
            write_u64(info.created_at);

            auto& cols = info.schema.columns();
            write_u32(static_cast<uint32_t>(cols.size()));
            for (auto& col : cols) {
                write_str(col.name);
                write_u8(static_cast<uint8_t>(col.type));
                write_u8(col.nullable ? 1 : 0);
            }

            write_u32(static_cast<uint32_t>(info.encoding_settings.size()));
            for (auto& ep : info.encoding_settings) {
                write_str(ep.first);
                write_u8(static_cast<uint8_t>(ep.second));
            }
        }

        return buf;
    }

    void deserialize(const std::vector<uint8_t>& data) {
        std::lock_guard<std::mutex> lock(mu_);
        tables_.clear();
        size_t pos = 0;

        auto read_u8 = [&]() -> uint8_t {
            if (pos >= data.size()) throw std::runtime_error("Catalog deserialize: unexpected end");
            return data[pos++];
        };
        auto read_u32 = [&]() -> uint32_t {
            uint32_t v = 0;
            for (int i = 0; i < 4; i++)
                v |= static_cast<uint32_t>(read_u8()) << (i * 8);
            return v;
        };
        auto read_u64 = [&]() -> uint64_t {
            uint64_t v = 0;
            for (int i = 0; i < 8; i++)
                v |= static_cast<uint64_t>(read_u8()) << (i * 8);
            return v;
        };
        auto read_str = [&]() -> std::string {
            uint32_t len = read_u32();
            if (pos + len > data.size()) throw std::runtime_error("Catalog deserialize: truncated string");
            std::string s(data.begin() + pos, data.begin() + pos + len);
            pos += len;
            return s;
        };

        // Magic check
        if (data.size() < 4) throw std::runtime_error("Catalog deserialize: too short");
        if (data[0] != 'T' || data[1] != 'C' || data[2] != 'A' || data[3] != 'T')
            throw std::runtime_error("Catalog deserialize: bad magic");
        pos = 4;

        uint32_t count = read_u32();
        for (uint32_t t = 0; t < count; t++) {
            TableInfo info;
            info.name = read_str();
            info.row_count = static_cast<size_t>(read_u64());
            info.created_at = read_u64();

            uint32_t ncols = read_u32();
            std::vector<ColumnDef> cols;
            for (uint32_t c = 0; c < ncols; c++) {
                std::string cname = read_str();
                DataType dtype = static_cast<DataType>(read_u8());
                bool nullable = read_u8() != 0;
                cols.emplace_back(cname, dtype, nullable);
            }
            info.schema = Schema(cols);

            uint32_t nenc = read_u32();
            for (uint32_t e = 0; e < nenc; e++) {
                std::string ename = read_str();
                EncodingType etype = static_cast<EncodingType>(read_u8());
                info.encoding_settings[ename] = etype;
            }

            tables_[info.name] = std::move(info);
        }
    }

private:
    mutable std::mutex mu_;
    std::unordered_map<std::string, TableInfo> tables_;
};

} // namespace tundra
