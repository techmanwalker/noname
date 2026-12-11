#pragma once

#include "mediatypes.hpp"

#include "virtual/manager.hpp"
#include "virtual/playlistslist.hpp"
#include "virtual/playqueue.hpp"

#include <QIdentityProxyModel>
#include <QFuture>

#include <memory>

Q_DECLARE_LOGGING_CATEGORY(l_playqueue)

namespace covers::live {
    class cover_provider;
}

class PlayQueueLIPrivate;

// Media that will play up next.
class PlayQueueLI : public QIdentityProxyModel, public PlayQueue
{
    Q_OBJECT
    Q_INTERFACES(PlayQueue)

public:
    explicit PlayQueueLI(
        QObject *parent,
        std::shared_ptr<configuration::manager> confmanager,
        std::shared_ptr<PlaylistsList>          playlistslist
    );


    // Required in the header for std::unique_ptr to destroy the incomplete type
    ~PlayQueueLI() override;

    // getters
    QPersistentModelIndex playhead() const override;
    QPersistentModelIndex index_at (int row) const override;

    void set_playhead (const QPersistentModelIndex &to) override;

    // what comes after or before `mine` in the order the user *sees*
    QPersistentModelIndex predecessor_of (const QPersistentModelIndex &mine) const override;
    QPersistentModelIndex successor_of   (const QPersistentModelIndex &mine, bool strict = false) const override;

    // all items
    QList<Types::Track> items() const;

    // or their sources
    QList<QUrl> sources() const;

    int item_count () const override;

    // controls
    QFuture<QPersistentModelIndex> replace_with (const QUrl &source) override;

    void clear () override;

    bool pointed_to (const QPersistentModelIndex &idx, std::function<bool(const Types::Track &)> callback) const override;

    QPersistentModelIndex find_by_source (const QUrl &needle) override;
    std::optional<Types::Track> query_metadata_for_source (const QUrl &needle) const override;

    QFuture<void> batch_append (const QList<QUrl> &sources) override;

    bool shuffled () const override;
    void set_shuffle (bool enabled) override;

    repeat_mode repetition () const override;
    void set_repeat_mode (repeat_mode mode) override;

    QFuture<void> spawn_queue   (const QStringList &sources);
    QFuture<void> respawn_queue (const QStringList &sources) override;
    void respawn_queue (QList<Types::Track> tracks) override;

    QFuture<bool> save_as_playlist_to_disk (const QString &name) override;

    bool move_item (const QPersistentModelIndex &src, const QPersistentModelIndex &dest) override;

    QFuture<void> batch_remove (const QList<QPersistentModelIndex> &indices) override;

    signals:
        // The playhead was bound, unbound, or the same track moved to another row
        // (shuffle, move, respawn): re-read it.
        void playhead_changed ();

        // The track under the playhead was removed. `heir` is who the queue wants next
        // (invalid if nothing is left). The playhead is left unbound.
        void playhead_removed (const QPersistentModelIndex &heir);

        void count_changed ();
        void shuffle_changed ();
        void repeat_changed ();

    private:
        // PlayQueueLI space -> source space (the identity hop, then the sequence namespace's)
        QModelIndex to_sequence (const QModelIndex &mine) const;

        QPersistentModelIndex m_playhead;

        std::atomic<repeat_mode> m_repetition { Repeat::Mode::off };

        std::unique_ptr<PlayQueueLIPrivate> m_d;
    };
