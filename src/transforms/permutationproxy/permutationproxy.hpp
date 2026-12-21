#pragma once

#include <QAbstractProxyModel>

#include <vector>

/// One stage of a projection chain: presents its source as a permutation of itself.
///
/// Inactive, it is the identity and forwards every signal untouched. Active, it keeps the order
/// (proxy row -> source row) and follows the source by reacting to its signals. Structure changes
/// (insert, remove, reset) always follow the source; a move on either side never reaches the other.
/// Subclasses only say how rows are arranged and where new rows land.
class PermutationProxy : public QAbstractProxyModel
{
    Q_OBJECT

public:
    explicit PermutationProxy(bool active, QObject *parent = nullptr);

    void setSourceModel(QAbstractItemModel *source) override;

    bool active() const { return m_active; }

    /// `lead` is an index of the SOURCE model, a hint for projections that care (shuffle).
    void set_active(bool enabled, const QPersistentModelIndex &lead = {});

    /// Arrange again from scratch, dropping manual moves. Only while active.
    void rearrange(const QPersistentModelIndex &lead = {});

    /// The item at presented row `src` ends up at presented row `dest`; the rows in between
    /// shift by one. Reorders this stage only: the source is untouched.
    /// False if inactive, or either index is invalid or not this model's.
    bool move_presented(const QPersistentModelIndex &src, const QPersistentModelIndex &dest);

    /// Every source row is presented exactly once and nothing else is.
    bool consistent() const;

    QModelIndex mapToSource   (const QModelIndex &proxy)  const override;
    QModelIndex mapFromSource (const QModelIndex &source) const override;

    QModelIndex index (int row, int column, const QModelIndex &parent = {}) const override;
    QModelIndex parent (const QModelIndex &) const override { return {}; }
    int rowCount    (const QModelIndex &parent = {}) const override;
    int columnCount (const QModelIndex &parent = {}) const override;

protected:
    /// The whole presented order (proxy row -> source row) for the source as it is now.
    virtual std::vector<int> arrange (const QPersistentModelIndex &lead) = 0;

    /// Source rows first..last are new. `order` is the presented order before them, already in
    /// the source's new numbering. Returns it with the new rows placed, anywhere, each one
    /// separately: every run of adjacent new rows is announced as one block. Default: the tail.
    virtual std::vector<int> place (std::vector<int> order, int first, int last);

    void resetInternalData() override;

private:
    void rebuild_order (const QPersistentModelIndex &lead = {});
    void rebuild_rank ();
    void reorder (bool enabled, const QPersistentModelIndex &lead);

    void on_source_rows_about_to_be_inserted (const QModelIndex &parent, int first, int last);
    void on_source_rows_inserted             (const QModelIndex &parent, int first, int last);
    void on_source_rows_about_to_be_removed  (const QModelIndex &parent, int first, int last);
    void on_source_rows_removed              (const QModelIndex &parent, int first, int last);
    void on_source_rows_about_to_be_moved    (const QModelIndex &source_parent, int first, int last, const QModelIndex &dest_parent, int dest_child);
    void on_source_rows_moved                (const QModelIndex &source_parent, int first, int last, const QModelIndex &dest_parent, int dest_child);
    void on_source_layout_about_to_be_changed (const QList<QPersistentModelIndex> &parents, QAbstractItemModel::LayoutChangeHint hint);
    void on_source_layout_changed             (const QList<QPersistentModelIndex> &parents, QAbstractItemModel::LayoutChangeHint hint);
    void on_source_data_changed (const QModelIndex &top_left, const QModelIndex &bottom_right, const QList<int> &roles);

    bool m_active;
    std::vector<int> m_order; // proxy row -> source row (empty while inactive)
    std::vector<int> m_rank;  // source row -> proxy row (inverse of m_order, -1 = absent)

    // across a source layout change
    QList<QPersistentModelIndex> m_pinned_rows;       // active: where every source row is
    QModelIndexList              m_stale;             // inactive: our persistent indices ...
    QList<QPersistentModelIndex> m_stale_sources;     // ... and the source rows they point to

    QList<QMetaObject::Connection> m_connections;
};
