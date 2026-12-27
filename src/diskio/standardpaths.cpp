#include "standardpaths.hpp"

#include <QDir>
#include <QStandardPaths>

namespace standardpaths
{

QString
dir (standard_dirs type)
{
    QString path;

    switch (type) {
    case standard_dirs::appdata:
        path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        break;

    case standard_dirs::cache:
        path = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        break;

    case standard_dirs::configuration:
        path = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        break;

    // The directory where covers caches its thumbnails
    case standard_dirs::thumbnails:
        path = QDir(dir(standard_dirs::cache)).absoluteFilePath(QStringLiteral("thumbnails"));
        break;

    // The directory containing the playlists. Every plain text file with a list of paths
    // counts as a playlist.
    case standard_dirs::playlists:
        path = QDir(dir(standard_dirs::appdata)).absoluteFilePath(QStringLiteral("playlists"));
        break;
    }

    // Guarantee the directory exists
    QDir().mkpath(path);
    return path;
}

QString
file (standard_files type)
{
    QString path;
    switch (type) {
        case standard_files::playbackhistory:
            path = QDir(dir(standard_dirs::appdata)).absoluteFilePath(QStringLiteral("playbackhistory"));
    }

    return path;
}

}
