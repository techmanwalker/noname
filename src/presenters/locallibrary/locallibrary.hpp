#pragma once

#include "directorylist.hpp"
#include "mediatypes.hpp"

#include "virtual/locallibrary.hpp" // interface header
#include "virtual/confmanager.hpp"

#include <QFuture>
#include <QLoggingCategory>
#include <QUrl>

// Snapshots of directories built from the tracks of all known directories and other music sources, if ever supported
// Local Library Logical Database
class LocalLibraryLI : public DirectoryList, public LocalLibrary
{
    Q_OBJECT
    Q_INTERFACES(LocalLibrary)

public:
    explicit LocalLibraryLI(QObject *parent, std::shared_ptr<configuration::manager> confmanager);

    QString known_music_directories_path () const override;

    // Resolve what the snapshot of the given directory path(s) should become.
    [[nodiscard]] QFuture<Types::Directory> take_snapshot (const QUrl &dir_path);
    [[nodiscard]] QFuture<QList<Types::Directory>> take_snapshots (const QSet<QUrl> &paths);
    QFuture<void> refresh () override;

    QList<QUrl> paths ();
    QList<Types::Track> flattened () const override; // equivalent to "All Tracks"
    QStringList flattened_sources () const override;

    QList<Types::Artist> artists  () const override;
    QList<Types::Album>  albums   () const override;

    Types::Directory item_at (int row) override;

signals:
    void refresh_finished ();

private:
    std::shared_ptr<configuration::manager> cm;
};
