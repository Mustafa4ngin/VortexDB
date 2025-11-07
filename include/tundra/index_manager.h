#pragma once
#include "tundra/table.h"
#include "tundra/types.h"
#include "tundra/schema.h"
#include "tundra/btree.h"
#include "tundra/hash_index.h"
#include "tundra/hash.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <stdexcept>

namespace tundra {

enum class IndexType { BTREE, HASH };

struct IndexInfo {
    std::string name;
    std::string table_name;
    std::string column_name;
    IndexType type;
    size_t entry_count = 0;
};

class IndexManager {
public:
    // Create an index on a table column
    // Scans the column and populates the index
    void create_index(const std::string& name, const Table& table,
                      const std::string& column_name, IndexType type = IndexType::BTREE) {
        if (indexes_.count(name)) {
            throw std::runtime_error("Index already exists: " + name);
        }

        int col_idx = table.schema().find_column(column_name);
        if (col_idx < 0) {
            throw std::runtime_error("Column not found: " + column_name);
        }

        auto entry = std::make_unique<InternalIndex>();
        entry->info.name = name;
        entry->info.table_name = "";
        entry->info.column_name = column_name;
        entry->info.type = type;

        const ColumnVector& col = table.column(static_cast<size_t>(col_idx));
        entry->col_type = col.type();

        if (type == IndexType::BTREE) {
            entry->btree = std::make_unique<BTree<int64_t, std::vector<size_t>>>();
            for (size_t r = 0; r < col.size(); ++r) {
                if (col.is_null(r)) continue;
                int64_t key = value_to_key(col.get_value(r), entry->col_type);
                auto* existing = entry->btree->search(key);
                if (existing) {
                    existing->push_back(r);
                } else {
                    entry->btree->insert(key, {r});
                }
            }
            entry->info.entry_count = entry->btree->size();
        } else {
            entry->hash = std::make_unique<HashIndex<int64_t, std::vector<size_t>>>();
            for (size_t r = 0; r < col.size(); ++r) {
                if (col.is_null(r)) continue;
                int64_t key = value_to_key(col.get_value(r), entry->col_type);
                auto* existing = entry->hash->find(key);
                if (existing) {
                    existing->push_back(r);
                } else {
                    entry->hash->insert(key, {r});
                }
            }
            entry->info.entry_count = entry->hash->size();
        }

        indexes_[name] = std::move(entry);
    }

    void drop_index(const std::string& name) {
        auto it = indexes_.find(name);
        if (it == indexes_.end()) {
            throw std::runtime_error("Index not found: " + name);
        }
        indexes_.erase(it);
    }

    bool has_index(const std::string& name) const {
        return indexes_.count(name) > 0;
    }

    const IndexInfo& get_info(const std::string& name) const {
        auto it = indexes_.find(name);
        if (it == indexes_.end()) {
            throw std::runtime_error("Index not found: " + name);
        }
        return it->second->info;
    }

    std::vector<std::string> list_indexes() const {
        std::vector<std::string> result;
        result.reserve(indexes_.size());
        for (const auto& kv : indexes_) {
            result.push_back(kv.first);
        }
        return result;
    }

    // Lookup using index -- returns row indices matching the key
    std::vector<size_t> lookup_eq(const std::string& name, const Value& key) const {
        auto it = indexes_.find(name);
        if (it == indexes_.end()) {
            throw std::runtime_error("Index not found: " + name);
        }
        const auto& idx = *it->second;
        int64_t k = value_to_key(key, idx.col_type);

        if (idx.info.type == IndexType::BTREE) {
            auto* found = idx.btree->search(k);
            return found ? *found : std::vector<size_t>{};
        } else {
            auto* found = idx.hash->find(k);
            return found ? *found : std::vector<size_t>{};
        }
    }

    // Range lookup -- only supported for BTree indexes
    std::vector<size_t> lookup_range(const std::string& name,
                                     const Value& lo, const Value& hi) const {
        auto it = indexes_.find(name);
        if (it == indexes_.end()) {
            throw std::runtime_error("Index not found: " + name);
        }
        const auto& idx = *it->second;

        if (idx.info.type == IndexType::HASH) {
            throw std::runtime_error("Range lookup not supported on hash index: " + name);
        }

        int64_t lo_key = value_to_key(lo, idx.col_type);
        int64_t hi_key = value_to_key(hi, idx.col_type);

        auto pairs = idx.btree->range_scan(lo_key, hi_key);
        std::vector<size_t> result;
        for (const auto& p : pairs) {
            result.insert(result.end(), p.second.begin(), p.second.end());
        }
        return result;
    }

    size_t index_count() const {
        return indexes_.size();
    }

private:
    struct InternalIndex {
        IndexInfo info;
        DataType col_type = DataType::INT64;
        std::unique_ptr<BTree<int64_t, std::vector<size_t>>> btree;
        std::unique_ptr<HashIndex<int64_t, std::vector<size_t>>> hash;
    };

    std::unordered_map<std::string, std::unique_ptr<InternalIndex>> indexes_;

    static int64_t value_to_key(const Value& v, DataType dt) {
        if (dt == DataType::STRING) {
            return static_cast<int64_t>(hash_string(v.str));
        }
        return v.to_int64();
    }
};

} // namespace tundra
