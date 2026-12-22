#pragma once

#include <QFuture>
#include <QHash>
#include <QLoggingCategory>
#include <QReadWriteLock>
#include <QString>
#include <QUrl>

#include "virtual/confmanager.hpp"

namespace configuration {

Q_DECLARE_LOGGING_CATEGORY(l_configuration)

class managerLI : public QObject, public manager
{
    Q_OBJECT

public:
    explicit managerLI(QObject *parent);
    ~managerLI() override = default;

    QString location (setting s) const override;

    std::optional<QStringList> fetch_setting (setting s) override;

    // its QFuture means when the new content has finished writing to disk
    QFuture<bool> write_setting (setting s, const QStringList &lines) override;

private:
    mutable QReadWriteLock m_lock; // internal lock for threads within the same instance
};

}
