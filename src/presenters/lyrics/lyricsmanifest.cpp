#include "lyricsmanifest.hpp"

#include "qmlproxies/lyrictypesproxy.hpp"

// syrinc includes now strictly bound to the implementation file
#include "globals.hpp"
#include "lines.hpp"
#include "metadata.hpp"
#include "process.hpp"
#include "rolecompiler.hpp"
#include "timestamps.hpp"
#include "tokens.hpp"

#include <QFile>
#include <QReadWriteLock>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

Q_LOGGING_CATEGORY(l_lyricsmanifest, "lyrics");

using namespace syrinc;
using namespace syrinc::audio;
using namespace syrinc::timestamps;

namespace {

QVariant to_lyric_variant(const Lyric &lyric)
{
    return QVariant::fromValue(lyric);
}

const role_definitions<Lyric> lyrics_roles = {
    { "model", to_lyric_variant },
    { "modelData", to_lyric_variant },
};

// Tag -> sorted lyrics. Blocking; meant for a worker thread.
std::vector<Lyric> read_lyrics(const QString &source)
{
    if (!QFile::exists(source))
        return {};

    const filelines lrc = process::process_lyrics(
        get_audio_lyrics(source.toStdString()),
        { .dropmetadata = true, .unwrap = true });

    std::vector<Lyric> lyrics;
    lyrics.reserve(lrc.size());

    for (const std::string &line : lrc) {
        const std::vector<timestamp> stamps = lines::line_timestamps(line);
        if (stamps.size() != 1) [[unlikely]] {
            qCWarning(l_lyricsmanifest) << "The syrinc lyrics submodule did not unwrap the lyrics correctly. "
                << "This should not happen, and lyrics progression may not work as expected.";
        }

        lyrics.push_back({
            stamps.empty() ? 0 : static_cast<quint64>(stamps.front().as_ms()),
            QString::fromStdString(tokens::trim_string(lines::strip_timestamps(line))),
        });
    }

    // Required by the binary search; stable keeps file order on equal timestamps.
    std::ranges::stable_sort(lyrics, {}, &Lyric::timestamp);
    return lyrics;
}

std::string to_lrc_line(const Lyric &lyric)
{
    const timestamp ts(static_cast<int64_t>(lyric.timestamp));
    return "[" + ts.as_string() + "] " + lyric.text.toStdString();
}

} // namespace

class LyricsManifestPrivate {
public:
    compiled_role_set<Lyric> m_roles{lyrics_roles};

    // Sorted by timestamp: an implicit balanced search tree, position == model row.
    std::vector<Lyric> m_lyrics;
    mutable QReadWriteLock m_lock;

    // Identifies the latest load/clear. Model thread only.
    quint64 m_generation = 0;

    // Row of the last lyric at or before ts_ms, -1 if none. Caller holds m_lock.
    int row_at(quint64 ts_ms) const
    {
        const auto next = std::ranges::upper_bound(m_lyrics, ts_ms, {}, &Lyric::timestamp);
        return static_cast<int>(next - m_lyrics.begin()) - 1;
    }
};

LyricsManifestLI::LyricsManifestLI(QObject *parent)
    : QAbstractListModel(parent),
      m_d(std::make_unique<LyricsManifestPrivate>())
{
}

LyricsManifestLI::~LyricsManifestLI() = default;

int
LyricsManifestLI::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return static_cast<int>(line_count());
}

size_t
LyricsManifestLI::line_count() const
{
    QReadLocker locker(&m_d->m_lock);
    return m_d->m_lyrics.size();
}

QVariant
LyricsManifestLI::data(const QModelIndex &index, int role) const
{
    QReadLocker locker(&m_d->m_lock);

    if (!index.isValid() || index.row() < 0
        || static_cast<size_t>(index.row()) >= m_d->m_lyrics.size())
        return {};

    return m_d->m_roles.extract(role, m_d->m_lyrics[index.row()]);
}

QHash<int, QByteArray>
LyricsManifestLI::roleNames() const
{
    return m_d->m_roles.role_names();
}

std::vector<std::string>
LyricsManifestLI::current_lines() const
{
    QReadLocker locker(&m_d->m_lock);

    std::vector<std::string> lrc_lines;
    lrc_lines.reserve(m_d->m_lyrics.size());
    std::ranges::transform(m_d->m_lyrics, std::back_inserter(lrc_lines), to_lrc_line);
    return lrc_lines;
}

QFuture<void>
LyricsManifestLI::repopulate_with_lyrics_for_file(const QString &source)
{
    const quint64 generation = ++m_d->m_generation;

    return QtConcurrent::run(read_lyrics, source)
        .then(this, [this, generation](std::vector<Lyric> lyrics) {
            if (generation != m_d->m_generation)
                return; // superseded

            beginResetModel();
            {
                QWriteLocker locker(&m_d->m_lock);
                m_d->m_lyrics.swap(lyrics); // old lyrics are freed outside the lock
            }
            endResetModel();

            emit count_changed();
        });
}

void
LyricsManifestLI::clear()
{
    ++m_d->m_generation; // before the early return: a load may be in flight

    if (m_d->m_lyrics.empty())
        return;

    beginResetModel();
    {
        QWriteLocker locker(&m_d->m_lock);
        m_d->m_lyrics.clear();
    }
    endResetModel();

    emit count_changed();
}

// Lookup
// These use createIndex/row_at directly: index() and rowCount() would re-lock m_lock.

std::optional<quint64>
LyricsManifestLI::ts_of_lyric_at(quint64 ts_ms) const
{
    QReadLocker locker(&m_d->m_lock);

    const int row = m_d->row_at(ts_ms);
    if (row < 0)
        return std::nullopt;

    return m_d->m_lyrics[row].timestamp;
}

std::optional<quint64>
LyricsManifestLI::next_lyric_ts_at(quint64 ts_ms) const
{
    QReadLocker locker(&m_d->m_lock);

    const size_t next = m_d->row_at(ts_ms) + 1;
    if (next >= m_d->m_lyrics.size())
        return std::nullopt;

    return m_d->m_lyrics[next].timestamp;
}

std::optional<QString>
LyricsManifestLI::lyric_at(quint64 ts_ms) const
{
    QReadLocker locker(&m_d->m_lock);

    const int row = m_d->row_at(ts_ms);
    if (row < 0)
        return std::nullopt;

    return m_d->m_lyrics[row].text;
}

QModelIndex
LyricsManifestLI::index_of_lyric_at(quint64 ts_ms) const
{
    QReadLocker locker(&m_d->m_lock);

    const int row = m_d->row_at(ts_ms);
    return row < 0 ? QModelIndex() : createIndex(row, 0);
}
