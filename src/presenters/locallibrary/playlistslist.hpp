#pragma once

#include "abstractmediasequence.hpp"
#include "basicsequenceops.hpp"
#include "mediatypes.hpp"

#include "virtual/confmanager.hpp"
#include "virtual/playlistslist.hpp"

#include <memory>

// prolly models like this and PlaylistsList could be templated to avoid
// repeating code but somehow Qt has issues with templated QObjects :\

// Intended to end up showing in the Start page showing shortcuts to your favorite music.
class PlaylistsListLI :
    public AbstractMediaSequence,
    public BasicSequenceOps<PlaylistsListLI, Types::Playlist>,
    public PlaylistsList
{
    Q_OBJECT
    Q_INTERFACES(PlaylistsList)

public:
    explicit PlaylistsListLI(QObject *parent, std::shared_ptr<configuration::manager> confmanager);

    QPersistentModelIndex append (Types::Playlist) = delete;
    template <media_sequence container>
    QList<QPersistentModelIndex> batch_append (container) = delete;

    USING_SEQUENCE_OPS(PlaylistsListLI, Types::Playlist);
    using AbstractMediaSequence::clear;
    QList<Types::Playlist> items () const override;

    bool pointed_to (const QPersistentModelIndex &idx, std::function<bool(const Types::Playlist &)> callback) override;

    static QString file_path_by_name (const QString &name);
    static QString name_by_file_path (const QString &path);

    QFuture<bool> save_playlist_to_disk (const QString &name, QList<QUrl> sources) override;
    QFuture<bool> delete_playlists (const QStringList &names) override;

    QFuture<bool> rename_playlist (const QString &src, const QString &dest) override;

public slots:
    // shorthand
    QFuture<void> refresh () override;

signals:
    void refresh_finished();

private:
    std::shared_ptr<configuration::manager> cm;
    quint64 m_refresh_generation = 0; // bumped per refresh; stale continuations discard their results

    static QDir directory ();
};
