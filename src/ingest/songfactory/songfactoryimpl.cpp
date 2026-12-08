#include "songfactoryimpl.hpp"

#include "mediatypes.hpp"

#include <QCryptographicHash>
#include <QLoggingCategory>
#include <QUuid>

#include <QtConcurrent/QtConcurrent>

#include <taglib/fileref.h>
#include <taglib/tag.h>


namespace {

QString
to_qstring (const TagLib::String &s)
{
    return QString::fromStdString(s.to8Bit(true)); // true = UTF-8
}

}


Q_LOGGING_CATEGORY(song_factory_impl::l_songfactory, "songfactory");

// clean constructor for both qfuture and callback variants
song_factory_impl::song_factory_impl(const QUrl &source)
    : m_source(source)
{}

QThreadPool*
song_factory_impl::extraction_pool()
{
    // C++11/20 guarantees thread-safe initialization of static local variables.
    static QThreadPool pool;

    // optionally throttle max thread count if ever needed

    return &pool;
}

/**
    @brief Extract song metadata asynchronously and expose the
    result wrapped in a QFuture.

    @note Supports .result() without blocking player events, as the extraction
          and QMediaPlayer lifecycle run entirely on a dedicated worker thread.
*/
QFuture<Types::Track>
song_factory_impl::extract(const QUrl &source)
{
    // delegate instantiation and execution to Qt thread pool
    return QtConcurrent::run(extraction_pool(), [source](QPromise<Types::Track> &promise) {
        song_factory_impl worker(source);
        Types::Track result = worker.execute_extraction(promise);

        if (!promise.isCanceled()) {
            if (!result.is_valid()) {
                qCDebug(l_songfactory) << "Extraction promise for source \"" << source << "\" returned an invalid song.";
                qCInfo(l_songfactory)  << "File path " << source << " is not a media file.";
            }
            promise.addResult(std::move(result));
        } else {
            qCDebug(l_songfactory) << "Extraction promise was canceled for source \"" << source << "\".";
        }
    });
}

QList<QFuture<Types::Track>>
song_factory_impl::progressive_extract (const QList<QUrl> &sources)
{
    // Read the metadata of the sources one by one in parallel, you can do something as soon as one extraction finishes
    QList<QFuture<Types::Track>> requests;
    requests.reserve(sources.size());

    for (const QUrl &source : sources) {
        requests.append(song_factory_impl::extract(source));
    }

    return requests;
}

QFuture<QList<Types::Track>>
song_factory_impl::batch_extract (const QList<QUrl> &sources)
{
    auto requests = progressive_extract(sources);

    // Wait for all tracks in the list to finish metadata extraction

    return QtFuture::whenAll(
        requests.begin(),
        requests.end()
    )
    .then([](QList<QFuture<Types::Track>> finished) {
        QList<Types::Track> extracted_tracks_ready_to_append;

        extracted_tracks_ready_to_append.reserve(finished.size());

        for (QFuture<Types::Track> &f : finished) {
            // ignore cancelled future instead of throwing the entire batch
            if (f.isCanceled()) {
                continue;
            }

            // truly exceptional metadata extraction failures
            try {
                extracted_tracks_ready_to_append.append(f.takeResult());
            } catch (const std::exception &e) {
                qCWarning(l_songfactory) << "Skipping one song in batch: extraction failed with" << e.what();
            } catch (...) {
                qCWarning(l_songfactory) << "Skipping one song in batch: extraction failed with an unknown exception.";
            }
        }

        return extracted_tracks_ready_to_append;
    });
}

Types::Track
song_factory_impl::execute_extraction(QPromise<Types::Track> &promise)
{
    Types::Track song;

    if (promise.isCanceled()) {
        return {};
    }

    const QByteArray local_path = m_source.toLocalFile().toUtf8();

    TagLib::FileRef file(local_path.constData());

    if (file.isNull() || !file.tag()) {
        qCWarning(l_songfactory) << "Could not open" << m_source << "for metadata extraction.";
        return {};
    }

    TagLib::AudioProperties *props = file.audioProperties();

    // (roughly) check if the file has an audio stream
    // turns out it works for video too, let's keep it like that
    if (!props || props->channels() <= 0 || props->sampleRate() <= 0) {
        qCWarning(l_songfactory) << "File \"" << m_source << "\" does not seem to feature a valid audio track.";

        return {};
    }

    TagLib::Tag *tag = file.tag();

    song.source = m_source;
    song.title  = to_qstring(tag->title());
    song.artist = to_qstring(tag->artist());
    song.album  = to_qstring(tag->album());
    song.genre  = to_qstring(tag->genre());
    song.year   = tag->year();

    song.fileformat = QMimeDatabase().mimeTypeForFile(m_source.toLocalFile(), QMimeDatabase::MatchContent).name();
    song.channels    = props->channels();
    song.sample_rate = props->sampleRate();

    song.bitrate_kbps = props->bitrate();

    if (song.title.isEmpty()) {
        song.title = QFileInfo(m_source.fileName()).baseName();
    }

    song.duration = static_cast<quint64>(props->lengthInMilliseconds());

    if (promise.isCanceled()) {
        return {};
    }

    if (promise.isCanceled()) {
        return {};
    }

    return song;
}

void
song_factory_impl::teardown()
{
    QThreadPool *pool = extraction_pool();
    pool->clear();          // drop anything queued but not yet started
    pool->waitForDone();    // let whatever's already running finish naturally
}
