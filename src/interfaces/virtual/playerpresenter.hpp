#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtCore>

#include "interfaceid.hpp"
#include "playbackenums.hpp"

namespace Types {
    struct Track;
}

class PlayerPresenter
{

public:
    // direct mirror of audio_controller::playback_state
    using PlaybackState = Playback::State;

    virtual ~PlayerPresenter () = default;

    virtual const Types::Track & current_track () const = 0;
    virtual quint64 position_ms() const = 0;
    virtual quint8 volume() const = 0;
    virtual PlaybackState playback_state() const = 0;
    virtual bool is_media_loaded() const = 0;

    /*  Percentile OkLab lightness of the current cover, in [0,1]. Backs the
        background darkener's contrast target. Refer to PlayerPresenterLI
        to assess its computation heuristics. */
    virtual double cover_nuclear_lightness() const = 0;
    virtual double cover_centric_lightness() const = 0;
    virtual double cover_midring_lightness() const = 0;
    virtual double cover_borders_lightness() const = 0;

    virtual double cover_pondered_lightness() const = 0;

    virtual bool   lightness_awareness () const = 0;
    virtual void   set_lightness_awareness_enabled (bool enabled) = 0;

    // get the lightness of the pixels behind this rect from the cover
    virtual double backdrop_lightness_for_rect (QRect rect) const = 0;

    // transport
    virtual QFuture<void> play()  = 0;
    virtual QFuture<void> pause() const = 0;
    virtual QFuture<void> stop()  const = 0;
    virtual QFuture<void> toggle_play_pause () = 0;

    // position
    virtual QFuture<void> seek_to(quint64 position_ms) const = 0;
    // respect to current pos
    // + seeks forward, - seeks back
    virtual QFuture<void> relative_seek (qint64 ms) = 0;

    // sequencing
    virtual QFuture<void> next() = 0;
    virtual QFuture<void> prev() = 0;
    // rows are the queue's own; the proxies map before crossing
    virtual QFuture<void> switch_to_row (size_t row, bool play_afterwards = false) = 0;
    // the queue becomes this one track, and it plays
    virtual QFuture<void> switch_to_source (const QUrl &source) = 0;
    virtual QFuture<void> load(Types::Track &song) const = 0;

    // volume
    virtual QFuture<void> set_volume (quint8 volume) const = 0; // from 0 to 100
    virtual QFuture<void> raise_lower_volume (qint8 step) const = 0; // relative to current volume
    virtual QFuture<void> toggle_mute () const = 0; // unmute: set to last non zero value
    virtual QFuture<bool> save_volume () const = 0;
};

inline constexpr const char* PlayerPresenter_iid = interface_iid<"PlayerPresenter">.buf;
Q_DECLARE_INTERFACE(PlayerPresenter, PlayerPresenter_iid)
