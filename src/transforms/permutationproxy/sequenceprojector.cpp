#include "sequenceprojector.hpp"

#include <algorithm>

SequenceProjectorBase::SequenceProjectorBase(QAbstractItemModel &source)
    : m_source(&source), m_top(&source)
{}

void
SequenceProjectorBase::link(PermutationProxy &stage)
{
    stage.setSourceModel(m_top);
    m_chain.push_back(&stage);
    m_top = &stage;
}

QModelIndex
SequenceProjectorBase::to_source(const QModelIndex &projected) const
{
    QModelIndex idx = projected;
    for (auto stage = m_chain.rbegin(); stage != m_chain.rend(); ++stage) idx = (*stage)->mapToSource(idx);
    return idx;
}

QModelIndex
SequenceProjectorBase::from_source(const QModelIndex &source) const
{
    QModelIndex idx = source;
    for (const PermutationProxy *stage : m_chain) idx = stage->mapFromSource(idx);
    return idx;
}

QPersistentModelIndex
SequenceProjectorBase::predecessor_of(const QModelIndex &projected) const
{
    if (!projected.isValid() || projected.row() - 1 < 0) return {};

    return QPersistentModelIndex(m_top->index(projected.row() - 1, 0));
}

QPersistentModelIndex
SequenceProjectorBase::successor_of(const QModelIndex &projected) const
{
    if (!projected.isValid() || projected.row() + 1 >= m_top->rowCount()) return {};

    return QPersistentModelIndex(m_top->index(projected.row() + 1, 0));
}

bool
SequenceProjectorBase::reorders_presentation() const
{
    return std::ranges::any_of(m_chain, &PermutationProxy::active);
}

bool
SequenceProjectorBase::move_presented(const QPersistentModelIndex &src, const QPersistentModelIndex &dest)
{
    if (src.model() != m_top || dest.model() != m_top) return false;

    // the stages above the topmost active one are the identity, so rows carry over as they are
    const auto topmost = std::ranges::find_if(m_chain.rbegin(), m_chain.rend(), &PermutationProxy::active);
    if (topmost == m_chain.rend()) return false;

    PermutationProxy *stage = *topmost;
    const bool moved = stage->move_presented(QPersistentModelIndex(stage->index(src.row(), 0)),
                                             QPersistentModelIndex(stage->index(dest.row(), 0)));
    verify();
    return moved;
}

void
SequenceProjectorBase::set_active(PermutationProxy &stage, bool enabled, const QPersistentModelIndex &source_lead)
{
    // the lead lives in the sequence's space; the stage wants it in the space it reads from
    QModelIndex lead = source_lead;
    for (const PermutationProxy *below : m_chain) {
        if (below == &stage) break;
        lead = below->mapFromSource(lead);
    }

    stage.set_active(enabled, QPersistentModelIndex(lead));
    verify();
}

bool
SequenceProjectorBase::consistent() const
{
    if (!std::ranges::all_of(m_chain, &PermutationProxy::consistent)) return false;
    if (m_top->rowCount() != m_source->rowCount()) return false;

    for (int row = 0; row < m_top->rowCount(); ++row) {
        const QModelIndex source = to_source(m_top->index(row, 0));
        if (!source.isValid() || from_source(source).row() != row) return false;
    }
    return true;
}

void
SequenceProjectorBase::watch()
{
#ifndef QT_NO_DEBUG
    // connected after the stages': Qt runs slots in connection order, so by now they followed
    QObject::connect(m_source, &QAbstractItemModel::rowsInserted, &m_guard, [this] { verify(); });
    QObject::connect(m_source, &QAbstractItemModel::rowsRemoved,  &m_guard, [this] { verify(); });
    QObject::connect(m_source, &QAbstractItemModel::rowsMoved,    &m_guard, [this] { verify(); });
    QObject::connect(m_source, &QAbstractItemModel::layoutChanged, &m_guard, [this] { verify(); });
    QObject::connect(m_source, &QAbstractItemModel::modelReset,    &m_guard, [this] { verify(); });
#endif
}

void
SequenceProjectorBase::verify() const
{
    Q_ASSERT_X(consistent(), "SequenceProjector", "The projection and the sequence disagree on their items.");
}
