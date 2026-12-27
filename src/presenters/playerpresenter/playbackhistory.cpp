#include "playbackhistory.hpp"

#include "basicdiskio.hpp"
#include "standardpaths.hpp"
#include "songfactory.hpp" // IWYU pragma: keep
#include "playlistsequence.hpp"
#include "sequenceprojector.hpp"
#include "reverse.hpp"

#include <QCoreApplication>

class PlaybackHistoryLIPrivate
{
public:
    // Written to directly; the projector presents it newest first
    PlaylistSequence                     sequence;
    SequenceProjector<ReverseProjection> projector { sequence };
};

PlaybackHistoryLI::~PlaybackHistoryLI() = default;

bool
PlaybackHistoryLI::pointed_to (const QPersistentModelIndex &idx,
                               std::function<bool(const Types::Track &)> callback)
{
    return m_d->projector.pointed_to<Types::Track>(QPersistentModelIndex(mapToSource(idx)), std::move(callback));
}

PlaybackHistoryLI::PlaybackHistoryLI (QObject *parent)
    : QIdentityProxyModel(parent),
      m_d(std::make_unique<PlaybackHistoryLIPrivate>())
{
    setSourceModel(m_d->projector.projection());
    // save while the application is still alive
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit,
            this, &PlaybackHistoryLI::commit);
}

QString
PlaybackHistoryLI::history_file_path()
{
    return standardpaths::file(standardpaths::standard_files::playbackhistory);
}

QFuture<void>
PlaybackHistoryLI::boot ()
{
    QStringList history_lines = diskio::read_lines(history_file_path()).value_or({});

    return song_factory::batch_extract(history_lines).then(this,
            [this](QList<Types::Track> history_tracks_from_file) {
                m_d->sequence.batch_append(std::move(history_tracks_from_file));
            }
    );
}

QFuture<void>
PlaybackHistoryLI::stage (const QUrl &new_track_url)
{
    new_staged_tracks.append(new_track_url);
    return song_factory::extract(new_track_url).then(this,
        [this](Types::Track new_track) {
            m_d->sequence.append(std::move(new_track));
        }
    );
}

QFuture<bool>
PlaybackHistoryLI::commit ()
{
    QStringList lines_to_append;
    for (const QUrl &to_append : new_staged_tracks) {
        lines_to_append.append(to_append.toString());
    }

    return diskio::append_lines(history_file_path(), lines_to_append);
}
