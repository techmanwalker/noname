#include "configuration.hpp"

#include "basicdiskio.hpp"
#include "standardpaths.hpp"

#include "virtual/confmanager.hpp"

#include <QDir>
#include <QLockFile>
#include <QStandardPaths>

#include <QtConcurrent/QtConcurrent>

namespace configuration {

QString
managerLI::location (setting s) const
{
    QString conf_file_name;

    switch (s) {
        case setting::known_music_directories:
            conf_file_name = "music_directories";
            break;
        case setting::shortcuts:
            conf_file_name = "shortcuts";
            break;
        case setting::window_geometry:
            conf_file_name = "window_geometry";
            break;
        case setting::volume:
            conf_file_name = "volume";
            break;
        case setting::shuffle:
            conf_file_name = "shuffle";
            break;
        case setting::repeat_mode:
            conf_file_name = "repeat_mode";
    }

    // should not happen unless someone leaves an unhandled enum value
    if (conf_file_name.isEmpty()) return {};

    QDir conf_dir (standardpaths::dir(standardpaths::standard_dirs::configuration));

    return conf_dir.absoluteFilePath(conf_file_name);
}

Q_LOGGING_CATEGORY(l_configuration, "memory.configuration");

// managerLI implementation

managerLI::managerLI(QObject *parent)
    : QObject (parent)
{
}

std::optional<QStringList>
managerLI::fetch_setting (setting s)
{
    return diskio::read_lines(location(s));
}


QFuture<bool>
managerLI::write_setting (setting s, const QStringList &lines)
{
    return diskio::write_lines(location(s), lines);
}

}
