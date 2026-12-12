#include "directorylist.hpp"

#include "defaultroles.hpp"

DirectoryList::DirectoryList(QObject *parent)
    : AbstractMediaSequence(parent, container_roles)
{}
