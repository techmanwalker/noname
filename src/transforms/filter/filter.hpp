#pragma once

#include "virtual/mediatransforms.hpp"

// forward declaration
class MediaFilterLIPrivate;


class MediaTransformsLI : public MediaTransforms
{

public:
    explicit MediaTransformsLI();

    search_job search (const QString &query, QObject *sourceModel) override;
    search_job search (const QString &query, const QList<Types::Track> &song_list);

private:

    std::shared_ptr<MediaFilterLIPrivate> m_internal;
};
