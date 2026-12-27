#pragma once

#include "listproxybase.hpp"
#include "mediatypes.hpp"

#include "virtual/playbackhistory.hpp"

#include <QIdentityProxyModel>
#include <QtQmlIntegration/qqmlintegration.h>

class PlaybackHistoryProxy : public QIdentityProxyModel,
                             public ListProxyBase<PlaybackHistoryProxy, PlaybackHistory, Types::Track>
{
    Q_OBJECT
    QML_NAMED_ELEMENT(PlaybackHistory)
    QML_SINGLETON

public:
    using QIdentityProxyModel::QIdentityProxyModel;

    Q_INVOKABLE Types::Track itemAt(int idx) const { return item_at(idx); }
};
