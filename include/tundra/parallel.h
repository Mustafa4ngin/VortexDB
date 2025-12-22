#pragma once
#include "tundra/table.h"
#include "tundra/expression.h"
#include "tundra/schema.h"
#include "tundra/types.h"
#include <thread>
#include <vector>
#include <algorithm>
#include <cstddef>
#include <mutex>

namespace tundra {

class ParallelScan {
public:
    // Parallel filter: split table into chunks, filter each in parallel, merge
    static Table parallel_filter(const Table& input, const Expression& predicate,
                                 size_t num_threads = 4) {
        size_t n = input.row_count();
        if (n == 0) return Table(input.schema());
        if (num_threads == 0) num_threads = 1;
        if (num_threads > n) num_threads = n;

        // Each thread collects matching row indices into its own vector
        std::vector<std::vector<size_t>> thread_results(num_threads);
        std::vector<std::thread> threads;
        threads.reserve(num_threads);

        size_t chunk_size = n / num_threads;
        size_t remainder = n % num_threads;

        size_t start = 0;
        for (size_t t = 0; t < num_threads; ++t) {
            size_t count = chunk_size + (t < remainder ? 1 : 0);
            size_t end = start + count;

            threads.emplace_back([&input, &predicate, &thread_results, t, start, end]() {
                ExprEvaluator eval(input.schema());
                for (size_t r = start; r < end; ++r) {
                    // Index-based to avoid per-row vector materialization
                    if (eval.evaluate_bool(predicate, input, r)) {
                        thread_results[t].push_back(r);
                    }
                }
            });
            start = end;
        }

        for (auto& th : threads) th.join();

        // Merge: collect all matching indices in order, then batch-copy column-by-column
        Table result(input.schema());
        for (size_t t = 0; t < num_threads; ++t) {
            for (size_t c = 0; c < input.column_count(); ++c) {
                for (size_t idx : thread_results[t]) {
                    result.column(c).push_from(input.column(c), idx);
                }
            }
        }
        return result;
    }

    // Parallel summation: partition column, sum each chunk using typed access (no Value boxing), merge partial results
    static std::vector<double> parallel_sum(const ColumnVector& col, size_t num_threads = 4) {
        size_t n = col.size();
        if (n == 0) return {0.0};
        if (num_threads == 0) num_threads = 1;
        if (num_threads > n) num_threads = n;

        std::vector<double> partial_sums(num_threads, 0.0);
        std::vector<std::thread> threads;
        threads.reserve(num_threads);

        size_t chunk_size = n / num_threads;
        size_t remainder = n % num_threads;

        size_t start = 0;
        for (size_t t = 0; t < num_threads; ++t) {
            size_t count = chunk_size + (t < remainder ? 1 : 0);
            size_t end = start + count;

            threads.emplace_back([&col, &partial_sums, t, start, end]() {
                double sum = 0.0;
                const auto& nulls = col.null_flags();
                switch (col.type()) {
                    case DataType::INT32: {
                        const auto& d = col.i32_data();
                        for (size_t r = start; r < end; ++r) if (!nulls[r]) sum += static_cast<double>(d[r]);
                        break;
                    }
                    case DataType::INT64: {
                        const auto& d = col.i64_data();
                        for (size_t r = start; r < end; ++r) if (!nulls[r]) sum += static_cast<double>(d[r]);
                        break;
                    }
                    case DataType::FLOAT64: {
                        const auto& d = col.f64_data();
                        for (size_t r = start; r < end; ++r) if (!nulls[r]) sum += d[r];
                        break;
                    }
                    default: {
                        for (size_t r = start; r < end; ++r) if (!nulls[r]) sum += col.get_value(r).to_double();
                    }
                }
                partial_sums[t] = sum;
            });
            start = end;
        }

        for (auto& th : threads) th.join();

        // Merge partial sums into a single total
        double total = 0.0;
        for (double s : partial_sums) total += s;
        return {total};
    }

    // Parallel count of non-null values (typed fast path)
    static int64_t parallel_count(const ColumnVector& col, size_t num_threads = 4) {
        size_t n = col.size();
        if (n == 0) return 0;
        if (num_threads == 0) num_threads = 1;
        if (num_threads > n) num_threads = n;

        std::vector<int64_t> partial_counts(num_threads, 0);
        std::vector<std::thread> threads;
        threads.reserve(num_threads);

        size_t chunk_size = n / num_threads;
        size_t remainder = n % num_threads;

        size_t start = 0;
        for (size_t t = 0; t < num_threads; ++t) {
            size_t count = chunk_size + (t < remainder ? 1 : 0);
            size_t end = start + count;

            threads.emplace_back([&col, &partial_counts, t, start, end]() {
                int64_t cnt = 0;
                const auto& nulls = col.null_flags();
                for (size_t r = start; r < end; ++r) {
                    if (!nulls[r]) ++cnt;
                }
                partial_counts[t] = cnt;
            });
            start = end;
        }

        for (auto& th : threads) th.join();

        int64_t total = 0;
        for (int64_t c : partial_counts) total += c;
        return total;
    }

    // Get recommended thread count based on data size
    static size_t recommended_threads(size_t row_count) {
        if (row_count < 1000) return 1;
        if (row_count < 10000) return 2;
        size_t hw = std::thread::hardware_concurrency();
        if (hw == 0) hw = 4; // fallback if hardware_concurrency is unavailable
        return std::min(hw, static_cast<size_t>(8));
    }
};

} // namespace tundra
