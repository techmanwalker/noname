#include "locallibrary.hpp"

#include "basicdiskio.hpp"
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
    auto dirs = items();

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

QFuture<Types::Directory>
LocalLibraryLI::take_snapshot (const QUrl &dir_path)
{
    // what the library knows now; a directory not seen before starts empty
    Types::Directory base {
        { .title=dir_path.fileName() },
        dir_path
    };

    pointed_to<const Types::Directory &>(
        AbstractMediaSequence::find(&Types::Directory::path, dir_path),
        [&base](const Types::Directory &known) { base = known; }
    );

    if (!dir_path.isLocalFile()) {
        qCWarning(l_locallibrary) << "Snapshots of non local directories are not supported. Leaving empty.";
        return QtFuture::makeReadyValueFuture(std::move(base));
    }

    // Everything is compared as QUrl, the type of Track::source.
    // Non local sources would have to be downloaded to a tmpdir first: out of scope.
    QList<QUrl> on_disk;
    for (const QString &raw : diskio::list_dir(dir_path.toLocalFile(), true)) // recursive
        on_disk.append(QUrl::fromLocalFile(raw));
    const QSet<QUrl> on_disk_set(on_disk.cbegin(), on_disk.cend());

    QSet<QUrl> known;
    known.reserve(base.tracks.size());
    for (const Types::Track &t : std::as_const(base.tracks))
        known.insert(t.source);

    // known splits into still-on-disk (kept) and gone (doomed); new files are
    // the rest of the disk, so no group overlaps another
    QSet<QUrl> doomed = known;
    doomed.subtract(on_disk_set);

    QList<QUrl> not_yet_loaded; // keeps the disk order
    for (QUrl &source : on_disk)
        if (!known.contains(source))
            not_yet_loaded.append(std::move(source));

    base.remove_sources(doomed);

    // avoid unnecessarily triggering a thread if everything is up to date
    if (not_yet_loaded.isEmpty())
        return QtFuture::makeReadyValueFuture(std::move(base));

    qCDebug(l_mediasequences) << "Reading directory: " << base.path;

    return song_factory::batch_extract(not_yet_loaded)
        .then(this, [base](QList<Types::Track> tracks) {
            Types::Directory updated = base;
            updated.upsert(std::move(tracks));
            updated.tracks = MediaTransforms::sort_by(&Types::Track::title, updated.tracks);
            return updated;
        })
        .onFailed(this, [base] {
            qCWarning(l_mediasequences) << "Batch song load failed for a directory; keeping what was already known.";
            return base;
        });
}

QFuture<QList<Types::Directory>>
LocalLibraryLI::take_snapshots (const QSet<QUrl> &paths)
{
    QList<QFuture<Types::Directory>> snapshot_futures;
    snapshot_futures.reserve(paths.size());

    for (const QUrl &dir_path : paths)
        snapshot_futures.append(take_snapshot(dir_path));

    return QtFuture::whenAll(snapshot_futures.begin(), snapshot_futures.end())
        .then(this, [](QList<QFuture<Types::Directory>> done) {
            QList<Types::Directory> snapshots;
            snapshots.reserve(done.size());
            for (const QFuture<Types::Directory> &snapshot : done)
                snapshots.append(snapshot.result());
            return snapshots;
        });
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

    return take_snapshots(dirlist).then(this, [this, dirlist](QList<Types::Directory> snapshots) {
        batch_upsert(std::move(snapshots));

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
    QList<Types::Directory> dir_items = items();

    QList<QUrl> dir_paths;
    dir_paths.reserve(dir_items.size());

    for (Types::Directory &dir : dir_items) {
        dir_paths.push_back(std::move(dir.path));
    }

    return dir_paths;
}

LocalLibraryLI::LocalLibraryLI(QObject *parent, std::shared_ptr<configuration::manager> confmanager)
    : DirectoryList (parent),
      cm(std::move(confmanager))
{
}

QList<Types::Artist>
LocalLibraryLI::artists () const
{
    QList<Types::Track> all_tracks = flattened();

    std::unordered_map<QString, std::vector<int>> artists_and_indices = find_all_distinct(&Types::Track::artist, flattened());

    QList<Types::Artist> artists_and_tracks;

    for (auto &a : artists_and_indices) {
        QList<Types::Track> tracklist;

        // for each index listed as theirs
        for (size_t i : a.second) {
            tracklist.append(std::move(all_tracks[i]));
        }

        tracklist = MediaTransforms::sort_by<QString, Types::Track>(
            &Types::Track::title,
            std::move(tracklist)
        );

        artists_and_tracks.append({
            std::move(a.first),
            std::move(tracklist)
        });
    }

    artists_and_tracks =
        MediaTransforms::sort_by<QString, Types::Artist>(
            &Types::Artist::title,
            std::move(artists_and_tracks)
        );

    return artists_and_tracks;
}


QList<Types::Album>
LocalLibraryLI::albums () const
{
    QList<Types::Track> all_tracks = flattened();

    std::unordered_map<QString, std::vector<int>> albums_and_indices = find_all_distinct(&Types::Track::album, flattened());

    QList<Types::Album> albums_and_tracks;

    for (auto &a : albums_and_indices) {
        QList<Types::Track> tracklist;

        // for each index listed as theirs
        for (size_t i : a.second) {
            tracklist.append(std::move(all_tracks[i]));
        }

        tracklist = MediaTransforms::sort_by<QString, Types::Track>(
            &Types::Track::title,
            std::move(tracklist)
        );

        albums_and_tracks.append({
            std::move(a.first),
            std::move(tracklist)
        });
    }

    albums_and_tracks =
        MediaTransforms::sort_by<QString, Types::Album>(
            &Types::Album::title,
            std::move(albums_and_tracks)
        );

    return albums_and_tracks;
}

Types::Directory
LocalLibraryLI::itemAt(int row)
{
    // to mark as const, pointed_to should overload to mark itself as const when T is
    std::unique_ptr<Types::Directory> dptr;
    pointed_to<const Types::Directory &>(
        index(row, 0),
        [&dptr](const Types::Directory &dir) { dptr = std::make_unique<Types::Directory>(dir); }
    );

    return dptr ? *dptr : Types::Directory{};
}
