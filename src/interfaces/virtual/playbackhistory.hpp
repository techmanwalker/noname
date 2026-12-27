#pragma once

#include "interfaceid.hpp"
#include "mediatypes.hpp"

#include <functional>

#include <QFuture>

class PlaybackHistory
{
public:
    virtual ~PlaybackHistory () = default;

    virtual bool pointed_to (const QPersistentModelIndex &idx,
                             std::function<bool(const Types::Track &)> callback) = 0;

    virtual QFuture<void> stage (const QUrl &new_track) = 0;
};

inline constexpr const char* PlaybackHistory_iid = interface_iid<"PlaybackHistory">.buf;
Q_DECLARE_INTERFACE(PlaybackHistory, PlaybackHistory_iid)
