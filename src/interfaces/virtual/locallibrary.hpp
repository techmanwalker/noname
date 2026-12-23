#pragma once

#include <QFuture>

#include "mediatypes.hpp"

#include "interfaceid.hpp"

// The manager of your logical local library database
class LocalLibrary
{

public:
    virtual ~LocalLibrary () = default;

    // request to load to memory the metadata of the tracks configured in the
    // known music folders directories list
    virtual QFuture<void> refresh () = 0;

    virtual QList<Types::Track> flattened () const = 0;

    virtual QStringList flattened_sources () const = 0;

    virtual QList<Types::Artist> artists  () const = 0;
    virtual QList<Types::Album>  albums   () const = 0;

    virtual Types::Directory item_at (int row) = 0;

    virtual QString known_music_directories_path () const = 0;
};

inline constexpr const char* LocalLibrary_iid = interface_iid<"LocalLibrary">.buf;
Q_DECLARE_INTERFACE(LocalLibrary, LocalLibrary_iid)
