pragma Singleton
import QtQuick

import Player.MediaTypes

// How a Types:: media value reads in a row or a card. MediaDelegate takes its lines from
// here, and the ghosts of a drag use `metadata` as their metadataOf.
QtObject {
    // The item of a delegate row. An item model hands it over in its "model" role. A JS list
    // hands `model` over without its type, so MediaType.of() can't tell what it is: the item
    // comes from the list itself.
    function itemOf(source: var, index: int, model: var): var {
        return source.rowCount === undefined ? source[index] : model
    }

    // qml value types don't guarantee that gadget type identity is preserved

    function title(item: var): string {
        if (item.title.length > 0)
            return item.title

        // of() is only a hint; a demoted value still has shape
        switch (MediaType.of(item)) {
        case MediaType.Track:     return qsTr("Untitled Track")
        case MediaType.Artist:    return qsTr("Unknown Artist")
        case MediaType.Album:     return qsTr("Untitled Album")
        case MediaType.Playlist:  return qsTr("Untitled Playlist")
        case MediaType.Directory: return qsTr("Unnamed Folder")
        default:                  return qsTr("Untitled")
        }
    }

    // A track: artist · album. A container: creator · number of tracks. Only an album has
    // a creator of its own, and only when it is known: the others are what they list.
    function metadata(item: var): string {
        if (item.tracks === undefined) {          // a track
            const artist = item.artist.length > 0 ? item.artist : qsTr("Unknown Artist")
            return item.album.length > 0 ? artist + " · " + item.album : artist
        }

        const count = qsTr("%n track(s)", "tracks inside an artist, album, playlist or folder", item.tracks.length)
        const creator = item.artist !== undefined && item.artist.length > 0 ? item.artist : ""
        return creator.length > 0 ? creator + " · " + count : count
    }
}
