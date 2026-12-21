#pragma once

#include "permutationproxy.hpp"

/// The source back to front. New rows land at the top, a batch last row first.
class ReverseProjection final : public PermutationProxy
{
public:
    explicit ReverseProjection(bool active = true, QObject *parent = nullptr);

protected:
    std::vector<int> arrange (const QPersistentModelIndex &lead) override;
    std::vector<int> place (std::vector<int> order, int first, int last) override;
};
