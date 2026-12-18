#pragma once

#include <QAbstractListModel>
#include <QFuture>
#include <QLoggingCategory>
#include <QObject>

#include <memory>
#include <string>
#include <vector>

#include "virtual/lyricsmanifest.hpp"

Q_DECLARE_LOGGING_CATEGORY(l_lyricsmanifest);

class LyricsManifestPrivate;

// The lyrics of the current playing song, accessible from within the entire player.
class LyricsManifestLI : public QAbstractListModel, public LyricsManifest
{
    Q_OBJECT
    Q_INTERFACES(LyricsManifest)

public:
    explicit LyricsManifestLI(QObject *parent);
    ~LyricsManifestLI() override; // explicitly required for std::unique_ptr with incomplete types

    // Required QAbstractListModel implementations
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    QFuture<void> repopulate_with_lyrics_for_file(const QString &source) override;
    QModelIndex index_of_lyric_at (quint64 ts_ms) const override;

    size_t line_count () const override;

    std::vector<std::string> current_lines() const;

    std::optional<quint64> ts_of_lyric_at(quint64 ts_ms) const override;
    std::optional<quint64> next_lyric_ts_at(quint64 ts_ms) const override;
    std::optional<QString> lyric_at(quint64 ts_ms) const override;

    void clear() override;

signals:
    void lines_changed();
    void count_changed();

private:
    std::unique_ptr<LyricsManifestPrivate> m_d;
};
