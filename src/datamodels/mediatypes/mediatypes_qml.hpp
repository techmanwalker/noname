#pragma once

// QML type registration of the core media types.

#include <QtQmlIntegration>

#include <QObject>
#include <QVariant>

#include <variant>

#include "mediatypes.hpp"

namespace Types {

struct TrackForeign {
    Q_GADGET
    QML_FOREIGN(Types::Track)
    QML_VALUE_TYPE(track)
};

struct ArtistForeign {
    Q_GADGET
    QML_FOREIGN(Types::Artist)
    QML_VALUE_TYPE(artist)
};

struct AlbumForeign {
    Q_GADGET
    QML_FOREIGN(Types::Album)
    QML_VALUE_TYPE(album)
};

struct PlaylistForeign {
    Q_GADGET
    QML_FOREIGN(Types::Playlist)
    QML_VALUE_TYPE(playlist)
};

struct DirectoryForeign {
    Q_GADGET
    QML_FOREIGN(Types::Directory)
    QML_VALUE_TYPE(directory)
};

// Tells the media value types apart from QML, which sees them all as `var`.
// Type mirrors Types::Any, alternative by alternative.
class MediaType : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    enum Type { Invalid = -1, Track, Artist, Album, Playlist, Directory };
    Q_ENUM(Type)

    static_assert(std::variant_size_v<Types::Any> == Directory + 1,
                  "a new alternative in Types::Any needs its Type, in the same position");

    explicit MediaType(QObject *parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE Type of(const QVariant &item) const {
        return static_cast<Type>(index_in<Types::Any>(item.metaType()));
    }

    Q_INVOKABLE QList<Types::Track> tracksOf(const QVariantList &items) const {
        QList<Types::Track> out;
        for (const QVariant &item : items) {
            append_tracks<Types::Any>(item, out);
        }
        return out;
    }

private:
    template <typename Variant, std::size_t... Is>
    static int index_in_impl(QMetaType type, std::index_sequence<Is...>) {
        int found = -1;
        ([&] {
            using Alt = std::variant_alternative_t<Is, Variant>;
            if (found < 0 && QMetaType::fromType<Alt>() == type) {
                found = static_cast<int>(Is);
            }
        }(), ...);
        return found;
    }

    template <typename Variant>
    static int index_in(QMetaType type) {
        return index_in_impl<Variant>(type, std::make_index_sequence<std::variant_size_v<Variant>>{});
    }

    static void append(const Types::Track &track, QList<Types::Track> &out) {
        out.append(track);
    }

    static void append(const base_media_container_ &container, QList<Types::Track> &out) {
        out.append(container.tracks);
    }

    template <typename Variant, std::size_t... Is>
    static void append_tracks_impl(const QVariant &item, QList<Types::Track> &out, std::index_sequence<Is...>) {
        const QMetaType itemType = item.metaType();
        ([&] {
            using Alt = std::variant_alternative_t<Is, Variant>;
            if (itemType == QMetaType::fromType<Alt>()) {
                append(item.value<Alt>(), out);
            }
        }(), ...);
    }

    template <typename Variant>
    static void append_tracks(const QVariant &item, QList<Types::Track> &out) {
        append_tracks_impl<Variant>(item, out, std::make_index_sequence<std::variant_size_v<Variant>>{});
    }
};

}
