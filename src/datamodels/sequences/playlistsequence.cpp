#include "playlistsequence.hpp"

#include "defaultroles.hpp"

PlaylistSequence::PlaylistSequence(QObject *parent)
    : AbstractMediaSequence(parent, container_roles)
{}
