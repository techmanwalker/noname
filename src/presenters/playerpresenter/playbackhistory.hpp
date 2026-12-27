#pragma once

#include "virtual/playbackhistory.hpp"

#include <QIdentityProxyModel>

#include <memory>

class PlaybackHistoryLIPrivate;

// meant to stage each track when reaching pp::load + pp::play
class PlaybackHistoryLI
    : public QIdentityProxyModel,
      public PlaybackHistory
{
    Q_OBJECT
    Q_INTERFACES(PlaybackHistory)

public:
    explicit PlaybackHistoryLI(QObject *parent);

    // Required for std::unique_ptr to destroy the incomplete type
    ~PlaybackHistoryLI() override;

    bool pointed_to (const QPersistentModelIndex &idx,
                     std::function<bool(const Types::Track &)> callback) override;

    QString history_file_path ();

    // fetch from disk
    QFuture<void> boot ();

    // add to the history
    QFuture<void> stage (const QUrl &new_track) override;

    // save new history to disk
    QFuture<bool> commit ();

private:
    QList<QUrl> new_staged_tracks;

    std::unique_ptr<PlaybackHistoryLIPrivate> m_d;
};
