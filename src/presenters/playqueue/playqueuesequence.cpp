#include "playqueuesequence.hpp"

namespace sequence {

struct Access {
    static PlaylistSequence  &source  (State &s) { return s.m_source; }
    static auto              &view    (State &s) { return s.m_view; }
    static ShuffleProjection &shuffle (State &s) { return s.m_view.stage<ShuffleProjection>(); }
};

// every writer ends here: nothing may be lost or invented between the sequence and its projection
static void
verify ([[maybe_unused]] State &s)
{
    Q_ASSERT_X(Access::view(s).consistent(), "sequence", "The projection and the source disagree on their items.");
}

QAbstractItemModel *
projection (State &s)
{
    return Access::view(s).projection();
}

void
on_count_changed (State &s, const QObject *context, std::function<void()> callback)
{
    QObject::connect(&Access::source(s), &PlaylistSequence::count_changed, context, std::move(callback));
}

// --- index translation

QModelIndex
to_source (State &s, const QModelIndex &projected)
{
    return Access::view(s).to_source(projected);
}

QPersistentModelIndex
to_projected (State &s, const QModelIndex &source)
{
    return QPersistentModelIndex(Access::view(s).from_source(source));
}

QPersistentModelIndex predecessor_of (State &s, const QModelIndex &projected) { return Access::view(s).predecessor_of(projected); }
QPersistentModelIndex successor_of   (State &s, const QModelIndex &projected) { return Access::view(s).successor_of(projected); }

// --- readers

bool
shuffled (State &s)
{
    return Access::shuffle(s).active();
}

int
item_count (State &s)
{
    return Access::source(s).rowCount();
}

QList<Types::Track>
items (State &s)
{
    QList<Types::Track> in_source_order = Access::source(s).items();

    const auto &view = Access::view(s);
    if (!view.reorders_presentation()) return in_source_order;

    QAbstractItemModel *top = view.projection();

    QList<Types::Track> presented;
    presented.reserve(in_source_order.size());
    for (int row = 0; row < top->rowCount(); ++row) {
        presented.append(in_source_order.at(view.to_source(top->index(row, 0)).row()));
    }
    return presented;
}

QPersistentModelIndex
find_by_source (State &s, const QUrl &source)
{
    return to_projected(s, Access::source(s).find(&Types::Track::source, source));
}

bool
pointed_to (State &s, const QPersistentModelIndex &projected,
            const std::function<bool(const Types::Track &)> &callback)
{
    // mapToSource is the identity while unshuffled and the permutation while shuffled,
    // so this one call is the source's pointed_to in both modes
    return Access::source(s).pointed_to(
        QPersistentModelIndex(Access::view(s).to_source(projected)), callback);
}

// --- writers

void
clear (State &s)
{
    Access::source(s).clear();
    verify(s);
}
void
batch_append (State &s, QList<Types::Track> tracks)
{
    Access::source(s).batch_append(std::move(tracks));
    verify(s);
}
void
spawn (State &s, QList<Types::Track> tracks)
{
    batch_append(s, std::move(tracks));
    Access::shuffle(s).rearrange(); // no-op while unshuffled
    verify(s);
}

bool
move_item (State &s, const QPersistentModelIndex &src, const QPersistentModelIndex &dest)
{
    auto &view = Access::view(s);

    // an active stage moves alone; with none, the projection is the source: the real move
    const bool moved = view.reorders_presentation()
        ? view.move_presented(src, dest)
        : Access::source(s).move_item(to_source(s, src), to_source(s, dest));

    verify(s);
    return moved;
}

void
batch_remove (State &s, const QList<QPersistentModelIndex> &source_indices)
{
    Access::source(s).batch_remove(source_indices);
    verify(s);
}

void
set_shuffled (State &s, bool enabled, const QPersistentModelIndex &lead)
{
    Access::view(s).set_active<ShuffleProjection>(enabled, lead);
    verify(s);
}

}
