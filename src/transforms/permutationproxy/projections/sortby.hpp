#pragma once

#include "permutationproxy.hpp"

#include "virtual/mediatransforms.hpp"

#include <algorithm>
#include <numeric>
#include <optional>
#include <utility>

namespace detail {

template <typename> struct member_of;
template <typename Field, typename Owner>
struct member_of<Field Owner::*> { using field = Field; using owner = Owner; };

}

/// The source sorted ascending by one member of one media type. Rows holding another type
/// keep their place (same as AbstractMediaSequence::sort_by).
/// A new row is placed after every row whose key is not greater than its own, found by binary
/// search, so equal keys keep their source order. Manual moves leave the order unsorted: the
/// search still lands somewhere, but only arranging again restores the sort. A new row of
/// another type goes to the tail.
/// Reads each row through the "model" role of the source.
template <auto Member>
class SortByProjection final : public PermutationProxy
{
    using field_t = typename detail::member_of<decltype(Member)>::field;
    using item_t  = typename detail::member_of<decltype(Member)>::owner;

public:
    explicit SortByProjection(bool active = true, QObject *parent = nullptr) : PermutationProxy(active, parent) {}

protected:
    std::vector<int> arrange (const QPersistentModelIndex &) override
    {
        const int n    = sourceModel()->rowCount();
        const int role = model_role();

        std::vector<std::pair<int, field_t>> keyed; // row, key
        for (int row = 0; row < n; ++row) {
            if (std::optional<field_t> key = key_at(row, role)) keyed.emplace_back(row, std::move(*key));
        }

        // only the rows that hold a sortable item are rewritten
        std::vector<int> target_rows;
        target_rows.reserve(keyed.size());
        for (const auto &entry : keyed) target_rows.push_back(entry.first);

        std::ranges::stable_sort(keyed, [](const auto &a, const auto &b) {
            return MediaTransforms::field_less(a.second, b.second, false);
        });

        std::vector<int> order(n);
        std::iota(order.begin(), order.end(), 0);
        for (size_t i = 0; i < keyed.size(); ++i) order[target_rows[i]] = keyed[i].first;
        return order;
    }

    std::vector<int> place (std::vector<int> order, int first, int last) override
    {
        const int role = model_role();

        for (int row = first; row <= last; ++row) {
            const std::optional<field_t> key = key_at(row, role);

            size_t lo = key ? 0 : order.size(), hi = order.size();
            while (lo < hi) {
                const size_t mid = lo + (hi - lo) / 2;
                const std::optional<field_t> probe = key_at(order[mid], role);

                // a probe that isn't sortable never turns the search back
                if (!probe || !MediaTransforms::field_less(*key, *probe, false)) lo = mid + 1;
                else                                                              hi = mid;
            }
            order.insert(order.begin() + lo, row);
        }
        return order;
    }

private:
    int model_role () const
    {
        const int role = sourceModel()->roleNames().key("model", -1);
        Q_ASSERT_X(role != -1, "SortByProjection", "The source has no 'model' role.");
        return role;
    }

    std::optional<field_t> key_at (int source_row, int role) const
    {
        const QVariant item = sourceModel()->data(sourceModel()->index(source_row, 0), role);
        if (item.metaType() != QMetaType::fromType<item_t>()) return std::nullopt;
        return item.value<item_t>().*Member;
    }
};
