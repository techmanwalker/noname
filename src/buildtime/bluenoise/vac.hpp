#pragma once

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace bluenoise {

// Void-and-cluster (Ulichney, 1993) on a torus, so the result tiles seamlessly.
// Returns each pixel's rank (row-major, a permutation of [0, n*n)).
//
// Energies are fixed point integers: updates are exact, so ties are real ties (resolved
// uniformly with the Rng) and the output does not depend on FP contraction or summation order.
//
// Every row keeps the extreme energy of its ones and of its zeros, plus how many pixels share
// it. A step only changes the rows under the kernel, so those are rescanned and the global pick
// reads the row summaries: O(radius * n) per step instead of O(n^2), O(radius * n^3) in total.
//
// verify: cross-check every step against a brute-force scan and energies recomputed from
// scratch, throwing on any mismatch. For tests only, it is very slow.
class VoidAndCluster {
public:
    VoidAndCluster(int n, double sigma, Rng& rng, bool verify = false)
        : n_(n), count_(n * n), verify_(verify), rng_(rng), energy_(count_, 0), one_(count_, 0),
          clusters_(n), voids_(n)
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
                set(order[i], true, false);
            }
        }
        rebuildRows();
        for (int guard = 0; guard < 8 * count_; ++guard) {
            const int cluster = pick(true);
            set(cluster, false);
            const int hole = pick(false);
            set(hole, true);
            if (hole == cluster) break;
        }

        const auto patternOnes = one_;
        const auto patternEnergy = energy_;
        std::vector<std::uint32_t> rank(count_);

        // Phase 1: peel the pattern, tightest cluster first, ranks initial-1 .. 0
        for (int r = initial - 1; r >= 0; --r) {
            const int c = pick(true);
            rank[c] = r;
            set(c, false);
        }

        // Phase 2: refill from the pattern, largest void first. On a torus the largest
        // void of the ones is the tightest cluster of the zeros, so no extra phase is needed
        one_ = patternOnes;
        energy_ = patternEnergy;
        rebuildRows();
        for (int r = initial; r < count_; ++r) {
            const int v = pick(false);
            rank[v] = r;
            set(v, true);
        }
        return rank;
    }

private:
    static constexpr double kScale = 4294967296.0; // 2^32

    // per row: extreme energy of the pixels in the set and how many share it (0: row has none)
    struct Rows {
        explicit Rows(int n) : best(n, 0), ties(n, 0) {}
        std::vector<std::int64_t> best;
        std::vector<std::uint32_t> ties;
    };

    int wrap(int v) const { v %= n_; return v < 0 ? v + n_ : v; }

    // multiplied as size_t: the int product would be widened only after it could overflow
    static std::size_t rowOffset(int row, int stride) { return static_cast<std::size_t>(row) * stride; }

    void splat(std::vector<std::int64_t>& field, int idx, int sign) const {
        const int w = 2 * radius_ + 1;
        const int x0 = idx % n_, y0 = idx / n_;
        for (int dy = -radius_; dy <= radius_; ++dy) {
            std::int64_t* row = &field[rowOffset(wrap(y0 + dy), n_)];
            const std::int64_t* k = &kernel_[rowOffset(dy + radius_, w)];
            for (int dx = -radius_; dx <= radius_; ++dx)
                row[wrap(x0 + dx)] += sign * k[dx + radius_];
        }
    }

    // refresh: false while the pattern is being scattered, rows are rebuilt once afterwards
    void set(int idx, bool value, bool refresh = true) {
        one_[idx] = value;
        splat(energy_, idx, value ? 1 : -1);
        if (!refresh) return;

        const int y0 = idx / n_;
        if (2 * radius_ + 1 >= n_) {
            rebuildRows();
        } else {
            for (int dy = -radius_; dy <= radius_; ++dy) refreshRow(wrap(y0 + dy));
        }
    }

    void refreshRow(int y) {
        const std::int64_t* e = &energy_[rowOffset(y, n_)];
        const std::uint8_t* o = &one_[rowOffset(y, n_)];
        std::int64_t clusterMax = 0, voidMin = 0;
        std::uint32_t clusterTies = 0, voidTies = 0;
        for (int x = 0; x < n_; ++x) {
            if (o[x]) {
                if (!clusterTies || e[x] > clusterMax) { clusterMax = e[x]; clusterTies = 1; }
                else if (e[x] == clusterMax) ++clusterTies;
            } else {
                if (!voidTies || e[x] < voidMin) { voidMin = e[x]; voidTies = 1; }
                else if (e[x] == voidMin) ++voidTies;
            }
        }
        clusters_.best[y] = clusterMax; clusters_.ties[y] = clusterTies;
        voids_.best[y] = voidMin;       voids_.ties[y] = voidTies;
    }

    void rebuildRows() {
        for (int y = 0; y < n_; ++y) refreshRow(y);
    }

    // The tightest cluster (highest energy among the ones) or the largest void (lowest among
    // the zeros). Ties are drawn uniformly: one Rng draw picks the k-th of all tied pixels in
    // scan order, found through the row summaries.
    int pick(bool cluster) {
        const Rows& rows = cluster ? clusters_ : voids_;

        bool found = false;
        std::int64_t best = 0;
        std::uint32_t total = 0;
        for (int y = 0; y < n_; ++y) {
            if (!rows.ties[y]) continue;
            if (!found || (cluster ? rows.best[y] > best : rows.best[y] < best)) {
                best = rows.best[y]; total = rows.ties[y]; found = true;
            } else if (rows.best[y] == best) {
                total += rows.ties[y];
            }
        }

        const std::uint32_t drawn = total > 1 ? rng_.below(total) : 0;
        std::uint32_t k = drawn;
        int y = 0;
        for (; y < n_; ++y) {
            if (!rows.ties[y] || rows.best[y] != best) continue;
            if (k < rows.ties[y]) break;
            k -= rows.ties[y];
        }
        int result = -1;
        for (int x = 0; x < n_ && y < n_; ++x) {
            const int i = y * n_ + x;
            if ((one_[i] != 0) == cluster && energy_[i] == best && k-- == 0) { result = i; break; }
        }

        if (verify_) verifyPick(cluster, best, total, drawn, result);
        return result;
    }

    void verifyPick(bool cluster, std::int64_t best, std::uint32_t total, std::uint32_t drawn, int result) const {
        std::vector<std::int64_t> fresh(count_, 0);
        for (int i = 0; i < count_; ++i)
            if (one_[i]) splat(fresh, i, 1);
        if (fresh != energy_) throw std::logic_error("incremental energies drifted");

        bool found = false;
        std::int64_t bruteBest = 0;
        std::vector<int> tied;
        for (int i = 0; i < count_; ++i) {
            if ((one_[i] != 0) != cluster) continue;
            const std::int64_t e = energy_[i];
            if (!found || (cluster ? e > bruteBest : e < bruteBest)) { bruteBest = e; tied = {i}; found = true; }
            else if (e == bruteBest) tied.push_back(i);
        }
        if (!found || bruteBest != best || tied.size() != total || tied[drawn] != result)
            throw std::logic_error("row summaries disagree with a brute-force scan");
    }

    int n_, count_;
    int radius_ = 0;
    bool verify_;
    Rng& rng_;
    std::vector<std::int64_t> kernel_;
    std::vector<std::int64_t> energy_;
    std::vector<std::uint8_t> one_;
    Rows clusters_; // ones, highest energy
    Rows voids_;    // zeros, lowest energy
};

} // namespace bluenoise
