#pragma once

#include "virtual/playqueue.hpp"

#include <QFuture>
#include <QIdentityProxyModel>
#include <QtQmlIntegration>
#include <QUrl>

#include "listproxybase.hpp"

class PlayQueueProxy
    : public QIdentityProxyModel,
      public ListProxyBase<PlayQueueProxy, PlayQueue, Types::Track, &PlayQueue::item_count>
{
    Q_OBJECT
    QML_NAMED_ELEMENT(PlayQueue)
    QML_SINGLETON

    Q_PROPERTY(QModelIndex playhead READ playhead   NOTIFY playheadChanged)
    Q_PROPERTY(qsizetype   count    READ item_count NOTIFY countChanged)

    Q_PROPERTY(bool        shuffle READ shuffled   WRITE set_shuffle     NOTIFY shuffleChanged)
    Q_PROPERTY(Repeat::Mode repeat READ repetition WRITE set_repeat_mode NOTIFY repeatChanged)

public:

    explicit PlayQueueProxy(QObject *parent = nullptr) : QIdentityProxyModel (parent) {
        forward(SIGNAL(playhead_changed()), SIGNAL(playheadChanged()));
        forward(SIGNAL(count_changed()),   SIGNAL(countChanged()));
        forward(SIGNAL(shuffle_changed()), SIGNAL(shuffleChanged()));
        forward(SIGNAL(repeat_changed()),  SIGNAL(repeatChanged()));
    }

    // mapFromSource() already maps an invalid index to an invalid one
    QPersistentModelIndex playhead() const {
        return QPersistentModelIndex(mapFromSource(call(&PlayQueue::playhead)));
    }

    bool shuffled() const { return call(&PlayQueue::shuffled); }
    void set_shuffle(bool enabled) { call(&PlayQueue::set_shuffle, enabled); }

    Repeat::Mode repetition ()            const { return call(&PlayQueue::repetition); } // off when no interface
    void set_repeat_mode    (Repeat::Mode mode) { call(&PlayQueue::set_repeat_mode, mode); }

    Q_INVOKABLE void cycleRepeatMode() {
        const int count = QMetaEnum::fromType<Repeat::Mode>().keyCount();
        set_repeat_mode(static_cast<Repeat::Mode>((static_cast<int>(repetition()) + 1) % count));
    }

    Q_INVOKABLE QModelIndex findBySource(const QString &needle) {
        return mapFromSource(call(&PlayQueue::find_by_source, needle));
    }

    Q_INVOKABLE QFuture<void> batchAppend(const QList<QUrl> &sources) {
        return call_or(QtFuture::makeReadyVoidFuture(), &PlayQueue::batch_append, sources);
    }

    Q_INVOKABLE void respawnQueue(const QList<Types::Track> &tracks) {
        if (!iface()) return;
        iface()->respawn_queue(tracks);
    }

    Q_INVOKABLE void respawnQueue(const QStringList &sources) {
        if (!iface()) return;
        iface()->respawn_queue(sources);
    }

    Q_INVOKABLE void remove (std::vector<int> indices) {
        if (!iface()) return;

        QList<QPersistentModelIndex> qpindices;
        qpindices.reserve(static_cast<qsizetype>(indices.size()));

        for (int row : indices) {
            const QModelIndex src = mapToSource(index(row, 0));
            if (!src.isValid()) continue;
            qpindices.append(QPersistentModelIndex(src));
        }

        if (qpindices.isEmpty()) return;
        iface()->batch_remove(qpindices);
    }

    Q_INVOKABLE Types::Track itemAt(int idx) const { return item_at(idx); }

    // rows arrive in THIS proxy's space; map down before crossing the interface
    Q_INVOKABLE bool move (int from, int to) {
        if (!iface()) return false;

        const QModelIndex src  = mapToSource(index(from, 0));
        const QModelIndex dest = mapToSource(index(to, 0));
        if (!src.isValid() || !dest.isValid()) return false;

        return iface()->move_item(QPersistentModelIndex(src), QPersistentModelIndex(dest));
    }

    Q_INVOKABLE void saveToDisk () {
        if (!iface()) return;

        // currently there is no way to input the name
        iface()->save_as_playlist_to_disk(QUuid::createUuid().toString(QUuid::WithoutBraces));
    }

signals:
    void playheadChanged();
    void countChanged();
    void shuffleChanged();
    void repeatChanged();

public slots:
    void clear() { call(&PlayQueue::clear); }
};
