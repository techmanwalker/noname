#pragma once

#include "listproxybase.hpp"
#include "mediatypes.hpp"
#include "virtual/shortcutslist.hpp"

#include <QtQmlIntegration>
#include <QIdentityProxyModel>

class ShortcutsListProxy : public QIdentityProxyModel,
                           public ListProxyBase<ShortcutsListProxy, ShortcutsList, Types::Track>
{
    Q_OBJECT
    QML_NAMED_ELEMENT(ShortcutsList)
    QML_SINGLETON

public:
    using QIdentityProxyModel::QIdentityProxyModel;

    Q_INVOKABLE Types::Track itemAt(int idx) const { return item_at(idx); }
};
