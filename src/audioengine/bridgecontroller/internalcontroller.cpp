#include "bridgecontroller/internalcontroller.hpp"

#include "decode/worker.hpp"
#include "logging/l_audioengine.hpp" // logging categories
#include "soundio/backends.hpp"
#include "soundio/callbacks.hpp"

#include <QThread>

#include <cmath>
#include <limits>

#include <soundio/soundio.h>

namespace {

constexpr SoundIoFormat
to_soundio (sample_format f) noexcept
{
    switch (f) {
    case sample_format::u8:    return SoundIoFormatU8;
    case sample_format::s8:    return SoundIoFormatS8;
    case sample_format::s16le: return SoundIoFormatS16LE;
    case sample_format::s16be: return SoundIoFormatS16BE;
    case sample_format::s24le: return SoundIoFormatS24LE;
    case sample_format::s24be: return SoundIoFormatS24BE;
    case sample_format::s32le: return SoundIoFormatS32LE;
    case sample_format::s32be: return SoundIoFormatS32BE;
    case sample_format::f32le: return SoundIoFormatFloat32LE;
    case sample_format::f32be: return SoundIoFormatFloat32BE;
    case sample_format::f64le: return SoundIoFormatFloat64LE;
    case sample_format::f64be: return SoundIoFormatFloat64BE;
    case sample_format::mulaw:
    case sample_format::alaw:  break; // libsoundio has no companded formats
    }
    return SoundIoFormatInvalid;
}

// Shared-server mode: the device decides, we adapt. Only formats with an RT kernel are
// candidates, best first (float: no precision loss from the decoder, nothing to dither).
stream_format
negotiate_stream_format (SoundIoDevice *dev, int preferred_rate)
{
    stream_format fmt { f32ne, 48000, 2 }; // what we try when the device tells us nothing
    if (!dev) return fmt;

    for (const sample_format candidate : { f32ne, s32ne, s16ne, f64ne })
        if (soundio_device_supports_format(dev, to_soundio(candidate))) { fmt.sample = candidate; break; }

    if (const int rate = soundio_device_nearest_sample_rate(dev, preferred_rate); rate > 0)
        fmt.rate = uint32_t(rate);

    return fmt;
}

} // namespace

audio_internal_controller::audio_internal_controller(QObject *parent, audio_backend backend)
    : QObject(parent),
      m_audio_decoding_thread(new QThread(this))
{
    m_soundio = soundio_create();

    qCDebug (l_audioengine) << "Target backend: " << map::backend_to_string_view(backend);

    // Prioritize PulseAudio (seamlessly handled by PipeWire)
    int err = soundio_connect_backend(m_soundio, map::backend_to_soundio_backend(backend));

    const char* early_backend_name = soundio_backend_name(m_soundio->current_backend);

    if (err) {
        // it will crash anyway
        qCCritical (l_audioengine) << "Error connecting soundio: " << soundio_strerror(err) << "; ended up with " << early_backend_name;
        std::exit(EXIT_FAILURE);
    } else {
        qCDebug(l_audioengine) << "SoundIO connected backend: " << early_backend_name;
    }

    soundio_flush_events(m_soundio);

    const char* backend_name = soundio_backend_name(m_soundio->current_backend);
    qCDebug(l_audioengine) << "SoundIO connected to audio backend:" << backend_name;

    int default_out_device_index = soundio_default_output_device_index(m_soundio);

    m_device = soundio_get_output_device(m_soundio, default_out_device_index);

    // the ring/decoder are built FROM the negotiated format, so negotiation comes first
    const stream_format negotiated = negotiate_stream_format(m_device, 48000);

    // The controller owns the ring and hands the decoder nothing but its producer end
    m_ring           = std::make_unique<audio_ring_buffer>(negotiated);
    m_decoder_worker = new audio_decode_worker(m_ring->make_producer());

    m_outstream = soundio_outstream_create(m_device);
    m_outstream->format      = to_soundio(negotiated.sample);
    m_outstream->sample_rate = int(negotiated.rate);

    m_outstream->software_latency = 0.15;

    m_outstream->layout = *soundio_channel_layout_get_default(negotiated.channels);

    m_outstream->userdata = m_ring.get();   // soundio/callbacks.cpp mints its rt_end from this

    m_rt_pump = new rt_event_pump(m_ring->events(), this);

    /*  Qt::QueuedConnection: these signals are emitted by rt_event_pump on the main thread,
        so thread safety does not depend on it.
    */
    connect(m_rt_pump, &rt_event_pump::boundary_hit, this, &audio_internal_controller::on_boundary_hit, Qt::QueuedConnection);
    connect(m_rt_pump, &rt_event_pump::tape_ran_out, this, &audio_internal_controller::on_tape_ran_out, Qt::QueuedConnection);

    // emitted from the decoder thread, delivered here
    connect(this, &audio_internal_controller::load_settled, this, &audio_internal_controller::on_load_settled, Qt::QueuedConnection);
    connect(this, &audio_internal_controller::seek_settled, this, &audio_internal_controller::on_seek_settled, Qt::QueuedConnection);
    connect(this, &audio_internal_controller::next_settled, this, &audio_internal_controller::on_next_settled, Qt::QueuedConnection);

    connect(this, &audio_internal_controller::track_changed, this, &audio_internal_controller::handle_track_changed);

    m_outstream->write_callback = write_callback;

    m_outstream->error_callback = error_callback;

    m_outstream->underflow_callback = underflow_callback;

    if (execute_soundio(soundio_outstream_open, m_outstream) == 0) {
        qCInfo(l_audioengine) << "outstream negotiated:"
            << "backend" << soundio_backend_name(m_soundio->current_backend)
            << "rate" << m_outstream->sample_rate
            << "channels" << m_outstream->layout.channel_count
            << "device channels" << m_device->current_layout.channel_count;

        if (m_outstream->layout_error)
            qCWarning(l_audioengine) << "layout not honoured exactly:" << soundio_strerror(m_outstream->layout_error);

        if (m_outstream->format != to_soundio(negotiated.sample)
            || uint32_t(m_outstream->sample_rate) != negotiated.rate
            || m_outstream->layout.channel_count != negotiated.channels)
            qCCritical(l_audioengine) << "backend changed the stream format; ring and device disagree";
    }

    execute_soundio(soundio_outstream_start, m_outstream);

    m_ring->set_paused(true);

    m_decoder_worker->moveToThread(m_audio_decoding_thread);

    connect(m_audio_decoding_thread, &QThread::started,
            m_decoder_worker, &audio_decode_worker::start_decoding);

    connect(m_decoder_worker, &audio_decode_worker::song_load_failed,
            this, &audio_internal_controller::load_failed);

    m_audio_decoding_thread->start();
}

audio_internal_controller::~audio_internal_controller()
{
    m_ring->cancel_blocking_push();

    // safely destroy
    QMetaObject::invokeMethod(m_decoder_worker, [worker = m_decoder_worker]() {
        delete worker;
    }, Qt::BlockingQueuedConnection);

    m_decoder_worker = nullptr;

    m_audio_decoding_thread->quit();
    m_audio_decoding_thread->wait();

    // the decoder goes first because its queued jobs still touch m_outstream
    if (m_outstream) {
        soundio_outstream_destroy(m_outstream);
        m_outstream = nullptr;
    }

    // the callback can no longer post. drop the pump BEFORE the ring (and the eventfd
    // it listens on) is destroyed: that happens after this body, with m_ring.
    delete m_rt_pump;
    m_rt_pump = nullptr;

    if (m_device) soundio_device_unref(m_device);
    if (m_soundio) soundio_destroy(m_soundio);
}

void
audio_internal_controller::set_transport_paused(bool paused)
{
    m_ring->set_paused(paused);
}

void
audio_internal_controller::queue_load(const QUrl &source)
{
    queue_tape_job([this, source] {
        m_decoder_worker->load(source);   // clean/rewind left the ring empty
        return m_decoder_worker->is_song_loaded();
    });
}

void
audio_internal_controller::queue_unload()
{
    m_ring->set_paused(true);
    queue_tape_job([this] { m_decoder_worker->clean(); return true; });
}

// A newer tape call is queued behind this job and resets the decoder and ring all the same: skip it.
// The cancel flag stays up for that one.
template <typename Job>
void
audio_internal_controller::queue_tape_job (Job job)
{
    const uint64_t generation = m_load_generation.fetch_add(1, std::memory_order_acq_rel) + 1;

    // frees a decoder blocked in push_blocking, or the job below would queue behind it
    m_ring->cancel_blocking_push();

    QMetaObject::invokeMethod(m_decoder_worker, [this, generation, job = std::move(job)] {
        if (generation != m_load_generation.load(std::memory_order_acquire)) {
            emit load_settled(false);
            return;
        }

        const bool ok = job();
        m_ring->reset_cancel();
        emit load_settled(ok);
    }, Qt::QueuedConnection);
}

void
audio_internal_controller::prepare_B(const QUrl &source)
{
    QMetaObject::invokeMethod(m_decoder_worker, [this, source]() {
        m_decoder_worker->prepare_B(source);
        emit next_settled();
    }, Qt::QueuedConnection);
}

void
audio_internal_controller::undo_prepare_B()
{
    QMetaObject::invokeMethod(m_decoder_worker, [this]() {
        m_decoder_worker->undo_prepare_B();
        emit next_settled();
    }, Qt::QueuedConnection);
}

void
audio_internal_controller::queue_seek(uint64_t position_ms)
{
    // The epoch this seek is issued under: the decoder refuses it if a ceremony ran since
    const uint64_t epoch      = m_ring->boundary_snapshot().epoch;
    const uint64_t generation = m_seek_generation.fetch_add(1, std::memory_order_acq_rel) + 1;

    m_ring->cancel_blocking_push();
    m_ring->begin_seek();   // the device is muted from here, on the caller's thread

    QMetaObject::invokeMethod(m_decoder_worker, [this, position_ms, epoch, generation] {
        // A newer seek is queued behind this one and lands where the user ended up: skip the work
        const bool superseded = generation != m_seek_generation.load(std::memory_order_acquire);

        if (!superseded) clear_device_buffer();
        emit seek_settled(m_decoder_worker->seek(position_ms, epoch, superseded));
    }, Qt::QueuedConnection);
}

// Any thread (libsoundio allows it); can round-trip to the audio server, so never the GUI thread
void
audio_internal_controller::clear_device_buffer ()
{
    if (!m_outstream) return;

    const int err = soundio_outstream_clear_buffer(m_outstream);
    if (err != 0 && err != SoundIoErrorIncompatibleBackend)
        qCWarning(l_soundio) << "soundio_outstream_clear_buffer failed with exit code" << err << ":" << soundio_strerror(err);
}

void
audio_internal_controller::set_volume_multiplier(float hw_multiplier)
{
    m_ring->set_volume(hw_multiplier);
}

bool
audio_internal_controller::is_song_loaded() const
{
    return m_decoder_worker->is_song_loaded();
}

quint64
audio_internal_controller::current_position_ms() const
{
    if (!is_song_loaded()) return 0;
    return static_cast<quint64>(m_ring->playback_position_ms());
}

bool
audio_internal_controller::is_paused() const
{
    return m_ring->paused();
}

bool
audio_internal_controller::consume_boundary_hit (QUrl &track_B_opened)
{
    const QUrl opened = m_decoder_worker->track_B_opened();   // read before consuming
    if (!m_ring->consume_boundary_hit()) return false;
    track_B_opened = opened;
    return true;
}

bool
audio_internal_controller::boundary_hit_pending () const
{
    using phase = audio_ring_buffer::boundary_phase;
    return m_ring->boundary_snapshot().phase == phase::hit;
}

void
audio_internal_controller::boundary_settled ()
{
    QMetaObject::invokeMethod(m_decoder_worker, &audio_decode_worker::boundary_settled, Qt::QueuedConnection);
}

// Every public call lands here. The promise is made on the caller's thread, the body runs on the
// controller's, one call at a time: whichever reaches it last wins. The body must settle
// `call`: finish it, abandon() it, or hand it to a pending_calls group. If the controller dies
// first, its queued events are dropped and their promises cancel themselves.
template <typename Body>
QFuture<void>
audio_internal_controller::dispatch (Body body)
{
    QPromise<void> promise;
    promise.start();
    QFuture<void> future = promise.future();

    if (QThread::currentThread() == thread()) {
        body(std::move(promise));
    } else {
        // shared_ptr: the functor has to be copyable, a QPromise is not
        QMetaObject::invokeMethod(this, [body = std::move(body), call = std::make_shared<QPromise<void>>(std::move(promise))] () mutable {
            body(std::move(*call));
        }, Qt::QueuedConnection);
    }
    return future;
}

// The one writer of A
void
audio_internal_controller::set_track_A (const QUrl &source)
{
    const bool loaded_changed = source.isEmpty() != m_track_A_source.isEmpty();
    m_track_A_source = source;
    if (loaded_changed) emit media_loaded_changed();
}

quint8
audio_internal_controller::current_volume() const
{
    if (m_log_volume <= -std::numeric_limits<double>::infinity()) return 0;

    double amplitude = std::pow(10.0, m_log_volume / 20.0);
    double volume_percent = std::cbrt(amplitude) * 100.0;
    return static_cast<quint8>(qRound(volume_percent));
}

QFuture<void>
audio_internal_controller::play()
{
    return dispatch([this] (QPromise<void> call) {
        if (refuse_without_track(call)) return;
        set_transport_paused(false);
        emit playback_state_changed();
        call.finish();
    });
}

QFuture<void>
audio_internal_controller::pause()
{
    return dispatch([this] (QPromise<void> call) {
        if (refuse_without_track(call)) return;
        set_transport_paused(true);
        emit playback_state_changed();
        call.finish();
    });
}

QFuture<void>
audio_internal_controller::stop()
{
    return dispatch([this] (QPromise<void> call) {
        if (refuse_without_track(call)) return;

        // first: it may catch up on a boundary hit, and B followed the A that is going away
        undo_prepare_next_track();
        start_unload(std::move(call));
    });
}

QFuture<void>
audio_internal_controller::unload()
{
    return dispatch([this] (QPromise<void> call) { start_unload(std::move(call)); });
}

void
audio_internal_controller::start_unload(QPromise<void> call)
{
    m_tape_calls.add(std::move(call));
    queue_unload();

    set_track_A({});
    emit track_changed();
    emit playback_state_changed();
}

// Transport, position and B all act on an A: without one the call is ignored
bool
audio_internal_controller::refuse_without_track(QPromise<void> &call)
{
    if (is_a_track_loaded()) return false;
    abandon(call);
    return true;
}

QFuture<void>
audio_internal_controller::load(const QUrl &source)
{
    if (source.isEmpty()) return {};   // a default-constructed future is cancelled

    return dispatch([this, source] (QPromise<void> call) {
        // before anything below can catch up on a hit of the old tape
        m_tape_calls.add(std::move(call));

        // The decoder decides between rewind and reopen: it knows what is actually open
        queue_load(source);

        set_track_A(source);
        undo_prepare_next_track();

        emit track_changed();
    });
}

QFuture<void>
audio_internal_controller::relative_seek(qint64 step_ms)
{
    return dispatch([this, step_ms] (QPromise<void> call) {
        if (refuse_without_track(call)) return;

        // Steps stack on the seek in flight: the clock has not moved yet
        const quint64 from        = m_seek_target.value_or(current_position_ms());
        const quint64 step_ms_abs = std::abs(step_ms);

        // do not go before 0, avoid wrapping to huge value
        if (step_ms < 0 && from < step_ms_abs) {
            emit relative_seek_before_zero_performed(step_ms_abs, true);
            call.finish();
            return;
        }

        start_seek(from + step_ms, std::move(call));
    });
}

QFuture<void>
audio_internal_controller::seek_to(quint64 position_ms)
{
    return dispatch([this, position_ms] (QPromise<void> call) {
        if (refuse_without_track(call)) return;
        start_seek(position_ms, std::move(call));
    });
}

void
audio_internal_controller::start_seek(quint64 position_ms, QPromise<void> call)
{
    // Computed against track A. If the boundary hit was overdue it has just been
    // consumed: that A is gone, drop the request, the UI re-derives from track_changed.
    if (catch_up_on_boundary_hit()) { abandon(call); return; }

    m_seek_target = position_ms;
    m_position_calls.add(std::move(call));
    queue_seek(position_ms);
}

QFuture<void>
audio_internal_controller::prepare_next_track(const QUrl &source)
{
    return dispatch([this, source] (QPromise<void> call) {
        // Designated against an A that no longer exists: on_boundary_hit() just cleared B, and the
        // track_changed handler prepares the new one.
        if (catch_up_on_boundary_hit()) { abandon(call); return; }

        // B follows A: nothing to follow
        if (refuse_without_track(call)) return;

        m_track_B_source = source;
        m_next_calls.add(std::move(call));
        prepare_B(source);
    });
}

QFuture<void>
audio_internal_controller::undo_prepare_next_track()
{
    return dispatch([this] (QPromise<void> call) {
        if (catch_up_on_boundary_hit()) { abandon(call); return; }

        m_track_B_source.clear();
        m_next_calls.add(std::move(call));
        undo_prepare_B();
    });
}

QFuture<void>
audio_internal_controller::set_volume(quint8 volume_percent)
{
    return dispatch([this, volume_percent] (QPromise<void> call) {
        const quint8 percent = std::min<quint8>(volume_percent, 100);

        if (percent == 0) {
            m_log_volume = -std::numeric_limits<double>::infinity();
        } else {
            double amplitude = std::pow(static_cast<double>(percent) / 100.0, 3.0);
            m_log_volume = 20.0 * std::log10(amplitude);
        }

        float hw_multiplier = (percent == 0) ? 0.0f : static_cast<float>(std::pow(10.0, m_log_volume / 20.0));
        set_volume_multiplier(hw_multiplier);

        emit volume_changed();
        call.finish();
    });
}

void
audio_internal_controller::handle_track_changed()
{
    m_seek_target.reset();
    emit duration_changed();
    emit seek_finished(); // to 0
    emit playback_state_changed();
}

void
audio_internal_controller::on_load_settled(bool ok)
{
    // track_changed went out before the decoder was ready: state and position are only true now
    if (m_tape_calls.last_one()) {
        emit playback_state_changed();
        emit seek_finished();
    }
    m_tape_calls.settle_oldest(ok);   // cancelled: superseded, or the open failed (load_failed says why)
}

void
audio_internal_controller::on_seek_settled(bool applied)
{
    if (m_position_calls.last_one()) {
        m_seek_target.reset();
        emit seek_finished();   // one per burst, whatever happened to the last one
    }
    m_position_calls.settle_oldest(applied);   // cancelled: superseded, stale epoch, or the seek failed
}

void
audio_internal_controller::on_next_settled()
{
    m_next_calls.settle_oldest(true);
}

// To reactively trigger the changes signals
void
audio_internal_controller::on_boundary_hit()
{
    // the load in flight replaces this tape and resets the ring: a hit on the old one is moot
    if (load_in_flight()) return;

    QUrl track_B_opened;
    if (consume_boundary_hit(track_B_opened)) {
        // The decoder is the authority on what B really was, not what was prepared
        if (track_B_opened != m_track_B_source)
            qCWarning(l_audioengine) << "boundary hit: the decoder opened this file for B:" << track_B_opened
                                     << "but the engine prepared" << m_track_B_source;

        // B becomes A, and the B slot is empty again
        set_track_A(track_B_opened);
        undo_prepare_next_track();

        emit track_changed();
        emit ab_boundary_crossed();

        // Everything the ceremony and the track_changed handlers asked of the B slot is queued
        // ahead of this, so the decoder reads a settled slot
        boundary_settled();

        // B failed to open: nothing behind A, the tape ran out
        if (!is_a_track_loaded()) on_tape_ran_out();
    }
}

void
audio_internal_controller::on_tape_ran_out()
{
    if (load_in_flight()) return;   // same as on_boundary_hit
    emit tape_ran_out();
}

bool
audio_internal_controller::catch_up_on_boundary_hit ()
{
    if (load_in_flight() || !boundary_hit_pending()) return false;
    on_boundary_hit();   // idempotent: the queued copy of this event becomes a no-op
    return true;
}
