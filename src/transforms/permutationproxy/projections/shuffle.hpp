#pragma once

#include "permutationproxy.hpp"

#include <random>

/// A random permutation of the source. New rows land at the tail.
/// The lead index (source space) leads the new order, if given.
class ShuffleProjection final : public PermutationProxy
{
public:
    explicit ShuffleProjection(bool active = false, QObject *parent = nullptr);

protected:
    std::vector<int> arrange (const QPersistentModelIndex &lead) override;

private:
    std::mt19937 m_rng {std::random_device{}()};
};
