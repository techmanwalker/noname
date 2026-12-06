#pragma once

#include <QFuture>
#include <QPersistentModelIndex>

#include <functional>
#include <optional>

#include "mediatypes.hpp"
#include "playbackenums.hpp"

class PlayQueue
{

public:
    using repeat_mode = Repeat::Mode;

    virtual ~PlayQueue () = default;

    virtual int item_count () const = 0;

    virtual QPersistentModelIndex playhead       () const = 0;
    virtual QPersistentModelIndex predecessor_of (const QPersistentModelIndex &mine) const = 0;
    virtual QPersistentModelIndex successor_of   (const QPersistentModelIndex &mine, bool strict = false) const = 0;

    virtual QFuture<void> switch_to (const QUrl &source) = 0;
    virtual QFuture<void> switch_to (const QPersistentModelIndex &song, bool play_afterwards = false) = 0;
    virtual QFuture<void> switch_to (size_t index, bool play_afterwards = false) = 0;

    virtual QFuture<void> next () = 0;
    virtual QFuture<void> prev (bool play_afterwards = false) = 0;
    // play the previous track, but seek backward from the end
    virtual QFuture<void> prev_at_end (quint64 stepback_ms, bool play_afterwards = false) = 0;

    virtual void clear () = 0;

    virtual bool pointed_to (const QPersistentModelIndex &idx, std::function<bool(const Types::Track &)> callback) const = 0;

    virtual QPersistentModelIndex find_by_source (const QUrl &needle) = 0;
    virtual std::optional<Types::Track> query_metadata_for_source (const QUrl &needle) const = 0;

    virtual QFuture<void> batch_append (const QList<QUrl> &sources) = 0;

    // Move an item and rearrange the rest
    virtual bool move_item (const QPersistentModelIndex &src, const QPersistentModelIndex &dest) = 0;

    virtual QFuture<void> respawn_queue (const QStringList &sources) = 0;
    virtual void respawn_queue (QList<Types::Track> tracks) = 0;

    virtual QFuture<void> batch_remove (const QList<QPersistentModelIndex> &indices) = 0;

    virtual bool shuffled () const = 0;
    virtual void set_shuffle (bool enabled) = 0;

    virtual repeat_mode repetition () const = 0;
    virtual void set_repeat_mode (repeat_mode mode) = 0;

    virtual QFuture<bool> save_as_playlist_to_disk (const QString &name) = 0;
};

Q_DECLARE_INTERFACE(PlayQueue, "com.noname.PlayQueue")
