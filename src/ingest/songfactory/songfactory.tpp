#pragma once

#include "songfactory.hpp"

namespace song_factory {

namespace {

template <list_of_sources sl>
QList<QUrl> string_file_paths_to_qurllist (const sl &sources)
{
    QList<QUrl> urls;
    if constexpr (std::ranges::sized_range<sl>)
        urls.reserve(static_cast<qsizetype>(std::ranges::size(sources)));

    for (const auto &source : sources) {
        if constexpr (std::is_same_v<std::ranges::range_value_t<sl>, QString>)
            urls.emplace_back(QUrl::fromLocalFile(source));
        else
            urls.emplace_back(source);
    }

    return urls;
}

}

template <list_of_sources sl>
QList<QFuture<Types::Track>>
progressive_extract (const sl &sources)
{

    return progressive_extract(
        string_file_paths_to_qurllist(sources)
    );
}

template <list_of_sources sl>
QFuture<QList<Types::Track>>
batch_extract (const sl &sources)
{

    return batch_extract(
        string_file_paths_to_qurllist(sources)
    );
}

}
