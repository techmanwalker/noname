#pragma once

#include "abstractmediasequence.hpp"
#include "permutationproxy.hpp"

#include <QModelIndex>
#include <QPersistentModelIndex>

#include <QObject>

#include <concepts>
#include <tuple>
#include <variant>
#include <vector>

// A projector is a slave of one AbstractMediaSequence: it never writes to it. Writes go to the
// sequence and every stage follows through its signals; the projector only translates indices,
// routes moves and checks that nothing was lost on the way.
//
//   sequence -> stage 0 -> stage 1 -> ... -> projection()
//
// Indices taken and returned are in projection() space unless a name says "source".
class SequenceProjectorBase
{
public:
    SequenceProjectorBase(const SequenceProjectorBase &) = delete;
    SequenceProjectorBase &operator= (const SequenceProjectorBase &) = delete;

    /// the model to present: the last stage, or the sequence itself with no stages
    QAbstractItemModel *projection () const { return m_top; }

    // --- index translation, through every stage
    QModelIndex           to_source   (const QModelIndex &projected) const;
    QModelIndex           from_source (const QModelIndex &source) const;

    // The item right before/after `projected`, with no exceptions: what the owner makes of
    // the ends (repeat, wrap) is the owner's business.
    QPersistentModelIndex predecessor_of (const QModelIndex &projected) const;
    QPersistentModelIndex successor_of   (const QModelIndex &projected) const;

    /// True if any stage is active: then a move is a presentation move (move_presented).
    /// Otherwise the projection IS the sequence and the owner moves the sequence itself.
    bool reorders_presentation () const;

    /// Reorders the topmost active stage only; the sequence and the stages below stay put.
    bool move_presented (const QPersistentModelIndex &src, const QPersistentModelIndex &dest);

    /// Moves `src` to `dest`. With an active stage that is a presentation move. With none the
    /// projection IS the sequence, so the move is handed to `move_in_sequence` with the two
    /// sequence indices: the projector never writes to the sequence itself.
    template <std::invocable<QPersistentModelIndex, QPersistentModelIndex> Move>
    bool move (const QPersistentModelIndex &src, const QPersistentModelIndex &dest, Move move_in_sequence)
    {
        if (reorders_presentation()) return move_presented(src, dest);
        if (src.model() != m_top || dest.model() != m_top) return false;

        return move_in_sequence(QPersistentModelIndex(to_source(src)), QPersistentModelIndex(to_source(dest)));
    }

    /// `source_lead`: an index of the SEQUENCE, forwarded as the stage's lead hint.
    void set_active (PermutationProxy &stage, bool enabled, const QPersistentModelIndex &source_lead = {});

    /// Every item of the sequence is projected exactly once, and nothing else is. O(n).
    bool consistent () const;

    const std::vector<PermutationProxy *> &stages () const { return m_chain; }

protected:
    explicit SequenceProjectorBase (QAbstractItemModel &source);
    ~SequenceProjectorBase () = default;

    void link (PermutationProxy &stage);

    /// Debug builds: assert consistent() after each change the sequence announces. Call once
    /// the stages are linked, so the check runs after they have followed.
    void watch ();

    void verify () const;

private:
    QObject             m_guard; // the connections made by watch() end with the projector
    QAbstractItemModel *m_source;
    QAbstractItemModel *m_top;
    std::vector<PermutationProxy *> m_chain; // bottom to top
};

// The projections are template arguments: the chain is declared, in order, where it is owned.
//
//   SequenceProjector<ShuffleProjection>                         the play queue
//   SequenceProjector<SortByTitleProjection, ReverseProjection>  title, descending
template <std::derived_from<PermutationProxy>... Stages>
class SequenceProjector final : public SequenceProjectorBase
{
public:
    using SequenceProjectorBase::set_active; // the typed overload below would hide it

    explicit SequenceProjector (AbstractMediaSequence &source) : SequenceProjectorBase(source), m_sequence(source)
    {
        (link(std::get<Stages>(m_stages)), ...);
        watch();
    }

    template <typename Stage> requires (std::same_as<Stage, Stages> || ...)
    Stage &stage () { return std::get<Stage>(m_stages); }

    template <typename Stage> requires (std::same_as<Stage, Stages> || ...)
    const Stage &stage () const { return std::get<Stage>(m_stages); }

    template <typename Stage>
    void set_active (bool enabled, const QPersistentModelIndex &source_lead = {})
    {
        SequenceProjectorBase::set_active(stage<Stage>(), enabled, source_lead);
    }

    /// Arrange `Stage` again from scratch. Only while it is active.
    template <typename Stage>
    void rearrange ()
    {
        stage<Stage>().rearrange();
        verify();
    }

    // --- typed reads, in projected order

    /// Every item of type T, as presented.
    template <media_type T>
    QList<T> items () const
    {
        const QList<Types::Any> in_source_order = m_sequence.items();
        const QAbstractItemModel *top = projection();

        QList<T> presented;
        presented.reserve(in_source_order.size());
        for (int row = 0; row < top->rowCount(); ++row) {
            const Types::Any &item = in_source_order.at(to_source(top->index(row, 0)).row());
            if (const T *typed = std::get_if<T>(&item)) presented.append(*typed);
        }
        return presented;
    }

    /// The projected index of the first item whose member equals needle; invalid if none.
    template <typename MediaType, typename FieldType>
    QPersistentModelIndex find (FieldType MediaType::* member, const FieldType &needle) const
    {
        return QPersistentModelIndex(from_source(m_sequence.find(member, needle)));
    }

    template <media_type T>
    bool pointed_to (const QPersistentModelIndex &projected, std::invocable<T> auto callback) const
    {
        return m_sequence.pointed_to<T>(QPersistentModelIndex(to_source(projected)), std::move(callback));
    }

private:
    AbstractMediaSequence &m_sequence;
    std::tuple<Stages...> m_stages;
};
