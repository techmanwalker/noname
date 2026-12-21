#include "shuffle.hpp"

#include <algorithm>
#include <numeric>

ShuffleProjection::ShuffleProjection(bool active, QObject *parent) : PermutationProxy(active, parent) {}

std::vector<int>
ShuffleProjection::arrange(const QPersistentModelIndex &lead)
{
    const int n = sourceModel()->rowCount();

    std::vector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::shuffle(order.begin(), order.end(), m_rng);

    // the lead item goes to the head of the new order
    if (lead.isValid() && lead.model() == sourceModel() && lead.row() < n) {
        std::iter_swap(order.begin(), std::ranges::find(order, lead.row()));
    }
    return order;
}
