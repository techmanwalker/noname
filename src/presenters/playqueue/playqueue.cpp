#include "playqueue.hpp"

#include "playlistsequence.hpp"
#include "sequenceprojector.hpp"
#include "shuffle.hpp"

#include "songfactory.hpp"

#include "virtual/playlistslist.hpp"

#include <QLoggingCategory>
#include <QtAssert>

#include <memory>
#include <optional>

Q_LOGGING_CATEGORY(l_playqueue, "playqueue")

class PlayQueueLIPrivate
{
public:
    // Written to directly; the projector follows through the sequence's signals and presents.
    PlaylistSequence                     sequence;
    SequenceProjector<ShuffleProjection> projector;

    std::shared_ptr<configuration::manager> cm;
    std::shared_ptr<PlaylistsList>          pl;

    PlayQueueLIPrivate(
        std::shared_ptr<configuration::manager> confmanager,
        std::shared_ptr<PlaylistsList>          playlistslist
    ) :
        projector(sequence),
        cm(std::move(confmanager)),
        pl(std::move(playlistslist))
    {}

    // a new queue gets a new shuffle
    void spawn (QList<Types::Track> tracks)
    {
        sequence.batch_append(std::move(tracks));
        projector.rearrange<ShuffleProjection>(); // no-op while unshuffled
    }
};

namespace {

QString
repeat_mode_to_qstring (Repeat::Mode mode)
{
    using enum Repeat::Mode;
    switch (mode) {
        case off:
            return "off";
        case one:
            return "one";
        case all:
            return "all";
    }

    Q_UNREACHABLE();
}

std::optional<Repeat::Mode>
qstring_to_repeat_mode (const QString &prolly_mode)
{
    using enum Repeat::Mode;
    if (prolly_mode.isEmpty()) return std::nullopt;

    if (prolly_mode == "off") return off; else
        if (prolly_mode == "one") return one; else
            if (prolly_mode == "all") return all;

    return std::nullopt;
}

QString
shuffle_to_qstring (bool shuffle) {
    return shuffle ? "true" : "false";
}

std::optional<bool>
qstring_to_shuffle (const QString &shuffle) {
    if (shuffle.isEmpty()) return std::nullopt;

    if (shuffle == "true") return true; else
        if (shuffle == "false") return false;

    return std::nullopt;
}

}

PlayQueueLI::PlayQueueLI (
    QObject *parent,
    std::shared_ptr<configuration::manager> confmanager,
    std::shared_ptr<PlaylistsList>          playlistslist
)
    : QIdentityProxyModel(parent),
      m_d(std::make_unique<PlayQueueLIPrivate> (confmanager, playlistslist))
{
    // We write to the sequence and present what the projector makes of it.
    setSourceModel(m_d->projector.projection());

    connect(&m_d->sequence, &PlaylistSequence::count_changed, this, [this] { emit count_changed(); });

    // load shuffle and repeat from conf file
    const auto shuffle_lines = m_d->cm->fetch_setting(configuration::setting::shuffle)    .value_or({});
    const auto repeat_lines  = m_d->cm->fetch_setting(configuration::setting::repeat_mode).value_or({});

    // one line each, nothing else
    if (shuffle_lines.size() == 1) {
        const QString &firstline = shuffle_lines[0];
        std::optional<bool> prolly_shuffle = qstring_to_shuffle(firstline);

        if (prolly_shuffle.has_value()) set_shuffle(prolly_shuffle.value());
    }

    if (repeat_lines.size() == 1) {
        const QString &firstline = repeat_lines[0];
        std::optional<Repeat::Mode> prolly_mode = qstring_to_repeat_mode(firstline);

        if (prolly_mode.has_value()) set_repeat_mode(prolly_mode.value());
    }

    // persist on change; connected after the restore so loading doesn't write back
    connect (this, &PlayQueueLI::shuffle_changed, this, [this] {
        QStringList towrite = { shuffle_to_qstring(shuffled()) };
        qCDebug(l_playqueue) << "Writing setting to disk: shuffle: " << towrite;
        m_d->cm->write_setting(configuration::setting::shuffle, std::move(towrite));
    });
    connect (this, &PlayQueueLI::repeat_changed, this, [this] {
        QStringList towrite = { repeat_mode_to_qstring(repetition()) };
        qCDebug(l_playqueue) << "Writing setting to disk: repeat: " << towrite;
        m_d->cm->write_setting(configuration::setting::repeat_mode, std::move(towrite));
    });
}

PlayQueueLI::~PlayQueueLI() = default;

QList<Types::Track>
PlayQueueLI::items () const
{
    return m_d->projector.items<Types::Track>(); // projected order
}

QList<QUrl>
PlayQueueLI::sources() const
{
    QList<QUrl> uris;

    for (Types::Track item : items()) {
        uris.append(std::move(item.source));
    }

    return uris;
}

int
PlayQueueLI::item_count () const
{
    return m_d->sequence.rowCount();
}

void
PlayQueueLI::clear ()
{
    m_d->sequence.clear();
}

QFuture<void>
PlayQueueLI::batch_append (const QList<QUrl> &sources)
{
    return song_factory::batch_extract(sources).then(this, [this] (QList<Types::Track> to_append) {
        m_d->sequence.batch_append(std::move(to_append));
    });

    // the projection follows the sequence, playhead remains unchanged
}

QFuture<void>
PlayQueueLI::spawn_queue(const QStringList &sources)
{
    QList<QUrl> uri_sources;
    uri_sources.reserve(sources.size());

    for (const QString &source : sources) {
        uri_sources.emplace_back(QUrl::fromLocalFile(source));
    }

    return song_factory::batch_extract(uri_sources).then(this, [this] (QList<Types::Track> to_spawn) {
        m_d->spawn(std::move(to_spawn));

        emit playhead_changed(); // the reshuffle emits nothing the queue listens to
    });
}

bool
PlayQueueLI::move_item(const QPersistentModelIndex &src, const QPersistentModelIndex &dest)
{
    if (src.model() != this || dest.model() != this) return false;

    // an active stage moves alone; with none, the projection is the sequence: the real move
    if (!m_d->projector.move(QPersistentModelIndex(mapToSource(src)), QPersistentModelIndex(mapToSource(dest)),
            [this](const QPersistentModelIndex &s, const QPersistentModelIndex &d) { return m_d->sequence.move_item(s, d); })) return false;

    // same track, maybe a different row; the upcoming track may have changed
    emit playhead_changed();
    return true;
}

QFuture<void>
PlayQueueLI::respawn_queue (const QStringList &sources)
{
    clear();

    return spawn_queue(sources);
}

void
PlayQueueLI::respawn_queue(QList<Types::Track> tracks)
{
    clear();

    m_d->spawn(std::move(tracks));
    emit playhead_changed();
}

QFuture<void>
PlayQueueLI::batch_remove(const QList<QPersistentModelIndex> &indices)
{
    QList<QPersistentModelIndex> mapped_indices;
    mapped_indices.reserve(indices.size());

    QSet<int> doomed_rows; // projected rows, read before the removal shifts them

    for (const QPersistentModelIndex &idx : indices) {
        if (!idx.isValid()) continue;
        const QModelIndex seq = to_sequence(idx);
        if (!seq.isValid()) continue;
        mapped_indices.append(QPersistentModelIndex(seq));
        doomed_rows.insert(idx.row());
    }

    const bool playhead_doomed = m_playhead.isValid() && doomed_rows.contains(m_playhead.row());

    // After the removal the nearest survivor behind the playhead sits right after the
    // survivors that were in front of it
    int heir_row = 0;
    if (playhead_doomed) {
        const int doomed_in_front = std::ranges::count_if(doomed_rows,
            [this](int row) { return row < m_playhead.row(); });
        heir_row = m_playhead.row() - doomed_in_front;
    }

    m_d->sequence.batch_remove(mapped_indices);

    if (playhead_doomed) {
        emit playhead_changed(); // the persistent playhead died with its row

        // no survivor behind the playhead (or none at all): fall back to the first row
        emit playhead_removed(index_at(heir_row < rowCount() ? heir_row : 0));
    }

    return QtFuture::makeReadyVoidFuture();
}

// Last position the queue bound; may lag the engine until handle_ab_boundary_crossed() runs.
QPersistentModelIndex
PlayQueueLI::playhead () const { return m_playhead; }

QPersistentModelIndex
PlayQueueLI::index_at (int row) const
{
    return QPersistentModelIndex(index(row, 0));
}

void
PlayQueueLI::set_playhead (const QPersistentModelIndex &to)
{
    Q_ASSERT_X(!to.isValid() || to.model() == this, "PlayQueueLI::set_playhead",
               "Index from a foreign model.");
    if (to.isValid() && to.model() != this) return;

    m_playhead = to;
    emit playhead_changed();
}

QFuture<QPersistentModelIndex>
PlayQueueLI::replace_with (const QUrl &source)
{
    return song_factory::extract(source).then(this, [this] (Types::Track song) {
        m_d->sequence.clear();
        m_d->sequence.batch_append(QList<Types::Track>{std::move(song)});
        return index_at(0);
    });
}

QPersistentModelIndex
PlayQueueLI::find_by_source(const QUrl &needle)
{
    return QPersistentModelIndex(mapFromSource(m_d->projector.find(&Types::Track::source, needle)));
}

std::optional<Types::Track>
PlayQueueLI::query_metadata_for_source(const QUrl &needle) const
{
    std::optional<Types::Track> result = std::nullopt;

    const bool success = m_d->projector.pointed_to<Types::Track>(
        m_d->projector.find(&Types::Track::source, needle),
        [&result](const Types::Track &prolly_song) {
            result = prolly_song;
            return true;
        }
    );

    if (!success) return std::nullopt;

    return result;
}

QModelIndex
PlayQueueLI::to_sequence (const QModelIndex &mine) const
{
    return m_d->projector.to_source(mapToSource(mine));
}

QPersistentModelIndex
PlayQueueLI::predecessor_of (const QPersistentModelIndex &mine) const
{
    // the predecessor of an invalid playhead is the last item
    // a negative index is never valid
    if (!m_playhead.isValid()) return QPersistentModelIndex (index (item_count() - 1, 0));

    return QPersistentModelIndex(mapFromSource(m_d->projector.predecessor_of(mapToSource(mine))));
}

QPersistentModelIndex
PlayQueueLI::successor_of (const QPersistentModelIndex &mine, bool strict) const
{
    const QPersistentModelIndex upcoming_from_sequence =
        mapFromSource(m_d->projector.successor_of(mapToSource(mine)));

    if (strict) return upcoming_from_sequence;

    using enum PlayQueueLI::repeat_mode;

    // repeat mode changes what's upcoming
    switch (m_repetition) {
        case off:
            return upcoming_from_sequence;
        case one:
            return m_playhead;
        case all:
            return upcoming_from_sequence.isValid() ?
                upcoming_from_sequence :
                QPersistentModelIndex(index(0, 0));
    }

    Q_UNREACHABLE();
}

bool
PlayQueueLI::shuffled () const
{
    return m_d->projector.stage<ShuffleProjection>().active();
}

void
PlayQueueLI::set_shuffle (bool enabled)
{
    if (enabled == shuffled()) return;

    // The playing song leads the shuffled order, so "next" is a random upcoming track
    // instead of the song drifting to a random slot. Its index in the source is all
    // the proxy needs; it is only meaningful when enabling.
    const QPersistentModelIndex lead = enabled ? QPersistentModelIndex(to_sequence(playhead()))
                                               : QPersistentModelIndex();

    m_d->projector.set_active<ShuffleProjection>(enabled, lead);

    emit shuffle_changed();
    emit playhead_changed(); // same track, different row; the upcoming track changed
}

PlayQueueLI::repeat_mode PlayQueueLI::repetition() const { return m_repetition; }
void PlayQueueLI::set_repeat_mode(PlayQueueLI::repeat_mode mode)
                                                         { m_repetition = mode; emit repeat_changed(); }

bool
PlayQueueLI::pointed_to (const QPersistentModelIndex &idx, std::function<bool(const Types::Track &)> callback) const
{
    return m_d->projector.pointed_to<Types::Track>(QPersistentModelIndex(mapToSource(idx)), callback);
}

QFuture<bool>
PlayQueueLI::save_as_playlist_to_disk (const QString &name)
{
    return m_d->pl->save_playlist_to_disk(name, sources());
}
