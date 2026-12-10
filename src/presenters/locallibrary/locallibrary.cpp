#include "locallibrary.hpp"

#include "basicdiskio.hpp"
#include "defaultroles.hpp"
#include "l_locallibrary.hpp"
#include "mediatypes.hpp"
#include "songfactory.hpp"

#include "virtual/manager.hpp"
#include "virtual/mediatransforms.hpp"

#include <malloc.h>
#include <ranges>

namespace {

template <typename Range>
    requires std::ranges::input_range<Range>
            && std::same_as<std::ranges::range_value_t<Range>, QUrl>
QString join_urls(const Range &urls, const QString &separator)
{
    auto it = std::ranges::begin(urls);
    const auto end = std::ranges::end(urls);

    if (it == end) {
        return {};
    }

    QString joint = it->toString();
    ++it;

    for (; it != end; ++it) {
        joint += separator + it->toString();
    }

    return joint;
}

}

QList<Types::Track>
LocalLibraryLI::flattened () const
{
    auto dirs= items<Types::Directory>();

    QList<Types::Track> flattened_directories_tracks;
    flattened_directories_tracks.reserve(dirs.size());

    for (const Types::Directory &dir : dirs) { // quick conversion to avoid more boilerplate
        flattened_directories_tracks.append(dir.tracks);
    }

    return flattened_directories_tracks;
}

QStringList
LocalLibraryLI::flattened_sources () const
{
    return AbstractMediaSequence::sources<QList<Types::Track>>(flattened());
}

QFuture<void>
LocalLibraryLI::take_snapshot (const QUrl &dir_path)
{

    // Try to search if the directory already has a snapshot
    QPersistentModelIndex dir_index_to_refresh = AbstractMediaSequence::find(&Types::Directory::path, dir_path);

    std::optional<size_t> dir_index_opt = dir_index_to_refresh.row();

    // this is how we create an empty directory reference
    if (!dir_index_to_refresh.isValid() || !dir_index_opt.has_value()) {
        qCDebug(l_mediasequences) << "No snapshot in memory for this directory. Loading...";

        dir_index_to_refresh =
            append(Types::Directory {
                { .title=QUrl(dir_path).fileName() },
                dir_path
            });

        dir_index_opt = dir_index_to_refresh.row();
    }

    if (!dir_index_to_refresh.isValid() || !dir_index_opt.has_value()) {

        qCFatal (l_mediasequences) << "Could not create a simple empty directory snapshot on LocalLibraryLI queue. "
            << "This is a fatal error. Aborting.";
    }

    QFuture<QList<Types::Track>> extract_future = QtFuture::makeReadyValueFuture<QList<Types::Track>>({});

    if (!dir_path.isLocalFile()) {
        qCWarning(l_locallibrary) << "Snapshots of non local directories are not supported. Leaving empty.";
        return extract_future;
    }

    pointed_to<Types::Directory &>(
        dir_index_to_refresh,
        [&dir_path, &extract_future](Types::Directory &target_dir) -> void {
            // Everything is compared as QUrl, the type of Track::source
            QList<QUrl> on_disk;

            // To support non-local sources, dir_path would have to be able to read those
            // external sources, or the player would have to download them and copy to a
            // tmpdir on its own, which is currently out of scope.

            for (const QString &raw : diskio::list_dir(dir_path.toLocalFile(), true)) // recursive
                on_disk.append(QUrl::fromLocalFile(raw));
            const QSet<QUrl> on_disk_set(on_disk.cbegin(), on_disk.cend());

            QSet<QUrl> known;
            known.reserve(target_dir.tracks.size());
            for (const Types::Track &t : std::as_const(target_dir.tracks))
                known.insert(t.source);

            // known splits into still-on-disk (kept) and gone (doomed); new files are
            // the rest of the disk, so no group overlaps another
            QSet<QUrl> doomed = known;
            doomed.subtract(on_disk_set);

            QList<QUrl> not_yet_loaded; // keeps the disk order
            for (QUrl &source : on_disk)
                if (!known.contains(source))
                    not_yet_loaded.append(std::move(source));

            target_dir.remove_sources(doomed);

            // avoid unnecessarily triggering a thread if everything is up to date
            if (not_yet_loaded.isEmpty()) {
                return;
            }

            qCDebug(l_mediasequences) << "Reading directory: " << target_dir.path;

            extract_future = song_factory::batch_extract (not_yet_loaded);
        }
    );

    // Ask song_factory to extract the metadata of tracks, all at once
    return extract_future.then(this, [this, dir_index_to_refresh](QList<Types::Track> tracks) {

            //  re-resolve the target directory in case it has been modified in anyway while pointed_to remained unlocked
            auto did_execute = pointed_to<Types::Directory &>(
                dir_index_to_refresh,
                [&tracks](Types::Directory &target_dir) -> bool {
                    target_dir.upsert(std::move(tracks));
                    target_dir.tracks = MediaTransforms::sort_by(&Types::Track::title, target_dir.tracks);
                    return true;
                }
            );

            if (did_execute) {
                emit dataChanged(dir_index_to_refresh, dir_index_to_refresh);
            } else {
                qCDebug(l_mediasequences) << "Directory was unmapped while metadata extraction was in progress.";
            }
        })
        .onFailed(this, [this] {
            qCWarning(l_mediasequences) << "Batch song load failed for a directory; its tracks list was left unchanged.";
        });
}

QFuture<void>
LocalLibraryLI::take_snapshots (const QSet<QUrl> &paths)
{

    QList<QFuture<void>> snapshot_futures;
    snapshot_futures.reserve(paths.size());

    for (const QUrl &dir_path : paths) {
        snapshot_futures.append(
            take_snapshot(dir_path)
        );
    }

    return QtFuture::whenAll(snapshot_futures.begin(), snapshot_futures.end());
}

QFuture<void>
LocalLibraryLI::refresh ()
{
    // This is a full refresh.

    using st = configuration::setting;

    QStringList raw_dirlist = cm->fetch_setting(
        st::known_music_directories
    ).value_or({});

    QSet<QUrl> dirlist;
    dirlist.reserve(raw_dirlist.length());
    std::ranges::transform(
        raw_dirlist,
        std::inserter(dirlist, dirlist.end()),
        [](const QString &dir) {
            return QUrl::fromUserInput(dir);
        }
    );

    // not listed anymore in the config file
    remove_if<Types::Directory>([&dirlist](const Types::Directory &dir) {
        return !dirlist.contains(dir.path);
    });

    // non local is not yet supported
    dirlist.removeIf([](const QUrl &prolly_local) { return !prolly_local.isLocalFile(); });

    return take_snapshots(dirlist).then(this, [this, dirlist]() {
        // trim up the massive thread memory burden created by the extraction
        malloc_trim(0);

        // paths() as a set
        QSet<QUrl> inmemorypaths;
        std::ranges::transform(
            paths(),
            std::inserter(inmemorypaths, inmemorypaths.end()),
            std::identity{}
        );

        Q_ASSERT_X(
            inmemorypaths == dirlist,
            "LocalLibraryLI::refresh",
            QString("Something went wrong when refreshing the directories subscribed to the library.\n"
                "Library list of audio track paths in memory:\n"
                "%1\n"
                "Music directories listed by user:\n"
                "%2\n").arg(join_urls(inmemorypaths, ", "), join_urls(dirlist, ", ")).toUtf8().constData()
        );

        emit refreshFinished();
    });
}

QList<QUrl>
LocalLibraryLI::paths ()
{
    // .path of all items that are Types::Directory
    QList<Types::Directory> dir_items = items<Types::Directory>();

    QList<QUrl> dir_paths;
    dir_paths.reserve(dir_items.size());

    for (Types::Directory &dir : dir_items) {
        dir_paths.push_back(std::move(dir.path));
    }

    return dir_paths;
}

LocalLibraryLI::LocalLibraryLI(QObject *parent, std::shared_ptr<configuration::manager> confmanager)
    : AbstractMediaSequence (parent, container_roles),
      cm(std::move(confmanager))
{
}
