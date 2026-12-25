#pragma once

#include "abstractmediasequence.hpp"

#include "basicsequenceops.hpp"

#include "virtual/confmanager.hpp"
#include "virtual/shortcutslist.hpp"

#include <memory>

// Intended to end up showing in the Start page showing shortcuts to your favorite music.
class ShortcutsListLI :
    public AbstractMediaSequence,
    public BasicSequenceOps<ShortcutsListLI, Types::Track>,
    public ShortcutsList
{
    Q_OBJECT
    Q_INTERFACES(ShortcutsList)

public:
    explicit ShortcutsListLI(QObject *parent, std::shared_ptr<configuration::manager> confmanager);

    // Intended to any type of item to be shown on shortcuts
    // but the player currently only supports raw tracks, will be undone later when
    // actual album support is added

    USING_SEQUENCE_OPS(ShortcutsListLI, Types::Track);
    using AbstractMediaSequence::clear;

    // qualified, so it reaches the typed facade instead of recursing
    bool pointed_to (const QPersistentModelIndex &idx,
                     std::function<bool(const Types::Track &)> callback) override
    {
        return BasicSequenceOps<ShortcutsListLI, Types::Track>::pointed_to(idx, std::move(callback));
    }

    // shorthand
    QFuture<void> read_conf_and_load ();

private:
    std::shared_ptr<configuration::manager> cm;
};
