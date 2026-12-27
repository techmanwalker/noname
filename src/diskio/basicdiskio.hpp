#pragma once

#include <QFuture>
#include <QList>
#include <QLoggingCategory>

namespace diskio
{
Q_DECLARE_LOGGING_CATEGORY(l_diskio)

struct url_delta
{
    QSet<QUrl> added;
    QSet<QUrl> removed;
    QSet<QUrl> changed; // unused here

    bool is_zero (); // no changes
};

[[nodiscard ("Result of a file list operation unused, potential resources waste")]]
QStringList list_dir (const QString &dir, bool recursive = false);

url_delta url_diff(const QSet<QUrl> &old_urls, const QSet<QUrl> &new_urls);

[[nodiscard]]
std::optional<QStringList> read_lines (const QString &path);

QFuture<bool> write_lines  (const QString &path, QStringList lines);
QFuture<bool> append_lines (const QString &path, QStringList lines);

bool move_to_trash(const QString &path);

bool rename_file (const QString &src_path, const QString &dest_path);

}
