#include "reverse.hpp"

#include <numeric>

ReverseProjection::ReverseProjection(bool active, QObject *parent) : PermutationProxy(active, parent) {}

std::vector<int>
ReverseProjection::arrange(const QPersistentModelIndex &)
{
    std::vector<int> order(sourceModel()->rowCount());
    std::iota(order.rbegin(), order.rend(), 0);
    return order;
}

std::vector<int>
ReverseProjection::place(std::vector<int> order, int first, int last)
{
    // the block goes on top, last row first
    std::vector<int> block(last - first + 1);
    std::iota(block.rbegin(), block.rend(), first);

    order.insert(order.begin(), block.begin(), block.end());
    return order;
}
