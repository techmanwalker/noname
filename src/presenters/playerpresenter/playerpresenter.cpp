
#include "playerpresenter.hpp"

#include "logging/l_coverprovider.hpp"
#include "presentation/lightness.hpp"

#include "mediatypes.hpp"

#include "virtual/audioengine.hpp"
#include "virtual/coverstorage.hpp"
#include "virtual/confmanager.hpp"
#include "virtual/playqueue.hpp"

#include <QImage>
#include <QPointer>
#include <QtConcurrent/QtConcurrent>

#include <memory>
#include <optional>
#include <utility>

Q_LOGGING_CATEGORY(l_playerpresenter, "playerpresenter")

namespace {

std::optional<Types::Track>
track_at (const PlayQueue &pq, const QPersistentModelIndex &idx)
{
    std::optional<Types::Track> found;
    pq.pointed_to(idx, [&found](const Types::Track &t) { found = t; return true; });
    return found;
}

}

// Private constructor
PlayerPresenterLI::PlayerPresenterLI(
    QObject *parent,
    std::shared_ptr<configuration::manager> confmanager,
    std::shared_ptr<audio_engine> audioengine,
    std::shared_ptr<PlayQueue> playqueue,
    std::shared_ptr<WindowGeometry> windowgeometry,
    std::shared_ptr<cover_storage> coverstorage,
    std::shared_ptr<PlaybackHistory> history
)
    : QObject(parent),
      cm(std::move(confmanager)),
      ae(std::move(audioengine)),
      pq(std::move(playqueue)),
      wi(std::move(windowgeometry)),
      cs(std::move(coverstorage)),
      ph(std::move(history))
{
    connect (this, &PlayerPresenterLI::volume_changed,
             this, &PlayerPresenterLI::handle_volume_changed);

    connect (this, &PlayerPresenterLI::track_changed,
             this, &PlayerPresenterLI::stage_if_playing_);
    connect (this, &PlayerPresenterLI::playback_state_changed,
             this, &PlayerPresenterLI::stage_if_playing_);

    // load volume from conf file
    const auto lines = cm->fetch_setting(configuration::setting::volume).value_or({});

    // only the volume value, nothing else
    if (lines.size() == 1) {
        bool vOK = false; // was volume successfully read as an int?

        const int volume = lines[0].toInt(&vOK);

        if (vOK) {
            // audioengine will clamp it or manage however it is to be done
            set_volume(volume);
            m_last_nonzero_volume = volume;
        }
    }
}

// Getters block
// Last snapshot published by handle_track_changed(); may lag the engine by design.
const Types::Track & PlayerPresenterLI::current_track() const { return m_current_track; }

quint8  PlayerPresenterLI::volume()          const { return ae->current_volume();       }
bool    PlayerPresenterLI::is_media_loaded() const { return ae->is_a_track_loaded();    }

quint64
PlayerPresenterLI::position_ms () const
{
    const quint64 position = ae->current_position_ms();
    const bool    overran  = position > current_track().duration;

    // log when the overrun starts, not on every query
    const bool was_overrun = m_position_overran.exchange(overran);
    if (overran && !was_overrun)
        qCWarning(l_playerpresenter) << "The audio engine's position" << position
                                     << "ms is past the duration the presenter reports for"
                                     << current_track().source << "-" << current_track().duration << "ms";

    return position;
}

double
PlayerPresenterLI::lightness_of_ring (covers::lightness::lightness_types ring) const
{
    if (!m_lightness_awareness) return covers::lightness::default_lightness_value;

    return covers::lightness::ring_of(m_cover_lightness_rings, ring).value;
}

double PlayerPresenterLI::cover_nuclear_lightness() const { return lightness_of_ring(covers::lightness::lightness_types::nuclear); }
double PlayerPresenterLI::cover_centric_lightness() const { return lightness_of_ring(covers::lightness::lightness_types::centric); }
double PlayerPresenterLI::cover_midring_lightness() const { return lightness_of_ring(covers::lightness::lightness_types::midring); }
double PlayerPresenterLI::cover_borders_lightness() const { return lightness_of_ring(covers::lightness::lightness_types::borders); }

double PlayerPresenterLI::cover_pondered_lightness() const { return m_cover_pondered_lightness; }

bool PlayerPresenterLI::lightness_awareness() const { return m_lightness_awareness; }
void PlayerPresenterLI::set_lightness_awareness_enabled(bool enabled) { m_lightness_awareness = enabled; emit lightness_awareness_changed(); }

namespace {

// wrapper
struct luma_computation_results {
    covers::lightness::cover_rings     rings {};
    covers::lightness::lightness_table table {};
    double                             pondered_lightness {};
};

}

QFuture<void>
PlayerPresenterLI::recompute_lightness_levels(const Types::Track &backdrop_source)
{
    if (!m_lightness_awareness) return QtFuture::makeReadyVoidFuture();

    // Last call wins: kill the previous request (best effort) and bump the epoch
    // so that whatever it still delivers is discarded.
    m_lightness_values_future.cancel();
    const quint64 epoch = ++m_lightness_values_epoch;

    m_lightness_values_future = cs->resolve(backdrop_source.source, {0, 256});

    return m_lightness_values_future.then([epoch](QImage thumbnail) {
        using namespace covers::lightness;
        using enum lightness_types;

        covers::lightness::cover_rings rings;
        ring_of(rings, nuclear) = percentile_lightness(thumbnail, 65, 0.00, 0.15);
        ring_of(rings, centric) = percentile_lightness(thumbnail, 60, 0.15, 0.60);
        ring_of(rings, midring) = percentile_lightness(thumbnail, 60, 0.60, 0.80);
        ring_of(rings, borders) = percentile_lightness(thumbnail, 70, 0.80, 1.00);

        /*
        constexpr double precision = 17;

        using covers::lightness::lightness_types;

        qCDebug(l_playerpresenter) << "cover nuclear lightness: " << QString::number(ring_of(rings, nuclear).value, 'f', precision);
        qCDebug(l_playerpresenter) << "cover centric lightness: " << QString::number(ring_of(rings, centric).value, 'f', precision);
        qCDebug(l_playerpresenter) << "cover midring lightness: " << QString::number(ring_of(rings, midring).value, 'f', precision);
        qCDebug(l_playerpresenter) << "cover borders lightness: " << QString::number(ring_of(rings, borders).value, 'f', precision);

        qCDebug(l_playerpresenter) << "pondered cover lightness: " << QString::number(cover_pondered_lightness, 'f', precision);
        */

        return luma_computation_results {
            .rings=rings,
            .table=covers::lightness::lightness_table_of_image(thumbnail),
            .pondered_lightness=covers::lightness::pondered_lightness(rings)
        };
    }).then(this, [this, epoch](luma_computation_results results) {
        if (epoch != m_lightness_values_epoch) { return; }

        m_cover_lightness_rings    = results.rings;
        m_cover_lightness_table    = results.table;
        m_cover_pondered_lightness = results.pondered_lightness;

        emit lightness_levels_changed();
    });
}

double
PlayerPresenterLI::backdrop_lightness_for_rect (QRect rect) const
{
    return m_cover_lightness_table.backdrop_lightness_for_rect (rect, QSize { wi->width(), wi->height() });
}

PlayerPresenterLI::PlaybackState
PlayerPresenterLI::playback_state() const
{
    return ae->get_playback_state();
}


QFuture<void>
PlayerPresenterLI::seek_to(quint64 position_ms) const
{
    // If we touch this code path, it means that the user has moved the playhead manually.
    return ae->seek_to(position_ms);
}

QFuture<void>
PlayerPresenterLI::relative_seek(qint64 ms)
{
    // upper clamp only, the engine clamps for step resulting in negative position
    quint64 current_position = position_ms();
    quint64 track_duration = m_current_track.duration;
    qint64 ms_abs = std::abs(ms);

    // back/forward stepping by ms would wrap around or misbehave
    bool over_max_limit  = ms > 0 &&
        (current_position + ms_abs > track_duration ||  // seeked over track
         current_position + ms_abs < current_position); // wrap around, ms > 0

    if (over_max_limit) {
        return next();
    }

    // its counterpart, where seeking lands before 0, is a signal
    // audio_engine_LI::relative_seek_before_zero_performed

    return ae->relative_seek(ms);
}

QFuture<void>
PlayerPresenterLI::set_volume(quint8 volume) const
{
    return ae->set_volume(volume);
}

QFuture<void>
PlayerPresenterLI::raise_lower_volume(qint8 step) const
{
    // volume() + step is computed in int (integer promotion): range -128..327, no overflow
    const int target_volume = volume() + step;

    // the audioengine already clamps the target percent but needs quint8
    return set_volume(static_cast<quint8>(std::clamp(target_volume, 0, 100)));
}

QFuture<void>
PlayerPresenterLI:: toggle_mute() const
{
    return set_volume(
        volume() > 0 ? 0 : m_last_nonzero_volume
    );
}

QFuture<bool>
PlayerPresenterLI::save_volume () const
{

    return cm->write_setting (
        configuration::setting::volume,
        { QString::number(volume()) }
    );

}

// --- Playback controls ---

// Proxies for QML to be able to perform play, pause and more actions
QFuture<void>
PlayerPresenterLI::play()
{
    // if the playhead does not point to anything, play what's next (which is the beginning)
    if (!pq->playhead().isValid() && pq->item_count() > 0) {
        return switch_to_row(0, true);
    }

    return ae->play();
}

QFuture<void>
PlayerPresenterLI::pause() const
{
    return ae->pause();
}

QFuture<void>
PlayerPresenterLI::stop() const
{
    return ae->stop();
}

QFuture<void>
PlayerPresenterLI::next()
{
    // nothing selected: what's next is the beginning
    if (!pq->playhead().isValid()) return switch_to_row(0, true);

    const QPersistentModelIndex upcoming = pq->successor_of(pq->playhead(), true);
    if (!upcoming.isValid()) return ae->stop();

    return move_playhead_(upcoming, playback_state() == PlaybackState::playing);
}

QFuture<void>
PlayerPresenterLI::prev()
{
    const QPersistentModelIndex before = pq->predecessor_of(pq->playhead());

    if (ae->current_position_ms() > 5000 || !before.isValid()) {
        return ae->seek_to(0);
    }

    return move_playhead_(before, false);
}

QFuture<void>
PlayerPresenterLI::switch_to_row (size_t row, bool play_afterwards)
{
    // item_count() is a non-negative int, so once row is below it the cast is lossless
    if (row >= static_cast<size_t>(pq->item_count())) return QtFuture::makeReadyVoidFuture();

    return move_playhead_(pq->index_at(static_cast<int>(row)), play_afterwards);
}

QFuture<void>
PlayerPresenterLI::switch_to_source (const QUrl &source)
{
    return pq->replace_with(source).then(this, [this] (QPersistentModelIndex only) {
        return move_playhead_(only, true);
    }).unwrap();
}

QFuture<void>
PlayerPresenterLI::toggle_play_pause()
{
    if (playback_state() == PlaybackState::playing) {
        return pause();
    } else {
        return play();
    }
}

QFuture<void>
PlayerPresenterLI::load(Types::Track &song) const
{
    return ae->load(song);
}

void
PlayerPresenterLI::stage_if_playing_ ()
{
    const QUrl source = ae->current_track_source();

    if (playback_state() != PlaybackState::playing || source.isEmpty() || source == m_last_staged) return;

    m_last_staged = source;
    ph->stage(source);
}

// --- Signal handlers

void
PlayerPresenterLI::handle_track_changed()
{
    const QUrl current_track_source = ae->current_track_source();

    // the playhead mirrors A: nothing loaded, nothing to point at
    if (current_track_source.isEmpty()) pq->set_playhead({});

    // the queue may not know this track yet (startup): keep the source, metadata empty
    m_current_track = pq->query_metadata_for_source(current_track_source).value_or({});
    m_current_track.source = current_track_source;

    // Suddenly awake the QML declarative tree
    emit track_changed();

    recompute_lightness_levels(m_current_track);
}

void
PlayerPresenterLI::handle_volume_changed()
{
    quint8 vol = volume();

    if (vol > 0) m_last_nonzero_volume = vol;
}

// --- Queue flow -> engine

// must never fail while load returns QFuture<void>
QFuture<void>
PlayerPresenterLI::move_playhead_ (const QPersistentModelIndex &to, bool play_afterwards)
{
    if (!to.isValid()) return QtFuture::makeReadyVoidFuture();

    if (to == pq->playhead()) {
        return play_afterwards ? ae->play() : QtFuture::makeReadyVoidFuture();
    }

    const std::optional<Types::Track> destination = track_at(*pq, to);
    if (!destination || !destination->is_valid()) return QtFuture::makeReadyVoidFuture();

    // unbound playhead + engine already holds this very track (CLI preempt): adopt it, don't decode again
    const bool engine_has_it = !pq->playhead().isValid() &&
                               destination->source == ae->current_track_source();

    QFuture<void> loaded = engine_has_it ? QtFuture::makeReadyVoidFuture()
                                         : ae->load(*destination);

    // A is designated by now: bind the queue; handle_playhead_changed asserts they agree
    pq->set_playhead(to);

    if (!play_afterwards) return loaded;

    // a newer load cancels `loaded`, so a superseded request never starts playback
    return loaded.then(this, [this] { ae->play(); });
}

void
PlayerPresenterLI::assert_playhead_in_sync_ () const
{
#ifndef QT_NO_DEBUG
    const QPersistentModelIndex head = pq->playhead();
    if (!head.isValid()) return;

    const QUrl at_head = track_at(*pq, head).value_or(Types::Track{}).source;
    const QUrl actually_playing = ae->current_track_source();

    Q_ASSERT_X(at_head == actually_playing, "PlayerPresenterLI::assert_playhead_in_sync_",
        QStringLiteral("Playhead track is not the engine's track. Engine plays %1, playhead points at %2 (row %3).")
            .arg(actually_playing.toString(), at_head.toString(), QString::number(head.row())).toUtf8().constData());
#endif
}

void
PlayerPresenterLI::handle_playhead_changed ()
{
    // Either move_playhead_ loaded first and bound second, or the engine led and the queue
    // followed (A/B boundary). Both must agree by now.
    assert_playhead_in_sync_();

    preload_next_track_whenever_possible(); // the upcoming track may have changed
}

void
PlayerPresenterLI::handle_playhead_removed (const QPersistentModelIndex &heir)
{
    // The queue lost the track the engine holds in A and nominated its heir.
    // Only A changes: the transport state stays as it is.
    (void) move_playhead_(heir, false);
}

void
PlayerPresenterLI::handle_queue_count_changed ()
{
    if (pq->item_count() == 0) (void) ae->stop(); // nothing left to play

    preload_next_track_whenever_possible();
}

QFuture<void>
PlayerPresenterLI::preload_next_track_whenever_possible ()
{
    const QPersistentModelIndex upcoming = pq->successor_of(pq->playhead());

    if (!upcoming.isValid()) {
        return ae->undo_prepare_next_track();
    }

    const std::optional<Types::Track> target = track_at(*pq, upcoming);

    // nothing to do: not found, or already prepared
    if (!target || ae->next_track_prepared_source() == target->source)
        return QtFuture::makeReadyVoidFuture();

    return ae->prepare_next_track(*target).then(this, [] {
        qCDebug(l_playerpresenter) << "Next song was successfully preloaded to play next.";
    });
}

// --- Engine events -> queue flow

void
PlayerPresenterLI::handle_ab_boundary_crossed ()
{
    // natural progression: the engine already crossed to B, the playhead just follows it
    const QPersistentModelIndex followed = pq->successor_of(pq->playhead());

    // the thing is that this handler must not be executed if the queue always knew
    // that no successor exists for it, so there was never an ab boundary to cross
    Q_ASSERT_X(followed.isValid(), "PlayerPresenterLI::handle_ab_boundary_crossed",
        "The engine crossed to B, but the queue has no successor to follow it.");

    pq->set_playhead(followed);
}

QFuture<void>
PlayerPresenterLI::handle_tape_ran_out ()
{
    qCDebug(l_playerpresenter) << "The chain of preloaded tracks has finished.";

    const QPersistentModelIndex upcoming = pq->successor_of(pq->playhead());

    // nothing follows: stop() unloads A and drops B by itself
    if (!upcoming.isValid()) return ae->stop();

    return move_playhead_(upcoming, true); // the RT thread paused the ring when the tape ran out
}

QFuture<void>
PlayerPresenterLI::handle_relative_seek_before_zero (quint64 stepback_ms, bool play_afterwards)
{
    const QPersistentModelIndex before = pq->predecessor_of(pq->playhead());

    // nothing behind the playhead: the seek went before the start of the first track
    if (!before.isValid()) return ae->seek_to(0);

    return move_playhead_(before, false).then(this, [this, stepback_ms, play_afterwards] {
        const std::optional<Types::Track> landed = track_at(*pq, pq->playhead());

        if (!landed) {
            qCDebug(l_playerpresenter) << "Current playing track not found on the queue.";
            return QtFuture::makeReadyVoidFuture();
        }

        // step back from the end of the previous track
        const quint64 target = stepback_ms < landed->duration ? landed->duration - stepback_ms : 0;
        QFuture<void> seeked = ae->seek_to(target);

        if (!play_afterwards) return seeked;
        return seeked.then(this, [this] { ae->play(); });
    }).unwrap();
}
