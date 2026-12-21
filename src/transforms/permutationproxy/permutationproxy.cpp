#include "permutationproxy.hpp"

#include "rowruns.hpp"

#include <algorithm>
#include <functional>
#include <numeric>
#include <ranges>

PermutationProxy::PermutationProxy(bool active, QObject *parent)
    : QAbstractProxyModel(parent), m_active(active) {}

void
PermutationProxy::setSourceModel(QAbstractItemModel *source)
{
    beginResetModel();

    for (const QMetaObject::Connection &c : std::as_const(m_connections)) disconnect(c);
    m_connections.clear();

    QAbstractProxyModel::setSourceModel(source);

    // QAbstractProxyModel forwards nothing from the source: every signal that matters is wired here
    if (source) {
        m_connections = {
            connect(source, &QAbstractItemModel::rowsAboutToBeInserted, this, &PermutationProxy::on_source_rows_about_to_be_inserted),
            connect(source, &QAbstractItemModel::rowsInserted,          this, &PermutationProxy::on_source_rows_inserted),
            connect(source, &QAbstractItemModel::rowsAboutToBeRemoved,  this, &PermutationProxy::on_source_rows_about_to_be_removed),
            connect(source, &QAbstractItemModel::rowsRemoved,           this, &PermutationProxy::on_source_rows_removed),
            connect(source, &QAbstractItemModel::rowsAboutToBeMoved,    this, &PermutationProxy::on_source_rows_about_to_be_moved),
            connect(source, &QAbstractItemModel::rowsMoved,             this, &PermutationProxy::on_source_rows_moved),
            connect(source, &QAbstractItemModel::layoutAboutToBeChanged, this, &PermutationProxy::on_source_layout_about_to_be_changed),
            connect(source, &QAbstractItemModel::layoutChanged,          this, &PermutationProxy::on_source_layout_changed),
            connect(source, &QAbstractItemModel::dataChanged,           this, &PermutationProxy::on_source_data_changed),
            connect(source, &QAbstractItemModel::modelAboutToBeReset,   this, [this] { beginResetModel(); }),
            connect(source, &QAbstractItemModel::modelReset,            this, [this] { endResetModel(); }), // -> resetInternalData() rebuilds from the new source
        };
    }

    endResetModel(); // -> resetInternalData() builds the order
}

void PermutationProxy::resetInternalData()
{
    QAbstractProxyModel::resetInternalData();
    rebuild_order();
}

void
PermutationProxy::rebuild_order(const QPersistentModelIndex &lead)
{
    m_order.clear();
    if (m_active && sourceModel()) {
        m_order = arrange(lead);
        Q_ASSERT_X(static_cast<int>(m_order.size()) == sourceModel()->rowCount(),
                   "PermutationProxy::arrange", "An arrangement must place every source row.");
    }
    rebuild_rank();
    Q_ASSERT_X(consistent(), "PermutationProxy::rebuild_order", "The order is not a permutation of the source.");
}

void
PermutationProxy::rebuild_rank()
{
    m_rank.clear();
    if (!m_active || !sourceModel()) return;

    m_rank.assign(sourceModel()->rowCount(), -1);
    for (int p = 0; p < static_cast<int>(m_order.size()); ++p) {
        if (m_order[p] < static_cast<int>(m_rank.size())) m_rank[m_order[p]] = p;
    }
}

bool
PermutationProxy::consistent() const
{
    if (!sourceModel() || !m_active) return true; // identity: nothing to lose

    const int n = sourceModel()->rowCount();
    if (static_cast<int>(m_order.size()) != n || static_cast<int>(m_rank.size()) != n) return false;

    for (int p = 0; p < n; ++p) {
        const int s = m_order[p];
        if (s < 0 || s >= n || m_rank[s] != p) return false;
    }
    return true;
}

void
PermutationProxy::set_active(bool enabled, const QPersistentModelIndex &lead)
{
    if (enabled == m_active) return;
    reorder(enabled, lead);
}

void
PermutationProxy::rearrange(const QPersistentModelIndex &lead)
{
    if (m_active) reorder(true, lead);
}

bool
PermutationProxy::move_presented(const QPersistentModelIndex &src, const QPersistentModelIndex &dest)
{
    if (!m_active || src.model() != this || dest.model() != this) return false;

    const int from = src.row();
    const int to   = dest.row();
    if (from == to) return true;

    // same convention as AbstractMediaSequence::move_item: the destination is "insert before"
    // in pre-move numbering, so moving down must target the row after dest
    if (!beginMoveRows({}, from, from, {}, (from < to) ? to + 1 : to)) return false;

    // the entry at `from` ends at `to`; the entries in between shift by one
    if (from < to) std::rotate(m_order.begin() + from, m_order.begin() + from + 1, m_order.begin() + to + 1);
    else           std::rotate(m_order.begin() + to,   m_order.begin() + from,     m_order.begin() + from + 1);
    rebuild_rank();

    endMoveRows();
    Q_ASSERT_X(consistent(), "PermutationProxy::move_presented", "A move lost or invented a row.");
    return true;
}

void
PermutationProxy::reorder(bool enabled, const QPersistentModelIndex &lead)
{
    emit layoutAboutToBeChanged({}, QAbstractItemModel::VerticalSortHint);

    // remember where every persistent index points in the *source* ...
    const QModelIndexList stale = persistentIndexList();
    QModelIndexList sources;
    sources.reserve(stale.size());
    for (const QModelIndex &p : stale) sources.append(mapToSource(p));

    m_active = enabled;
    rebuild_order(lead);

    // ... and re-resolve them under the new projection
    QModelIndexList fresh;
    fresh.reserve(stale.size());
    for (const QModelIndex &s : std::as_const(sources)) fresh.append(mapFromSource(s));
    changePersistentIndexList(stale, fresh);

    emit layoutChanged({}, QAbstractItemModel::VerticalSortHint);
}

QModelIndex
PermutationProxy::mapToSource(const QModelIndex &proxy) const
{
    if (!sourceModel() || !proxy.isValid()) return {};

    const int row = proxy.row();
    if (!m_active) return sourceModel()->index(row, proxy.column());
    if (row < 0 || row >= static_cast<int>(m_order.size())) return {};

    return sourceModel()->index(m_order[row], proxy.column());
}

QModelIndex
PermutationProxy::mapFromSource(const QModelIndex &source) const
{
    if (!sourceModel() || !source.isValid()) return {};

    const int row = source.row();
    if (!m_active) return index(row, source.column());
    if (row < 0 || row >= static_cast<int>(m_rank.size()) || m_rank[row] < 0) return {};

    return index(m_rank[row], source.column());
}

QModelIndex
PermutationProxy::index(int row, int column, const QModelIndex &parent) const
{
    return hasIndex(row, column, parent) ? createIndex(row, column) : QModelIndex();
}

int
PermutationProxy::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid() || !sourceModel()) return 0;
    return m_active ? static_cast<int>(m_order.size()) : sourceModel()->rowCount();
}

int
PermutationProxy::columnCount(const QModelIndex &parent) const
{
    return (parent.isValid() || !sourceModel()) ? 0 : sourceModel()->columnCount();
}

std::vector<int>
PermutationProxy::place(std::vector<int> order, int first, int last)
{
    for (int row = first; row <= last; ++row) order.push_back(row);
    return order;
}

void
PermutationProxy::on_source_rows_about_to_be_inserted(const QModelIndex &parent, int first, int last)
{
    if (parent.isValid()) return;

    Q_ASSERT(!m_active || static_cast<int>(m_order.size()) == sourceModel()->rowCount());

    // active: the blocks are announced once the rows exist (see on_source_rows_inserted)
    if (!m_active) beginInsertRows({}, first, last);
}

void
PermutationProxy::on_source_rows_inserted(const QModelIndex &parent, int first, int last)
{
    if (parent.isValid()) return;

    if (!m_active) {
        endInsertRows();
        return;
    }

    const int count = last - first + 1;

    for (int &source_row : m_order) {
        if (source_row >= first) source_row += count;
    }

    // where every new row lands, then one announcement per run of adjacent ones
    const std::vector<int> placed = place(m_order, first, last);
    Q_ASSERT_X(placed.size() == m_order.size() + count, "PermutationProxy::place", "Every new row must be placed once.");

    std::vector<int> landed;
    for (int p = 0; p < static_cast<int>(placed.size()); ++p) {
        if (placed[p] >= first && placed[p] <= last) landed.push_back(p);
    }

    for (const RowRun &run : contiguous_runs(landed)) {
        beginInsertRows({}, run.first, run.last);
        m_order.insert(m_order.begin() + run.first, placed.begin() + run.first, placed.begin() + run.last + 1);
        rebuild_rank();
        endInsertRows();
    }

    Q_ASSERT_X(consistent(), "PermutationProxy::on_source_rows_inserted", "An insert lost or invented a row.");
}

void
PermutationProxy::on_source_rows_about_to_be_removed(const QModelIndex &parent, int first, int last)
{
    if (parent.isValid()) return;

    Q_ASSERT(!m_active || static_cast<int>(m_order.size()) == sourceModel()->rowCount());

    if (!m_active) {
        beginRemoveRows({}, first, last);
        return;
    }

    // A contiguous source range may be scattered in presented order: one removal per run
    // of adjacent presented rows, highest first so the remaining ones don't shift.
    std::vector<int> doomed;
    for (int s = first; s <= last; ++s) doomed.push_back(m_rank[s]);

    const std::vector<RowRun> runs = contiguous_runs(doomed);
    for (const RowRun &run : std::views::reverse(runs)) {
        beginRemoveRows({}, run.first, run.last);
        m_order.erase(m_order.begin() + run.first, m_order.begin() + run.last + 1);
        rebuild_rank();
        endRemoveRows();
    }
}

void
PermutationProxy::on_source_rows_removed(const QModelIndex &parent, int first, int last)
{
    if (parent.isValid()) return;

    if (!m_active) {
        endRemoveRows();
        return;
    }

    // rows already left the proxy; now the source numbering closes the gap
    const int count = last - first + 1;
    for (int &source_row : m_order) {
        if (source_row > last) source_row -= count;
    }
    rebuild_rank();
    Q_ASSERT_X(consistent(), "PermutationProxy::on_source_rows_removed", "A removal lost or kept a row.");
}

void
PermutationProxy::on_source_rows_about_to_be_moved(const QModelIndex &source_parent, int first, int last,
                                                   const QModelIndex &dest_parent, int dest_child)
{
    if (source_parent.isValid() || dest_parent.isValid()) return;

    // active: the presented order doesn't move, nothing to announce (see on_source_rows_moved)
    if (m_active) return;

    // identity mapping: same rows, same destination
    const bool ok = beginMoveRows({}, first, last, {}, dest_child);
    Q_ASSERT(ok);
    Q_UNUSED(ok);
}

void
PermutationProxy::on_source_rows_moved(const QModelIndex &source_parent, int first, int last,
                                       const QModelIndex &dest_parent, int dest_child)
{
    if (source_parent.isValid() || dest_parent.isValid()) return;

    if (!m_active) {
        endMoveRows();
        return;
    }

    // The same items sit at the same presented rows; only the source numbering shifted.
    // Renumber m_order so every entry keeps following its item. No signals: the view sees no change.
    const int count  = last - first + 1;
    const int landed = dest_child > last ? dest_child - count : dest_child; // first row of the block afterwards

    for (int &source_row : m_order) {
        if (source_row >= first && source_row <= last)
            source_row += landed - first;                                      // the moved block
        else if (dest_child > last && source_row > last && source_row < dest_child)
            source_row -= count;                                               // moved down: rows in between shift up
        else if (dest_child < first && source_row >= dest_child && source_row < first)
            source_row += count;                                               // moved up: rows in between shift down
    }
    rebuild_rank();
    Q_ASSERT_X(consistent(), "PermutationProxy::on_source_rows_moved", "A source move lost or invented a row.");
}

void
PermutationProxy::on_source_layout_about_to_be_changed(const QList<QPersistentModelIndex> &, QAbstractItemModel::LayoutChangeHint hint)
{
    if (m_active) {
        // The presented order will not change, only the source numbering. Pin every source row
        // so its new number can be read afterwards.
        const int n = sourceModel()->rowCount();
        m_pinned_rows.clear();
        m_pinned_rows.reserve(n);
        for (int row = 0; row < n; ++row) m_pinned_rows.append(QPersistentModelIndex(sourceModel()->index(row, 0)));
        return;
    }

    // identity: the view has to hear about it
    emit layoutAboutToBeChanged({}, hint);

    m_stale = persistentIndexList(); // after the emit: receivers may have pinned rows of ours
    m_stale_sources.clear();
    m_stale_sources.reserve(m_stale.size());
    for (const QModelIndex &p : std::as_const(m_stale)) m_stale_sources.append(QPersistentModelIndex(mapToSource(p)));
}

void
PermutationProxy::on_source_layout_changed(const QList<QPersistentModelIndex> &, QAbstractItemModel::LayoutChangeHint hint)
{
    if (m_active) {
        std::vector<int> new_row(m_pinned_rows.size());
        for (qsizetype row = 0; row < m_pinned_rows.size(); ++row) new_row[row] = m_pinned_rows[row].row();
        m_pinned_rows.clear();

        for (int &source_row : m_order) source_row = new_row[source_row];
        rebuild_rank();

        Q_ASSERT_X(consistent(), "PermutationProxy::on_source_layout_changed", "A source layout change lost or invented a row.");
        return;
    }

    QModelIndexList fresh;
    fresh.reserve(m_stale.size());
    for (const QPersistentModelIndex &s : std::as_const(m_stale_sources)) fresh.append(mapFromSource(s));
    changePersistentIndexList(m_stale, fresh);
    m_stale.clear();
    m_stale_sources.clear();

    emit layoutChanged({}, hint);
}

void
PermutationProxy::on_source_data_changed(const QModelIndex &top_left, const QModelIndex &bottom_right, const QList<int> &roles)
{
    // contiguous in the source, scattered when presented: one signal per row
    for (int row = top_left.row(); row <= bottom_right.row(); ++row) {
        const QModelIndex changed = mapFromSource(sourceModel()->index(row, top_left.column()));
        if (changed.isValid()) emit dataChanged(changed, changed, roles);
    }
}
