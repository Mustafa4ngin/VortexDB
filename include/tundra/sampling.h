#pragma once
#include "tundra/table.h"
#include <cstdint>
#include <algorithm>
#include <vector>

namespace tundra {

/// Simple LCG (Linear Congruential Generator) PRNG for deterministic sampling.
class LCG {
public:
    explicit LCG(uint64_t seed = 42) : state_(seed) {}

    /// Returns next pseudo-random uint64_t.
    uint64_t next() {
        state_ = state_ * 6364136223846793005ULL + 1442695040888963407ULL;
        return state_;
    }

    /// Returns a double in [0, 1).
    double next_double() {
        return static_cast<double>(next() >> 11) / static_cast<double>(1ULL << 53);
    }

    /// Returns an integer in [0, n).
    uint64_t next_int(uint64_t n) {
        return next() % n;
    }

private:
    uint64_t state_;
};

class ReservoirSampler {
public:
    /// Reservoir sampling: returns a Table with exactly min(k, row_count) random rows.
    /// Algorithm R (Vitter): each of the first k rows is kept; for row i >= k,
    /// replace a random element with probability k/i.
    static Table sample(const Table& input, size_t k, uint64_t seed = 42) {
        Table result(input.schema());
        size_t n = input.row_count();
        if (n == 0 || k == 0) return result;

        size_t actual_k = std::min(k, n);
        LCG rng(seed);

        // Collect row indices to sample
        std::vector<size_t> reservoir(actual_k);
        for (size_t i = 0; i < actual_k; ++i)
            reservoir[i] = i;

        for (size_t i = actual_k; i < n; ++i) {
            uint64_t j = rng.next_int(i + 1);
            if (j < actual_k) {
                reservoir[j] = i;
            }
        }

        // Sort reservoir indices to preserve original row order
        std::sort(reservoir.begin(), reservoir.end());

        // Materialize using push_from for efficiency
        for (size_t idx : reservoir) {
            for (size_t c = 0; c < input.column_count(); ++c) {
                result.column(c).push_from(input.column(c), idx);
            }
        }
        return result;
    }

    /// Bernoulli sampling: each row is independently included with the given
    /// probability (fraction in [0, 1]).
    static Table bernoulli_sample(const Table& input, double fraction, uint64_t seed = 42) {
        Table result(input.schema());
        if (input.row_count() == 0 || fraction <= 0.0) return result;

        LCG rng(seed);
        for (size_t r = 0; r < input.row_count(); ++r) {
            if (fraction >= 1.0 || rng.next_double() < fraction) {
                for (size_t c = 0; c < input.column_count(); ++c) {
                    result.column(c).push_from(input.column(c), r);
                }
            }
        }
        return result;
    }
};

} // namespace tundra
