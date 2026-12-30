#pragma once

#include <QSortFilterProxyModel>
#include <QString>

namespace cove {

// Provides directories-first sorting across Name, Size, Permissions, and Modified
// columns, plus live case-insensitive filename filtering for both local and
// remote file models.
class FileSortFilterProxyModel : public QSortFilterProxyModel {
    Q_OBJECT

public:
    explicit FileSortFilterProxyModel(QObject* parent = nullptr);

    void setFilterText(const QString& text);
    [[nodiscard]] QString filterText() const { return filterText_; }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
    bool lessThan(const QModelIndex& sourceLeft, const QModelIndex& sourceRight) const override;

private:
    QString filterText_;
};

} // namespace cove
