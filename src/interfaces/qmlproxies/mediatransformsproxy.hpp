#pragma once

#include "virtual/mediatransforms.hpp"

#include "objectproxybase.hpp"

#include <QHash>
#include <QtQmlIntegration>

// QObject MUST stay the first base: the QML prototype is resolved from it
class MediaTransformsProxy : public QObject,
                             public ObjectProxyBase<MediaTransformsProxy, MediaTransforms>
{
    Q_OBJECT
    QML_NAMED_ELEMENT(MediaTransforms)
    QML_SINGLETON

public:
    explicit MediaTransformsProxy(QObject *parent = nullptr) : QObject(parent) {}

    // The result arrives through searchFinished; the id lets QML discard stale answers
    Q_INVOKABLE quint64 search(const QString &query, QObject *containerModel) {
        const quint64 id = ++m_lastRequestId;
        auto job = call(&MediaTransforms::search, query, containerModel);
        m_inflight.insert(id, job.stop);
        job.future.then(this, [this, id](const search_response &response) {
            if (!m_inflight.remove(id)) return;   // cancelled: never emit
            emit searchFinished(id, response);
        });
        return id;
    }

    // Drops the request's pending work; its answer is never emitted
    Q_INVOKABLE void cancelSearch(quint64 id) {
        const auto it = m_inflight.find(id);
        if (it == m_inflight.end()) return;
        it->request_stop();
        m_inflight.erase(it);
    }

signals:
    void searchFinished(quint64 requestId, const search_response &response);

private:
    quint64 m_lastRequestId {};
    QHash<quint64, std::stop_source> m_inflight;
};
