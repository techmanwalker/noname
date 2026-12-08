#pragma once

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <vector>

namespace bluenoise {

// Void-and-cluster (Ulichney, 1993) on a torus, so the result tiles seamlessly.
// Returns each pixel's rank (row-major, a permutation of [0, n*n)).
//
// Energies are fixed point integers: updates are exact, so ties are real ties (resolved
// uniformly with the Rng) and the output does not depend on FP contraction or summation order.
// Cost is O(n^4) in the texture side: fine up to ~256, slow beyond.
class VoidAndCluster {
public:
    VoidAndCluster(int n, double sigma, Rng& rng)
        : n_(n), count_(n * n), rng_(rng), energy_(count_, 0), one_(count_, 0)
    {
        radius_ = static_cast<int>(std::ceil(4.0 * sigma));
        const int w = 2 * radius_ + 1;
        kernel_.resize(static_cast<std::size_t>(w) * w);
        for (int dy = -radius_; dy <= radius_; ++dy)
            for (int dx = -radius_; dx <= radius_; ++dx)
                kernel_[(dy + radius_) * w + dx + radius_] =
                    std::llround(std::exp(-(dx * dx + dy * dy) / (2.0 * sigma * sigma)) * kScale);
    }

    std::vector<std::uint32_t> run() {
        // Initial binary pattern: ~10% random ones, relaxed until the tightest cluster
        // and the largest void are the same pixel
        const int initial = std::max(1, count_ / 10);
        {
            std::vector<int> order(count_);
            std::iota(order.begin(), order.end(), 0);
            for (int i = 0; i < initial; ++i) {
                std::swap(order[i], order[i + rng_.below(count_ - i)]);
                set(order[i], true);
            }
        }
        for (int guard = 0; guard < 8 * count_; ++guard) {
            const int cluster = pick(true, true);
            set(cluster, false);
            const int hole = pick(false, false);
            set(hole, true);
            if (hole == cluster) break;
        }

        const auto patternOnes = one_;
        const auto patternEnergy = energy_;
        std::vector<std::uint32_t> rank(count_);

        // Phase 1: peel the pattern, tightest cluster first, ranks initial-1 .. 0
        for (int r = initial - 1; r >= 0; --r) {
            const int c = pick(true, true);
            rank[c] = r;
            set(c, false);
        }

        // Phase 2: refill from the pattern, largest void first. On a torus the largest
        // void of the ones is the tightest cluster of the zeros, so no extra phase is needed
        one_ = patternOnes;
        energy_ = patternEnergy;
        for (int r = initial; r < count_; ++r) {
            const int v = pick(false, false);
            rank[v] = r;
            set(v, true);
        }
        return rank;
    }

private:
    static constexpr double kScale = 4294967296.0; // 2^32

    int wrap(int v) const { v %= n_; return v < 0 ? v + n_ : v; }

    void set(int idx, bool value) {
        one_[idx] = value;
        const int sign = value ? 1 : -1;
        const int w = 2 * radius_ + 1;
        const int x0 = idx % n_, y0 = idx / n_;
        for (int dy = -radius_; dy <= radius_; ++dy) {
            std::int64_t* row = &energy_[wrap(y0 + dy) * n_];
            const std::int64_t* k = &kernel_[(dy + radius_) * w];
            for (int dx = -radius_; dx <= radius_; ++dx)
                row[wrap(x0 + dx)] += sign * k[dx + radius_];
        }
    }

    // extreme-energy pixel among the ones (or zeros), ties broken uniformly (reservoir)
    int pick(bool ones, bool maximize) {
        int best = -1;
        std::int64_t bestEnergy = 0;
        std::uint32_t ties = 0;
        for (int i = 0; i < count_; ++i) {
            if ((one_[i] != 0) != ones) continue;
            const std::int64_t e = energy_[i];
            if (best < 0 || (maximize ? e > bestEnergy : e < bestEnergy)) {
                best = i; bestEnergy = e; ties = 1;
            } else if (e == bestEnergy && rng_.below(++ties) == 0) {
                best = i;
            }
        }
        return best;
    }

    int n_, count_;
    int radius_ = 0;
    Rng& rng_;
    std::vector<std::int64_t> kernel_;
    std::vector<std::int64_t> energy_;
    std::vector<std::uint8_t> one_;
};

} // namespace bluenoise
