#include "abstractmediasequence.hpp"
#include "virtual/audioengine.hpp"

#include "playqueue.hpp"
#include "playqueuesequence.hpp"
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
    sequence::State                         state;
    std::shared_ptr<configuration::manager> cm;
    std::shared_ptr<audio_engine>           ae;
    std::shared_ptr<PlaylistsList>          pl;

    PlayQueueLIPrivate(
        std::shared_ptr<configuration::manager> confmanager,
        std::shared_ptr<audio_engine>           audioengine,
        std::shared_ptr<PlaylistsList>          playlistslist
    ) :
        cm(std::move(confmanager)),
        ae(std::move(audioengine)),
        pl(std::move(playlistslist))
    {}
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
    std::shared_ptr<audio_engine>           audioengine,
    std::shared_ptr<PlaylistsList>          playlistslist
)
    : QIdentityProxyModel(parent),
      m_d(std::make_unique<PlayQueueLIPrivate> (confmanager, audioengine, playlistslist))
{
    // There are two lists behind this queue (the source and its shuffled view) and only the
    // sequence namespace may touch them. We present whatever it projects.
    setSourceModel(sequence::projection(m_d->state));

    sequence::on_count_changed(m_d->state, this, [this] { emit count_changed(); });

    connect (this, &PlayQueueLI::count_changed,
            this, &PlayQueueLI::handle_zero_item_count);

    connect (this, &PlayQueueLI::count_changed,
            this, &PlayQueueLI::preload_next_track_whenever_possible);

    connect (this, &PlayQueueLI::track_changed,
            this, &PlayQueueLI::preload_next_track_whenever_possible);

    connect (this, &PlayQueueLI::repeat_changed,
            this, &PlayQueueLI::preload_next_track_whenever_possible);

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
    return sequence::items(m_d->state); // projected order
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
    return sequence::item_count(m_d->state);
}

void
PlayQueueLI::clear ()
{
    sequence::clear(m_d->state);
}

QFuture<void>
PlayQueueLI::batch_append (const QList<QUrl> &sources)
{
    return song_factory::batch_extract(sources).then(this, [this] (QList<Types::Track> to_append) {
        sequence::batch_append(m_d->state, std::move(to_append));
    });

    // append is done at the end of both projections, playhead remains unchanged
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
        sequence::spawn(m_d->state, std::move(to_spawn));

        // the reshuffle emits nothing the queue listens to: QML must re-read the playhead
        // and the upcoming track changed
        emit track_changed();
    });
}

bool
PlayQueueLI::move_item(const QPersistentModelIndex &src, const QPersistentModelIndex &dest)
{
    if (src.model() != this || dest.model() != this) return false;

    if (!sequence::move_item(m_d->state,
                             QPersistentModelIndex(mapToSource(src)),
                             QPersistentModelIndex(mapToSource(dest)))) return false;

    // same track, maybe a different row: QML only re-reads PlayQueue.playhead on track_changed,
    // and the upcoming track may have changed
    emit track_changed();
    preload_next_track_whenever_possible();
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

    sequence::spawn(m_d->state, std::move(tracks));
    emit track_changed();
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

    sequence::batch_remove(m_d->state, mapped_indices);

    if (!playhead_doomed) return QtFuture::makeReadyVoidFuture();

    // no survivor behind the playhead (or none at all): fall back to the first row
    return switch_to(index(heir_row < rowCount() ? heir_row : 0, 0), false);
}

// Last position the queue bound; may lag the engine until handle_ab_boundary_crossed() runs.
QPersistentModelIndex
PlayQueueLI::playhead () const { return m_playhead; }

// Call only right after the queue itself bound the playhead. No-op in release.
void
PlayQueueLI::assert_playhead_in_sync_ () const
{
#ifndef QT_NO_DEBUG
    if (!m_playhead.isValid()) return;

    QUrl at_head;
    pointed_to(m_playhead, [&at_head](const Types::Track &song) { at_head = song.source; return true; });

    const QUrl actually_playing = m_d->ae->current_track_source();

    Q_ASSERT_X(at_head == actually_playing, "PlayQueueLI::assert_playhead_in_sync_",
        QStringLiteral("Playhead track is not the engine's track. Expected %1, got %2 (row %3).")
            .arg(actually_playing.toString(), at_head.toString(), QString::number(m_playhead.row())).toUtf8().constData());
#endif
}

void
PlayQueueLI::set_playhead_(const QPersistentModelIndex &to)
{
    // bookkeeping only, never touches the engine's tape
    m_playhead = to;
    preload_next_track_whenever_possible();
}

// must never fail while load returns QFuture<void>
QFuture<void>
PlayQueueLI::move_playhead_(const QPersistentModelIndex &to, bool play_afterwards)
{
    if (!to.isValid()) return QtFuture::makeReadyVoidFuture();

    Types::Track at_playhead {};

    bool executed = pointed_to(to, [&at_playhead](const Types::Track &prolly_requested) {
        at_playhead = prolly_requested;
        return true;
    });

    Q_ASSERT_X(
        executed && at_playhead.is_valid(),
        "PlayQueueLI::move_playhead_",
        "Attempted to move playhead, but the index pointed to an invalid position."
    );

    // unbound playhead + engine already holds this very track (CLI preempt): adopt it, don't decode again
    const bool engine_has_it = !m_playhead.isValid() &&
                               at_playhead.source == m_d->ae->current_track_source();

    QFuture<void> loaded = engine_has_it ? QtFuture::makeReadyVoidFuture()
                                         : m_d->ae->load(at_playhead);
    set_playhead_(to);

    assert_playhead_in_sync_(); // asserts if the playhead landed on the wrong spot

    emit track_changed();

    if (!play_afterwards) return loaded;

    // a newer load cancels `loaded`, so a superseded request never starts playback
    return loaded.then(this, [this] { m_d->ae->play(); });
}

void
PlayQueueLI::invalidate_playhead_()
{
    m_playhead = QPersistentModelIndex ();

    emit track_changed();
}

QFuture<void>
PlayQueueLI::switch_to(const Types::Track &song, bool play_afterwards)
{
    sequence::clear(m_d->state);
    sequence::batch_append(m_d->state, QList<Types::Track>{song});

    return move_playhead_(index(0, 0), play_afterwards);
}

QFuture<void>
PlayQueueLI::switch_to(const QPersistentModelIndex &song, bool play_afterwards)
{
    if (!song.isValid() || song.model() != this) return QtFuture::makeReadyValueFuture(false);

    if (song == playhead()) {
        return play_afterwards ? m_d->ae->play() : QtFuture::makeReadyVoidFuture();
    }

    // false: song was not valid
    Types::Track destination {};
    bool success = pointed_to(song, [this, song, &destination, play_afterwards](const Types::Track &prolly_song) {
        destination = prolly_song;
        return true;
    });

    if (!success || !destination.is_valid()) {
        return QtFuture::makeReadyVoidFuture();
    }

    return move_playhead_(song, play_afterwards);
}

QFuture<void>
PlayQueueLI::switch_to(size_t idx, bool play_afterwards)
{
    // rowCount() is a non-negative int, so once idx is below it the cast to int is lossless
    if (idx >= static_cast<size_t>(rowCount())) return QtFuture::makeReadyVoidFuture();

    return switch_to(index(static_cast<int>(idx), 0), play_afterwards);
}

QFuture<void>
PlayQueueLI::switch_to (const QUrl &source)
{
    return song_factory::extract(source).then(
        this,
        [this](Types::Track song) {
            (void) switch_to(std::move(song), true);
        }
    );
}

QFuture<void>
PlayQueueLI::qml_switch_to(const QModelIndex &song)
{
    return switch_to(QPersistentModelIndex(song), true);
}

QFuture<void>
PlayQueueLI::next ()
{
    if (!playhead().isValid()) {
        return switch_to(0, true);
    }

    QPersistentModelIndex upcoming = successor_of(playhead(), true);
    if (!upcoming.isValid()) {
        // equivalent
        handle_tape_ran_out();
    }

    return switch_to(upcoming, m_d->ae->get_playback_state() == audio_engine::playback_state::playing);
}

QFuture<void>
PlayQueueLI::prev (bool play_afterwards)
{
    return switch_to(predecessor_of(playhead()), play_afterwards);
}

QFuture<void>
PlayQueueLI::prev_at_end(quint64 stepback_ms, bool play_afterwards)
{
    if (!predecessor_of(playhead()).isValid()) {
        return m_d->ae->seek_to(0);
    }
    // step back
    QUrl prolly_not_the_same_track = m_d->ae->current_track_source();

    return prev().then(this, [this, prolly_not_the_same_track, play_afterwards, stepback_ms]() -> void {
        auto playhead_item_ref = query_metadata_for_source(m_d->ae->current_track_source());

        if (!playhead_item_ref.has_value()) {
            qCDebug(l_mediasequences) << "Current playing track not found on the queue.";
            return;
        }

        QFuture<void> seek_future;

        if (prolly_not_the_same_track == playhead_item_ref->source) {
            // still same track, seek back to beginning
            seek_future = m_d->ae->seek_to(0);
        }

        Q_ASSERT_X(m_d->ae->current_track_source() == playhead_item_ref.value().source,
            "PlayQueueLI::prev_at_end",
            "The supposed playhead track reference is not the current track according to audio_engine."
        );

        quint64 track_duration = playhead_item_ref.value().duration;

        if (stepback_ms < track_duration) {
            seek_future = m_d->ae->seek_to(track_duration - stepback_ms);
        } else [[unlikely]] {
            seek_future = m_d->ae->seek_to(0);
        }

        seek_future.then(this, [this, play_afterwards]() {
            if (play_afterwards) {
                m_d->ae->play();
            }
        });
    });
}

QFuture<void>
PlayQueueLI::preload_next_track_whenever_possible ()
{
    const QPersistentModelIndex upcoming = successor_of(playhead());

    if (!upcoming.isValid()) {
        return m_d->ae->undo_prepare_next_track();
    }

    Types::Track target {};
    const bool found = pointed_to(upcoming, [&target](const Types::Track &song_item) {
        target = song_item;
        return true;
    });

    // nothing to do: not found, or already prepared
    if (!found || m_d->ae->next_track_prepared_source() == target.source)
        return QtFuture::makeReadyVoidFuture();

    return m_d->ae->prepare_next_track(target).then(this, [] {
        qCDebug(l_mediasequences) << "Next song was successfully preloaded to play next.";
    });
}

QPersistentModelIndex
PlayQueueLI::find_by_source(const QUrl &needle)
{
    return QPersistentModelIndex(mapFromSource(sequence::find_by_source(m_d->state, needle)));
}

std::optional<Types::Track>
PlayQueueLI::query_metadata_for_source(const QUrl &needle) const
{
    std::optional<Types::Track> result = std::nullopt;

    const bool success = sequence::pointed_to(
        m_d->state,
        sequence::find_by_source(m_d->state, needle),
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
    return sequence::to_source(m_d->state, mapToSource(mine));
}

QPersistentModelIndex
PlayQueueLI::predecessor_of (const QPersistentModelIndex &mine) const
{
    // the predecessor of an invalid playhead is the last item
    // a negative index is never valid
    if (!m_playhead.isValid()) return QPersistentModelIndex (index (item_count() - 1, 0));

    return QPersistentModelIndex(mapFromSource(sequence::predecessor_of(m_d->state, mapToSource(mine))));
}

QPersistentModelIndex
PlayQueueLI::successor_of (const QPersistentModelIndex &mine, bool strict) const
{
    const QPersistentModelIndex upcoming_from_sequence =
        mapFromSource(sequence::successor_of(m_d->state, mapToSource(mine)));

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
    return sequence::shuffled(m_d->state);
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

    sequence::set_shuffled(m_d->state, enabled, lead);

    emit shuffle_changed();
    emit track_changed(); // same track, different row: QML must re-read PlayQueue.playhead
    preload_next_track_whenever_possible(); // the upcoming track changed
}

PlayQueueLI::repeat_mode PlayQueueLI::repetition() const { return m_repetition; }
void PlayQueueLI::set_repeat_mode(PlayQueueLI::repeat_mode mode)
                                                         { m_repetition = mode; emit repeat_changed(); }

bool
PlayQueueLI::pointed_to (const QPersistentModelIndex &idx, std::function<bool(const Types::Track &)> callback) const
{
    return sequence::pointed_to(m_d->state, QPersistentModelIndex(mapToSource(idx)), callback);
}

QFuture<bool>
PlayQueueLI::save_as_playlist_to_disk (const QString &name)
{
    return m_d->pl->save_playlist_to_disk(name, sources());
}

// Handlers

void
PlayQueueLI::handle_ab_boundary_crossed ()
{
    // readback on natural progression of the tape which crossed to track B

    // the engine already crossed to B, just follow it
    // do not use the asserted playhead(), the assert below exists for that
    set_playhead_(successor_of(m_playhead));

#ifndef QT_NO_DEBUG
    Q_ASSERT_X(m_playhead.isValid(), "PlayQueueLI::handle_ab_boundary_crossed",
            "The engine crossed to B, but the queue has no successor to follow it.");
    assert_playhead_in_sync_(); // asserts if the playhead landed on the wrong spotg spot
#endif

    emit track_changed();
}

QFuture<void>
PlayQueueLI::handle_tape_ran_out()
{
    qCDebug (l_mediasequences) << "The chain of preloaded tracks has finished.";

    const QPersistentModelIndex upcoming = successor_of(playhead());

    // nothing follows: stop() unloads A and drops B by itself
    if (!upcoming.isValid()) return m_d->ae->stop();

    return switch_to(upcoming, true);   // the RT thread paused the ring when the tape ran out
}

void
PlayQueueLI::handle_zero_item_count ()
{
    if (item_count() == 0) (void) m_d->ae->stop();
}

void
PlayQueueLI::handle_engine_track_changed()
{
    // the playhead mirrors A: nothing loaded, nothing to point at
    if (m_d->ae->current_track_source().isEmpty()) invalidate_playhead_();
}
