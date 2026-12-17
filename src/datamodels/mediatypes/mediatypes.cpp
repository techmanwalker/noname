#include "mediatypes.hpp"

#include "coveruris.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QStandardPaths>

Q_LOGGING_CATEGORY(l_mediatypes, "mediatypes")

QString
printable_time(quint64 ms, bool millisecond_precision)
{
    const quint64 total_seconds = ms / 1000;

    const quint64 hh = total_seconds / 3600;
    const quint64 mm = (total_seconds / 60) % 60;
    const quint8  ss = static_cast<quint8>(total_seconds % 60);

    QString result =
        (hh > 0 ? QString::number(hh) + QLatin1Char(':') : QString()) +
        (mm < 10 && hh > 0 ? QStringLiteral("0") : QString()) + QString::number(mm) + QLatin1Char(':') +
        (ss < 10 ? QStringLiteral("0") : QString()) + QString::number(ss);

    if (millisecond_precision) {
        const quint16 rem_ms = static_cast<quint16>(ms % 1000);
        result += QLatin1Char('.') +
                  (rem_ms < 100 ? QStringLiteral("0") : QString()) +
                  (rem_ms < 10  ? QStringLiteral("0") : QString()) +
                  QString::number(rem_ms);
    }

    return result;
}

namespace {

constexpr auto base64url_encode_options =
    QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;
constexpr auto base64url_decode_options =
    QByteArray::Base64UrlEncoding;
}

std::optional<QByteArray>
decodeBase64Url (const QByteArray &base64url)
{
    const QByteArray bytes = QByteArray::fromBase64(base64url, base64url_decode_options);
    if (bytes.toBase64(base64url_encode_options) != base64url)
        return std::nullopt;
    return bytes;
}


QByteArray
toBase64Url (const QUrl &uri)
{
    return uri.toEncoded().toBase64(base64url_encode_options);
}

QUrl
fromBase64Url (const QByteArray &base64url)
{
    const auto bytes = decodeBase64Url(base64url);
    if (!bytes.has_value()) {
        qCWarning(l_mediatypes) << "Not a base64url payload:" << base64url;
        return QUrl();
    }
    return QUrl::fromEncoded(bytes.value());
}

bool
isBase64Url (const QByteArray &s)
{
    return decodeBase64Url(s).has_value();
}

quint64
base_media_container_::duration() const {
    quint64 total = 0;
    for (const Types::Track &s : tracks)
        total += s.duration;
    return total;
}

QString
base_media_container_::duration_mmss() const {
    return printable_time(duration());
}

QUrl
base_media_container_::firstcover() const
{
    if (tracks.size() == 0) return {};

    return tracks.at(0).coveruri();
}

namespace Types {

// validity semantics

bool
Track::is_valid () const
{
    return !source.isEmpty();
}

QUrl
Track::coveruri() const
{
    return covers::schema + source_base64();
}

QString
Track::duration_mmss () const
{
    return printable_time(duration);
}

QByteArray
Track::source_base64() const
{
    return toBase64Url(source);
}

bool
Directory::is_valid () const
{
    return !path.isEmpty();
}

void
Directory::upsert (QList<Track> incoming)
{
    // source -> position in tracks, kept in sync as we append
    QHash<QUrl, qsizetype> index_of;
    index_of.reserve(tracks.size() + incoming.size());
    for (qsizetype i = 0; i < tracks.size(); ++i)
        index_of.insert(tracks.at(i).source, i);

    tracks.reserve(tracks.size() + incoming.size());
    for (Track &song : incoming) {
        if (!song.is_valid())
            continue;

        auto it = index_of.constFind(song.source);
        if (it != index_of.constEnd()) {
            tracks[it.value()] = std::move(song);
        } else {
            index_of.insert(song.source, tracks.size());
            tracks.append(std::move(song));
        }
    }

    Q_ASSERT_X(
        has_unique_sources(),
        "Types::Directory::has_unique_sources",
        "A directory can contain at most one instance of the exact same file. This is developer's fault, not yours."
    );
}

qsizetype
Directory::remove_sources (const QSet<QUrl> &doomed)
{
    return tracks.removeIf([&doomed](const Track &t) { return doomed.contains(t.source); });
}

bool
Directory::has_unique_sources () const
{
    QSet<QUrl> seen;
    seen.reserve(tracks.size());
    for (const Track &t : tracks)
        seen.insert(t.source);
    return seen.size() == tracks.size();
}

}
