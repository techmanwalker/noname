#pragma once

#include <QFuture>
#include <QList>
#include <QLoggingCategory>

namespace diskio
{
Q_DECLARE_LOGGING_CATEGORY(l_diskio)

[[nodiscard ("Result of a file list operation unused, potential resources waste")]]
QStringList list_dir (const QString &dir, bool recursive = false);

[[nodiscard]]
std::optional<QStringList> read_lines (const QString &path);

QFuture<bool> write_lines (const QString &path, QStringList lines);

bool move_to_trash(const QString &path);

bool rename_file (const QString &src_path, const QString &dest_path);

}
