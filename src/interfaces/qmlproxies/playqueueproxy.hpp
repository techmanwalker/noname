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

    Q_PROPERTY(QModelIndex playhead READ playhead   WRITE qml_switch_to NOTIFY trackChanged)
    Q_PROPERTY(qsizetype   count    READ item_count NOTIFY countChanged)

    Q_PROPERTY(bool        shuffle READ shuffled   WRITE set_shuffle     NOTIFY shuffleChanged)
    Q_PROPERTY(RepeatMode repeat  READ repetition WRITE set_repeat_mode NOTIFY repeatChanged)

public:
    enum class RepeatMode {
        off,
        one,
        all
    };
    Q_ENUM (RepeatMode)

    explicit PlayQueueProxy(QObject *parent = nullptr) : QIdentityProxyModel (parent) {
        forward(SIGNAL(track_changed()),   SIGNAL(trackChanged()));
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

    RepeatMode map_repeat_from_source (PlayQueue::repeat_mode mode) {
        switch (mode) {
            case PlayQueue::repeat_mode::off:
                return RepeatMode::off;
                break;
            case PlayQueue::repeat_mode::one:
                return RepeatMode::one;
                break;
            case PlayQueue::repeat_mode::all:
                return RepeatMode::all;
                break;
        }

        Q_UNREACHABLE();
    }

    PlayQueue::repeat_mode map_repeat_to_source (RepeatMode mode) {
        switch (mode) {
            case RepeatMode::off:
                return PlayQueue::repeat_mode::off;
                break;
            case RepeatMode::one:
                return PlayQueue::repeat_mode::one;
                break;
            case RepeatMode::all:
                return PlayQueue::repeat_mode::all;
                break;
        }

        Q_UNREACHABLE();
    }

    RepeatMode repetition () { return map_repeat_from_source(call(&PlayQueue::repetition)); }
    void set_repeat_mode (RepeatMode mode) { call(&PlayQueue::set_repeat_mode, map_repeat_to_source(mode)); }
    Q_INVOKABLE void cycleRepeatMode() {
        constexpr int count = 3; // off, one, all
        const auto next = static_cast<RepeatMode>((static_cast<int>(repetition()) + 1) % count);
        set_repeat_mode(next);
    }

    void qml_switch_to(const QModelIndex &index) {
        if (!iface()) return;

        // index arrives in THIS proxy's space — map down before crossing the
        // interface, the reverse trip of playhead() above.
        iface()->switch_to(QPersistentModelIndex(mapToSource(index)), true);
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
    void trackChanged();
    void countChanged();
    void shuffleChanged();
    void repeatChanged();

public slots:
    void switchTo(const QUrl &source) {
        if (!iface()) return;
        iface()->switch_to(source);
    }

    void next()  { call(&PlayQueue::next); }
    void prev()  { call(&PlayQueue::prev, false); }
    void clear() { call(&PlayQueue::clear); }
};
