#pragma once

#include "virtual/lyricsmanifest.hpp"

#include "listproxybase.hpp"

#include <QIdentityProxyModel>
#include <QtQmlIntegration>

#include <memory>

class LyricsManifestProxy
    : public QIdentityProxyModel,
      public ListProxyBase<LyricsManifestProxy, LyricsManifest, void, &LyricsManifest::line_count>
{
    Q_OBJECT
    QML_NAMED_ELEMENT(LyricsManifest)
    QML_SINGLETON

    Q_PROPERTY(qsizetype count READ item_count NOTIFY countChanged)
    Q_PROPERTY(bool noLyricsTransitions READ noLyricsTransitions CONSTANT)

public:
    explicit LyricsManifestProxy(QObject *parent = nullptr) : QIdentityProxyModel(parent) {
        forward(SIGNAL(count_changed()), SIGNAL(countChanged()));
    }

    // re-home the index: the interface returns one rooted in the source model
    Q_INVOKABLE qsizetype indexOfLyricAt (quint64 ts_ms) const {
        return mapFromSource(call(&LyricsManifest::index_of_lyric_at, ts_ms)).row();
    }

    bool noLyricsTransitions () const {
        return s_no_lyrics_transitions;
    }

    // startup config: call before the QML engine loads
    static void setNoLyricsTransitions (bool disabled) {
        s_no_lyrics_transitions = disabled;
    }

signals:
    void countChanged();

public slots:
    void clear() { call(&LyricsManifest::clear); }

private:
    static inline bool s_no_lyrics_transitions = false;
};
