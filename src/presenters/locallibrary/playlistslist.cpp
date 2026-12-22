#include "playlistslist.hpp"

#include "basicdiskio.hpp"
#include "defaultroles.hpp"
#include "mediatypes.hpp"
#include "songfactory.hpp" // IWYU pragma: keep
#include "standardpaths.hpp"

#include "l_locallibrary.hpp"

#include "virtual/confmanager.hpp"

#include <QtConcurrent/QtConcurrent>

PlaylistsListLI::PlaylistsListLI(QObject *parent, std::shared_ptr<configuration::manager> confmanager)
    : AbstractMediaSequence(parent, container_roles),
      cm(std::move(confmanager))
{}

QDir
PlaylistsListLI::directory()
{
    return QDir(standardpaths::dir(standardpaths::standard_dirs::playlists));
}

bool
PlaylistsListLI::pointed_to (const QPersistentModelIndex &idx, std::function<bool(const Types::Playlist &)> callback)
{
    return BasicSequenceOps<PlaylistsListLI, Types::Playlist>::pointed_to(idx, std::move(callback));
}

QList<Types::Playlist>
PlaylistsListLI::items () const
{
    return BasicSequenceOps<PlaylistsListLI, Types::Playlist>::items();
}

QString
PlaylistsListLI::file_path_by_name(const QString &name)
{
    return directory().filePath(name);
}

QString
PlaylistsListLI::name_by_file_path(const QString &path)
{
    return QFileInfo(path).fileName();
}

QFuture<void>
PlaylistsListLI::refresh ()
{
    const quint64 generation = ++m_refresh_generation;

    // Keyed by the path a title maps to, on both sides: the title drops the file's
    // extension, so the file's own path would never match the model's
    QSet<QUrl> known;
    for (const Types::Playlist &playlist : items())
        known.insert(QUrl::fromLocalFile(file_path_by_name(playlist.title)));

    // Every text file containing one path by line counts as a playlist
    QSet<QUrl> fresh;
    QHash<QUrl, QString> file_of; // key -> the file to read
    for (const QString &file : diskio::list_dir(directory().path(), true)) {
        const QUrl key = QUrl::fromLocalFile(file_path_by_name(QFileInfo(file).baseName()));
        fresh.insert(key);
        file_of.insert(key, file);
    }

    const diskio::url_delta delta = diskio::url_diff(known, fresh);

    // not on disk anymore: dropped with the results, not at the call
    QSet<QString> doomed;
    for (const QUrl &url : delta.removed)
        doomed.insert(name_by_file_path(url.toLocalFile()));

    QList<QFuture<void>> pending;
    pending.reserve(delta.added.size());

    for (const QUrl &playlist_key : delta.added) {
        const QString playlist_text = file_of.value(playlist_key);
        const QStringList song_paths = diskio::read_lines(playlist_text).value_or({});

        pending.append(song_factory::batch_extract(song_paths).then(
            this,
            [playlist_text, generation, this](QList<Types::Track> tracks_of_playlist) {
                if (generation != m_refresh_generation) return; // a newer refresh superseded this one

                // song_factory reads the metadata for each path
                Types::Playlist playlist {
                    QFileInfo(playlist_text).baseName(),
                    std::move(tracks_of_playlist),
                };

                // load into memory
                batch_upsert<QString>(&Types::Playlist::title, std::move(playlist));
            }
        ));
    }

    // Finishes once every continuation above has run (or been cancelled).
    return QtFuture::whenAll(pending.begin(), pending.end()).then(this, [this, generation, doomed = std::move(doomed)](QList<QFuture<void>> futures) -> void {
        Q_UNUSED(futures)

        if (generation != m_refresh_generation) return;

        remove_if<Types::Playlist>([&doomed](const Types::Playlist &playlist) {
            return doomed.contains(playlist.title);
        });

        // sort at generation time
        sort_by<Types::Playlist, QString> (&Types::Playlist::title, false);

        emit refresh_finished();
    });
}

QFuture<bool>
PlaylistsListLI::save_playlist_to_disk(const QString &name, QList<QUrl> sources)
{
    QStringList source_lines;

    for (QUrl source: sources) {
        // treat paths with no schema as local files
        source_lines.append(
            source.isLocalFile() ?
                source.toLocalFile() :
                source.toString()
        );
    }

    // commit the write to disk, wait for the future as needed
    return diskio::write_lines(
        file_path_by_name(name),
        source_lines
    ).then(this, [this](bool success) {
        refresh();
        return success;
    });
}

QFuture<bool>
PlaylistsListLI::delete_playlists (const QStringList &names)
{
    return QtConcurrent::run([names]() -> bool {
            bool all_succeeded { true };

            for (const QString &name : names) {
                if (!diskio::move_to_trash(file_path_by_name(name))) {
                    qCDebug(l_locallibrary) << "Deleting playlist" << name << "failed.";
                    all_succeeded = false;
                }
            }

            return all_succeeded;
        }
    ).then(this, [this](bool all_succeeded) {
        refresh();
        return all_succeeded;
    });
}

QFuture<bool>
PlaylistsListLI::rename_playlist (const QString &src, const QString &dest)
{
    return QtConcurrent::run([src, dest] {
        return diskio::rename_file(
            file_path_by_name(src),
            file_path_by_name(dest)
        );
    }).then(this, [this] (bool success) {
        refresh();
        return success;
    });
}
