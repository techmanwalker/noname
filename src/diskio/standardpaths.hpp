#pragma once

#include <QLoggingCategory>
#include <QUrl>

Q_DECLARE_LOGGING_CATEGORY(l_standardpaths)

namespace standardpaths {

enum class standard_dirs : std::uint8_t {
    appdata, // in linux it's the ~/.local/share/<project name> dir
    cache,
    configuration,
    thumbnails,
    playlists
};

enum class standard_files : std::uint8_t {
    playbackhistory
};

QString dir  (standard_dirs  type);
QString file (standard_files type);

}
