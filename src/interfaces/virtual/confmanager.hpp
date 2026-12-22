#pragma once

#include <QFuture>
#include <QStringList>

namespace configuration {

enum class setting {
    known_music_directories,
    shortcuts,
    window_geometry,
    volume,
    shuffle,
    repeat_mode
};

class manager
{

public:
    virtual ~manager() = default;

    virtual std::optional<QStringList> fetch_setting (setting s) = 0;

    // its QFuture means when the new content has finished writing to disk
    virtual QFuture<bool> write_setting (setting s, const QStringList &lines) = 0;

    // path of the file backing a setting
    virtual QString location (setting s) const = 0;

};

}
