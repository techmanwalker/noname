#pragma once

#include "mediaconcepts.hpp"
#include "mediatypes.hpp"

#include <QFuture>
#include <QList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <algorithm>
#include <stop_token>
#include <type_traits>

struct search_response {
    Q_GADGET
    QML_VALUE_TYPE(searchResponse)          // value type names must start lowercase
    Q_PROPERTY(QList<Types::Track> items MEMBER items)
    Q_PROPERTY(double highScore MEMBER high_score)

public:                                      // Q_GADGET leaves you in private
    QList<Types::Track> items;
    double high_score {}; // softer threshold
};

// The future is never cancelled, so it always completes with exactly one result
// (empty if stopped). Cancel through `stop` only.
struct search_job {
    QFuture<search_response> future;
    std::stop_source stop;
};

class MediaTransforms
{
public:
    virtual ~MediaTransforms () = default;

    // Must be called from the thread that owns sourceModel
    virtual search_job search (const QString &query, QObject *sourceModel) = 0;

    // Sorting is a pure function of the data: templates can't be virtual and nothing is
    // injected, so it lives here, header-only. Including this header is all it takes.
    template <sortable_field F>
    static bool field_less (const F &a, const F &b, bool descending);

    template <sortable_field F, media_type M>
    static QList<M> sort_by (F M::* member, QList<M> list_to_sort, bool descending = false);
};

template <sortable_field F>
bool
MediaTransforms::field_less (const F &a, const F &b, bool descending)
{
    if constexpr (std::is_convertible_v<F, QString>) {
        // locale-aware compare, consistent with the "tracks" role sort in defaultroles.hpp
        const int cmp = a.localeAwareCompare(b);
        return descending ? cmp > 0 : cmp < 0;
    } else {
        return descending ? a > b : a < b;
    }
}

template <sortable_field F, media_type M>
QList<M>
MediaTransforms::sort_by (F M::* member, QList<M> list_to_sort, bool descending)
{
    // passed by value, returned by value
    std::ranges::sort(list_to_sort, [member, descending](const M &a, const M &b) {
        return field_less(a.*member, b.*member, descending);
    });

    return list_to_sort;
}
