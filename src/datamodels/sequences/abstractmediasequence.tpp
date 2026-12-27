#pragma once

#include "abstractmediasequence.hpp"
#include "mediatypes.hpp"

#include <QList>

#include <variant>

// --- readers
template <typename... Ts>
    requires distinct_media_types<Ts...>
std::tuple<QList<Ts>...>
AbstractMediaSequence::__items_of_types_unlocked () const
{
    std::tuple<QList<Ts>...> result;

    for (const Types::Any &item : _items()) {
        std::visit([&]<typename V>(const V &value) {
            if constexpr ((std::same_as<V, Ts> || ...)) {
                std::get<QList<V>>(result).append(value);
            }
        }, item);
    }

    return result;
}

template <typename... Ts>
    requires distinct_media_types<Ts...>
std::tuple<QList<Ts>...>
AbstractMediaSequence::items_of_types () const
{
    QReadLocker locker (&_lock());
    return __items_of_types_unlocked<Ts...>();
}


template <media_type T>
QList<T>
AbstractMediaSequence::items () const
{
    auto [list] = items_of_types<T>();

    return list;
}

// proxy for both sources
template <media_sequence container>
QStringList
AbstractMediaSequence::sources (const container &items)
{
    QStringList uri_sources;
    uri_sources.reserve(std::ranges::distance(items));

    for (const auto &item : items) {
        std::visit([&uri_sources](const auto &resolved_item) {
            using T = std::decay_t<decltype(resolved_item)>;

            if constexpr (std::is_same_v<T, Types::Track>) {
                uri_sources.append(resolved_item.source.toLocalFile());
            }
        }, Types::Any{item});
    }

    return uri_sources;
}

template <typename MediaType, typename FieldType>
QPersistentModelIndex
AbstractMediaSequence::find (FieldType MediaType::* member, const FieldType &needle) const
{
    QList<QPersistentModelIndex> prolly_exists = find_all(member, needle);

    return prolly_exists.size() == 0 ? QPersistentModelIndex () : std::move(prolly_exists[0]);
}

template <typename MediaType, typename FieldType>
QList<QPersistentModelIndex>
AbstractMediaSequence::find_all (FieldType MediaType::* member, const FieldType &needle) const
{
    QReadLocker locker (&_lock());

    QList<QPersistentModelIndex> matching_indices;

    for (qsizetype i = 0; i < _items().size(); ++i) {
        if (const MediaType *actual_media = std::get_if<MediaType>(&_items().at(i))) {
            if (actual_media->*member == needle) {
                matching_indices.emplace_back(index(static_cast<int>(i)));
            }
        }
    }

    return matching_indices;
}


// --- writers

template <media_sequence container>
QList<QPersistentModelIndex>
AbstractMediaSequence::batch_append(container items)
{

    if (items.empty()) return {};

    std::vector<Types::Any> valid_items;
    valid_items.reserve(items.size());

    for (auto &item : items) {
        if constexpr (std::is_same_v<std::decay_t<decltype(item)>, Types::Track>) {
            if (!item.is_valid()) {
                continue;
            }
        }

        valid_items.emplace_back(std::move(item));
    }

    if (valid_items.empty()) return {};

    int first_row = rowCount();
    int last_row = first_row + static_cast<int>(valid_items.size()) - 1;

    beginInsertRows({}, first_row, last_row);
    {
        QWriteLocker locker(&_lock());
        auto &target = _items();
        target.reserve(target.size() + valid_items.size());

        std::move(valid_items.begin(), valid_items.end(), std::back_inserter(target));
    }
    endInsertRows();

    QList<QPersistentModelIndex> indices;
    indices.reserve(valid_items.size());
    for (int r = first_row; r <= last_row; ++r) {
        indices.emplace_back(index(r));
    }

    emit count_changed();

    return indices;
}

template <media_type T>
QPersistentModelIndex
AbstractMediaSequence::append(T item)
{
    return batch_append(std::array<T, 1>{std::move(item)}).value(0);
}

template <media_type T, std::predicate<const std::remove_cvref_t<T> &> P>
qsizetype
AbstractMediaSequence::remove_if (P predicate)
{
    using Item = std::remove_cvref_t<T>;

    std::vector<size_t> doomed_indices;
    {
        QReadLocker locker (&_lock());
        const QList<Types::Any> &all = _items();

        for (qsizetype row = 0; row < all.size(); ++row) {
            if (const Item *item = std::get_if<Item>(&all.at(row)); item && predicate(*item))
                doomed_indices.push_back(static_cast<size_t>(row));
        }
    }

    return __batch_remove_rows(std::move(doomed_indices));
}

template <media_type T, typename K>
void
AbstractMediaSequence::batch_upsert_by (K T::* key, QList<T> incoming)
{
    QHash<K, qsizetype> last_of; // key -> index of its last occurrence in incoming
    last_of.reserve(incoming.size());
    for (qsizetype i = 0; i < incoming.size(); ++i)
        last_of.insert(incoming.at(i).*key, i);

    std::vector<std::pair<qsizetype, qsizetype>> replacements; // stored row, incoming index
    std::vector<qsizetype> additions;                          // incoming indices
    qsizetype first_new_row = 0;

    {
        QReadLocker locker (&_lock());
        const QList<Types::Any> &all = _items();

        QHash<K, qsizetype> row_of;
        row_of.reserve(all.size());
        for (qsizetype row = 0; row < all.size(); ++row)
            if (const T *stored = std::get_if<T>(&all.at(row)))
                row_of.insert(stored->*key, row);

        for (qsizetype i = 0; i < incoming.size(); ++i) {
            const K &k = incoming.at(i).*key;
            if (last_of.value(k) != i) continue; // superseded by a later occurrence

            if (const auto stored = row_of.constFind(k); stored != row_of.constEnd())
                replacements.emplace_back(stored.value(), i);
            else
                additions.push_back(i);
        }

        first_new_row = all.size();
    }

    if (replacements.empty() && additions.empty()) return;

    // single critical section: readers never see a half-applied upsert
    const auto apply = [&] {
        QWriteLocker locker (&_lock());
        QList<Types::Any> &all = _items();

        for (const auto &[row, from] : replacements)
            all[row] = Types::Any{std::move(incoming[from])};

        all.reserve(all.size() + static_cast<qsizetype>(additions.size()));
        for (qsizetype from : additions)
            all.append(Types::Any{std::move(incoming[from])});
    };

    if (additions.empty()) {
        apply();
    } else {
        const int first = static_cast<int>(first_new_row);
        const int last  = first + static_cast<int>(additions.size()) - 1;

        beginInsertRows({}, first, last);
        apply();
        endInsertRows();
        emit count_changed();
    }

    // index() takes the read lock, so only after apply()
    for (const auto &[row, from] : replacements) {
        const QModelIndex changed = index(static_cast<int>(row));
        emit dataChanged(changed, changed);
    }
}

template <media_type T>
bool
AbstractMediaSequence::pointed_to(const QPersistentModelIndex &idx, std::invocable<T> auto callback)
{
    // use lock type based on const-ness
    constexpr bool is_const_target = std::is_const_v<std::remove_reference_t<T>>;
    using LockerType = std::conditional_t<is_const_target, QReadLocker, QWriteLocker>;
    LockerType locker (&_lock());

    // get item ref
    std::optional<std::reference_wrapper<Types::Any>> ref = __item_pointed_to_unlocked(idx);
    if (!ref.has_value()) return false;

    // base type
    using base_t = std::remove_cvref_t<T>;

    // reference to the real variant
    using variant_ref_type = std::conditional_t<is_const_target, const Types::Any&, Types::Any&>;
    variant_ref_type underlying_variant = ref.value().get();

    // a: T is exactly Types::Any
    if constexpr (std::is_same_v<base_t, Types::Any>) {
        using return_type = std::invoke_result_t<decltype(callback), variant_ref_type>;

        if constexpr (std::is_void_v<return_type>) {
            callback(underlying_variant);
            return true;
        } else {
            return callback(underlying_variant);
        }
    }
    // b: T is an alternative for Types::Any
    else {
        if (!std::holds_alternative<base_t>(underlying_variant)) return false;

        // properly propagate constness (if variant_ref_type is const, std::get will return const base_t&)
        auto&& extracted_value = std::get<base_t>(underlying_variant);
        using return_type = std::invoke_result_t<decltype(callback), decltype(extracted_value)>;

        if constexpr (std::is_void_v<return_type>) {
            callback(std::forward<decltype(extracted_value)>(extracted_value));
            return true;
        } else {
            return callback(std::forward<decltype(extracted_value)>(extracted_value));
        }
    }
}

template <media_type T, sortable_field F>
void
AbstractMediaSequence::sort_by (F T::* field, bool descending)
{
    sort_rows([field](const Types::Any &item) -> std::optional<SortKey> {
        const T *typed = std::get_if<T>(&item);
        if (!typed) return std::nullopt;

        if constexpr (std::is_convertible_v<F, QString>) {
            return QString(typed->*field);
        } else {
            static_assert(std::is_integral_v<F>, "sort_by: unsupported field type");
            if constexpr (std::is_signed_v<F>)           return qint64(typed->*field);
            else                                         return quint64(typed->*field);
        }
    }, descending);
}

template <media_sequence seq_t, hashable_field field_t>
std::unordered_map<field_t, std::vector<int>>
AbstractMediaSequence::find_all_distinct(field_t seq_t::value_type::* member, const seq_t &seq)
{
    // an index must only appear once
    std::unordered_map<field_t, std::vector<int>> indices_by_value;

    if constexpr (requires { seq.size(); }) {
        indices_by_value.reserve(seq.size());
    }

    for (std::size_t i = 0; const auto &item : seq) {
        const field_t &value = item.*member;
        indices_by_value[value].push_back(static_cast<int>(i));
        ++i;
    }

    return indices_by_value;
}
