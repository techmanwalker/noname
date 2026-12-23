#pragma once

#include "virtual/locallibrary.hpp"

#include <QIdentityProxyModel>
#include <QtQmlIntegration>

#include "listproxybase.hpp"

class LocalLibraryProxy : public QIdentityProxyModel,
                          public ListProxyBase<LocalLibraryProxy, LocalLibrary>
{
    Q_OBJECT
    QML_NAMED_ELEMENT(LocalLibrary)
    QML_SINGLETON

public:
    explicit LocalLibraryProxy(QObject *parent = nullptr) : QIdentityProxyModel(parent) {
        forward(SIGNAL(refresh_finished()), SIGNAL(refreshFinished()));
    }

    Q_INVOKABLE QFuture<void> refresh() {
        return call_or(QtFuture::makeReadyVoidFuture(), &LocalLibrary::refresh);
    }
    Q_INVOKABLE QList<Types::Track> flattened() const {
        return call(&LocalLibrary::flattened);
    }
    Q_INVOKABLE QStringList flattenedSources() const {
        return call(&LocalLibrary::flattened_sources);
    }

    Q_INVOKABLE QList<Types::Artist> artists() const {
        return call (&LocalLibrary::artists);
    }

    Q_INVOKABLE QList<Types::Album> albums() const {
        return call (&LocalLibrary::albums);
    }

    // the Folders list is this model: its rows are Types::Directory under the "model" role
    Q_INVOKABLE Types::Directory itemAt(int row) const {
        return call (&LocalLibrary::item_at, row);
    }

    Q_INVOKABLE QString knownMusicDirectoriesListPath () const {
        return call (&LocalLibrary::known_music_directories_path);
    }

signals:
    void refreshFinished();
};
