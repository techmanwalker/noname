#include "basicdiskio.hpp"

#include <QDirIterator>
#include <QSaveFile>
#include <QtConcurrent/QtConcurrent>
#include <QtCore/qapplicationstatic.h>

namespace diskio
{

bool
url_delta::is_zero ()
{
    return added.size() == 0 && removed.size() == 0 && changed.size() == 0;
}

QStringList
list_dir (const QString &dir, bool recursive)
{
    QStringList file_list;

    QDirIterator::IteratorFlags it_flags = (
        recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags
    );

    QDirIterator it (dir, QDir::Files, it_flags);

    while (it.hasNext()) {
        it.next();

        file_list.append(it.fileInfo().absoluteFilePath());
    }

    return file_list;
}

url_delta
url_diff(const QSet<QUrl> &old_urls, const QSet<QUrl> &new_urls)
{
    url_delta diff;

    for (const QUrl &url : new_urls)
        if (!old_urls.contains(url))
            diff.added.insert(url);

    for (const QUrl &url : old_urls)
        if (!new_urls.contains(url))
            diff.removed.insert(url);

    return diff;
}


std::optional<QStringList>
read_lines (const QString &path)
{
    QStringList lines;

    QFile file_object (path);

    if (!file_object.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return std::nullopt; // if it does not exist, safely return empty
    }

    QTextStream in (&file_object);

    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();

        if (!line.isEmpty()) {
            lines.append(std::move(line));
        }
    }

    return lines;
}

namespace
{

// a single thread runs writes in submission order
struct writer_pool : QThreadPool
{
    writer_pool () { setMaxThreadCount(1); }
};

// destroyed along with QCoreApplication, draining pending writes
Q_APPLICATION_STATIC(writer_pool, disk_writer)

// the upcast selects QtConcurrent::run's pool overload
QThreadPool *
write_pool ()
{
    return disk_writer();
}

// the lock syncs multiple instances of the player
bool
open_locked (QLockFile &lock_file, QFileDevice &file, QIODevice::OpenMode mode)
{
    if (!lock_file.tryLock(10000)) {
        const char *reason =
            lock_file.error() == QLockFile::LockFailedError ? "it stayed locked for more than 10 seconds." :
            lock_file.error() == QLockFile::PermissionError ? "there is no permission to create its lock file." :
                                                              "its lock file could not be created.";

        qCWarning(l_diskio) << "Failed to write to " << file.fileName() << " because " << reason;
        return false;
    }

    if (!file.open(mode | QIODevice::Text)) {
        qCWarning(l_diskio) << "Failed to open " << file.fileName() << " for writing:" << file.errorString();
        return false;
    }

    return true;
}

bool
stream_lines (QFileDevice &file, const QStringList &lines)
{
    QTextStream out (&file);

    for (const QString &line : lines) {
        out << line << "\n";
    }

    out.flush();

    if (out.status() != QTextStream::Ok) {
        qCWarning(l_diskio) << "Failed to write to " << file.fileName() << ":" << file.errorString();
        return false;
    }

    return true;
}

bool
replace_contents (const QString &path, const QStringList &lines)
{
    // declared before the file, so it is released after the file is closed
    QLockFile lock_file (path + QStringLiteral(".lock"));
    QSaveFile file (path);

    // returning before commit() leaves the old content untouched
    if (!open_locked(lock_file, file, QIODevice::WriteOnly) || !stream_lines(file, lines)) {
        return false;
    }

    if (!file.commit()) {
        qCWarning(l_diskio) << "Failed to commit " << path << ":" << file.errorString();
        return false;
    }

    return true;
}

bool
extend_contents (const QString &path, QStringList lines)
{
    QLockFile lock_file (path + QStringLiteral(".lock"));
    QFile file (path);

    // ReadWrite: the last byte has to be inspected
    if (!open_locked(lock_file, file, QIODevice::ReadWrite | QIODevice::Append)) {
        return false;
    }

    char last = '\n';

    if (file.size() > 0 && (!file.seek(file.size() - 1) || !file.getChar(&last))) {
        qCWarning(l_diskio) << "Failed to read the end of " << path << ":" << file.errorString();
        return false;
    }

    // never glue the first new line to an unterminated last one
    if (last != '\n') {
        lines.prepend(QString());
    }

    return stream_lines(file, lines);
}

}

QFuture<bool>
write_lines (const QString &path, QStringList lines)
{
    return QtConcurrent::run(write_pool(), replace_contents, path, std::move(lines));
}

QFuture<bool>
append_lines (const QString &path, QStringList lines)
{
    return QtConcurrent::run(write_pool(), extend_contents, path, std::move(lines));
}

bool
move_to_trash(const QString &path)
{
    QFile file(path);
    if (!file.exists() || !QFile::supportsMoveToTrash()) {
        return false;
    }

    if (!file.moveToTrash()) {
        qCWarning (l_diskio) << "Failed to move file to trash:" << file.errorString();
        return false;
    }

    return true;
}

bool
rename_file (const QString &src_path, const QString &dest_path)
{
    if (!QFile::exists(src_path)) {
        qCWarning (l_diskio) << "File to rename" << src_path << "does not exist.";
        return false;
    }

    return QFile::rename (src_path, dest_path);
}

}
