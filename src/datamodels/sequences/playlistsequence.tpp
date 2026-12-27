#pragma once

#include "abstractmediasequence.hpp"
#include "playlistsequence.hpp"

template <media_sequence container>
PlaylistSequence::PlaylistSequence(
    container tracks,
    QObject *parent
)
    : PlaylistSequence(parent)
{
    batch_append(std::move(tracks));
}

template <media_sequence container>
void
PlaylistSequence::respawn_list (container new_list)
{
    clear();

    // this version is synchronous
    batch_append(std::move(new_list));
}
