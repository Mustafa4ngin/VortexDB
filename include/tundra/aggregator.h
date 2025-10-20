#pragma once
#include "tundra/table.h"
#include "tundra/hash.h"
#include <unordered_map>
#include <functional>

namespace tundra {

enum class AggFunc { COUNT, SUM, AVG, MIN, MAX };

struct AggSpec {
    AggFunc func;
    std::string column;
    std::string alias;
};

class Aggregator {
public:
    Aggregator(const std::vector<std::string>& group_by,
               const std::vector<AggSpec>& agg_specs)
        : group_by_(group_by), agg_specs_(agg_specs) {}

    Table execute(const Table& input) {
        Schema out_schema;
        for (auto& g : group_by_) {
            int idx = input.schema().find_column(g);
            out_schema.add_column(g, input.schema().column(idx).type);
        }
        for (auto& a : agg_specs_) {
            std::string name = a.alias.empty() ? agg_name(a.func) + "_" + a.column : a.alias;
            DataType type = (a.func == AggFunc::COUNT) ? DataType::INT64 :
                            (a.func == AggFunc::AVG) ? DataType::FLOAT64 :
                            get_agg_type(input, a);
            out_schema.add_column(name, type);
        }

        struct GroupState {
            std::vector<Value> group_key;
            std::vector<double> sums;
            std::vector<int64_t> counts;
            std::vector<Value> mins;
            std::vector<Value> maxs;
        };

        std::unordered_map<std::string, GroupState> groups;

        for (size_t r = 0; r < input.row_count(); ++r) {
            // Build group key using std::to_string instead of ostringstream
            // Eliminates heap allocation per row from ostringstream
            std::string key;
            key.reserve(64);
            std::vector<Value> group_key;
            for (auto& g : group_by_) {
                Value v = input.get_value(r, g);
                group_key.push_back(v);
                if (!key.empty()) key += '|';
                if (v.is_null) { key += "N"; continue; }
                switch (v.type) {
                    case DataType::INT32:   key += std::to_string(v.i32); break;
                    case DataType::INT64:   key += std::to_string(v.i64); break;
                    case DataType::FLOAT64: key += std::to_string(v.f64); break;
                    case DataType::STRING:  key += v.str; break;
                    case DataType::BOOL:    key += v.b ? "T" : "F"; break;
                }
            }

            auto& state = groups[key];
            if (state.counts.empty()) {
                state.group_key = group_key;
                state.sums.resize(agg_specs_.size(), 0.0);
                state.counts.resize(agg_specs_.size(), 0);
                state.mins.resize(agg_specs_.size());
                state.maxs.resize(agg_specs_.size());
                for (size_t i = 0; i < agg_specs_.size(); ++i) {
                    state.mins[i] = Value::null(DataType::INT32);
                    state.maxs[i] = Value::null(DataType::INT32);
                }
            }

            for (size_t i = 0; i < agg_specs_.size(); ++i) {
                Value v = input.get_value(r, agg_specs_[i].column);
                if (v.is_null) continue;

                state.counts[i]++;
                if (agg_specs_[i].func == AggFunc::SUM || agg_specs_[i].func == AggFunc::AVG) {
                    state.sums[i] += v.to_double();
                }
                if (agg_specs_[i].func == AggFunc::MIN) {
                    if (state.mins[i].is_null || v < state.mins[i]) state.mins[i] = v;
                }
                if (agg_specs_[i].func == AggFunc::MAX) {
                    if (state.maxs[i].is_null || state.maxs[i] < v) state.maxs[i] = v;
                }
            }
        }

        Table result(out_schema);
        for (auto& [key, state] : groups) {
            std::vector<Value> row;
            for (auto& gv : state.group_key) row.push_back(gv);

            for (size_t i = 0; i < agg_specs_.size(); ++i) {
                switch (agg_specs_[i].func) {
                    case AggFunc::COUNT:
                        row.push_back(Value::make_i64(state.counts[i]));
                        break;
                    case AggFunc::SUM:
                        row.push_back(Value::make_f64(state.sums[i]));
                        break;
                    case AggFunc::AVG:
                        row.push_back(state.counts[i] > 0
                            ? Value::make_f64(state.sums[i] / state.counts[i])
                            : Value::null(DataType::FLOAT64));
                        break;
                    case AggFunc::MIN:
                        row.push_back(state.mins[i]);
                        break;
                    case AggFunc::MAX:
                        row.push_back(state.maxs[i]);
                        break;
                }
            }
            result.add_row(row);
        }
        return result;
    }

    static Table count_all(const Table& input) {
        Schema s;
        s.add_column("count", DataType::INT64);
        Table result(s);
        result.add_row({Value::make_i64(static_cast<int64_t>(input.row_count()))});
        return result;
    }

private:
    static std::string agg_name(AggFunc f) {
        switch (f) {
            case AggFunc::COUNT: return "count";
            case AggFunc::SUM: return "sum";
            case AggFunc::AVG: return "avg";
            case AggFunc::MIN: return "min";
            case AggFunc::MAX: return "max";
        }
        return "?";
    }

    DataType get_agg_type(const Table& input, const AggSpec& spec) {
        int idx = input.schema().find_column(spec.column);
        if (idx < 0) return DataType::FLOAT64;
        DataType dt = input.schema().column(idx).type;
        if (spec.func == AggFunc::SUM) return DataType::FLOAT64;
        return dt;
    }

    std::vector<std::string> group_by_;
    std::vector<AggSpec> agg_specs_;
};

} // namespace tundra
