#pragma once

#include "abstractmediasequence.hpp"
#include "basicsequenceops.hpp"

#include <QObject>

// Directories identified by path: no two items share one, batch_upsert is the only way in.
// AbstractMediaSequence MUST stay the first base: the QML prototype is resolved from it
class DirectoryList : public AbstractMediaSequence,
                      public BasicSequenceOps<DirectoryList, Types::Directory>
{
    Q_OBJECT
    QML_ANONYMOUS

public:
    explicit DirectoryList(QObject *parent = nullptr);

    // not USING_SEQUENCE_OPS: that would also pull in the append names deleted below
    using BasicSequenceOps<DirectoryList, Types::Directory>::items;
    using BasicSequenceOps<DirectoryList, Types::Directory>::pointed_to;

    // would bypass the path uniqueness
    QPersistentModelIndex append (Types::Directory) = delete;
    template <media_sequence container>
    QList<QPersistentModelIndex> batch_append (container) = delete;

    // replaces the directory with the same path, appends otherwise; last occurrence wins
    void batch_upsert (QList<Types::Directory> incoming);
    void batch_upsert (Types::Directory incoming);
};
