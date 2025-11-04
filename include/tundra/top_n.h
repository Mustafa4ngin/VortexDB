#pragma once
#include "tundra/table.h"
#include "tundra/operators.h"
#include <algorithm>
#include <stdexcept>
#include <vector>
#include <utility>

namespace tundra {

class TopN {
public:
    /// Return the top-N rows sorted by \p sort_col without sorting the
    /// entire table.  Uses a max/min heap of size N+offset, then sorts
    /// only those candidates — O(R log N) instead of O(R log R).
    static Table execute(const Table& input,
                         const std::string& sort_col,
                         bool ascending,
                         size_t n,
                         size_t offset = 0) {
        if (n == 0 || input.empty()) return Table(input.schema());

        int ci = input.schema().find_column(sort_col);
        if (ci < 0)
            throw std::runtime_error("TopN: column not found: " + sort_col);
        size_t col_idx = static_cast<size_t>(ci);

        // How many candidates we need to keep in the heap
        size_t max_needed = n + offset;
        if (max_needed < n) max_needed = input.row_count(); // overflow guard
        size_t total_needed = std::min(max_needed, input.row_count());

        using Pair = std::pair<Value, size_t>;   // (sort value, row index)

        // For ascending we want the N smallest values → keep a MAX-heap
        // so we can cheaply reject anything ≥ the current maximum.
        // For descending the mirror applies (MIN-heap).
        auto heap_cmp = [ascending](const Pair& a, const Pair& b) {
            return ascending ? (a.first < b.first) : (b.first < a.first);
        };

        std::vector<Pair> heap;
        heap.reserve(total_needed + 1);

        for (size_t r = 0; r < input.row_count(); ++r) {
            Value v = input.get_value(r, col_idx);
            if (heap.size() < total_needed) {
                heap.push_back({v, r});
                std::push_heap(heap.begin(), heap.end(), heap_cmp);
            } else if (!heap.empty()) {
                bool better = ascending
                    ? (v < heap[0].first)
                    : (heap[0].first < v);
                if (better) {
                    std::pop_heap(heap.begin(), heap.end(), heap_cmp);
                    heap.back() = {v, r};
                    std::push_heap(heap.begin(), heap.end(), heap_cmp);
                }
            }
        }

        // Sort the candidates in the requested order
        auto final_cmp = [ascending](const Pair& a, const Pair& b) {
            return ascending ? (a.first < b.first) : (b.first < a.first);
        };
        std::sort(heap.begin(), heap.end(), final_cmp);

        // Materialize result, skipping offset
        Table result(input.schema());
        size_t start = std::min(offset, heap.size());
        size_t end   = std::min(start + n, heap.size());
        for (size_t i = start; i < end; ++i) {
            size_t row = heap[i].second;
            for (size_t c = 0; c < input.column_count(); ++c) {
                result.column(c).push_from(input.column(c), row);
            }
        }
        return result;
    }
};

} // namespace tundra
