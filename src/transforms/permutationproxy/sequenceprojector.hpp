#pragma once

#include "abstractmediasequence.hpp"
#include "permutationproxy.hpp"

#include <QModelIndex>
#include <QPersistentModelIndex>

#include <concepts>
#include <tuple>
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

    /// `source_lead`: an index of the SEQUENCE, forwarded as the stage's lead hint.
    void set_active (PermutationProxy &stage, bool enabled, const QPersistentModelIndex &source_lead = {});

    /// Every item of the sequence is projected exactly once, and nothing else is. O(n).
    bool consistent () const;

    const std::vector<PermutationProxy *> &stages () const { return m_chain; }

protected:
    explicit SequenceProjectorBase (QAbstractItemModel &source);
    ~SequenceProjectorBase () = default;

    void link (PermutationProxy &stage);

private:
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

    explicit SequenceProjector (AbstractMediaSequence &source) : SequenceProjectorBase(source)
    {
        (link(std::get<Stages>(m_stages)), ...);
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

private:
    std::tuple<Stages...> m_stages;
};
