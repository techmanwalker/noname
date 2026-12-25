#pragma once

#include <QPersistentModelIndex>

#include <functional>

#include "interfaceid.hpp"
#include "mediatypes.hpp"

class ShortcutsList
{

public:
    virtual ~ShortcutsList () = default;

    virtual bool pointed_to (const QPersistentModelIndex &idx,
                             std::function<bool(const Types::Track &)> callback) = 0;
};

inline constexpr const char* ShortcutsList_iid = interface_iid<"ShortcutsList">.buf;
Q_DECLARE_INTERFACE(ShortcutsList, ShortcutsList_iid)
