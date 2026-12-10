#include "directorylist.hpp"

#include "defaultroles.hpp"

DirectoryList::DirectoryList(QObject *parent)
    : AbstractMediaSequence(parent, container_roles)
{}

void
DirectoryList::batch_upsert (QList<Types::Directory> incoming)
{
    batch_upsert_by(&Types::Directory::path, std::move(incoming));
}

void
DirectoryList::batch_upsert (Types::Directory incoming)
{
    batch_upsert(QList<Types::Directory>(1, std::move(incoming)));
}
