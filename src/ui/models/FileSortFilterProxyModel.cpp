#include "ui/models/FileSortFilterProxyModel.hpp"

#include "core/Types.hpp"

#include <QDateTime>

namespace cove {

namespace {
// Both FileSystemModel and RemoteFileModel define identical custom roles:
// NameRole = UserRole + 1, PathRole = +2, TypeRole = +3, SizeRole = +4,
// PermissionsRole = +5, ModifiedTimeRole = +6.
constexpr int kNameRole = Qt::UserRole + 1;
constexpr int kTypeRole = Qt::UserRole + 3;
constexpr int kSizeRole = Qt::UserRole + 4;
constexpr int kPermissionsRole = Qt::UserRole + 5;
constexpr int kModifiedTimeRole = Qt::UserRole + 6;
} // namespace

FileSortFilterProxyModel::FileSortFilterProxyModel(QObject* parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    setSortCaseSensitivity(Qt::CaseInsensitive);
}

void FileSortFilterProxyModel::setFilterText(const QString& text) {
    const QString trimmed = text.trimmed();
    if (filterText_ == trimmed)
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    filterText_ = trimmed;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    filterText_ = trimmed;
    invalidateFilter();
#endif
}

bool FileSortFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const {
    if (filterText_.isEmpty())
        return true;

    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    if (!idx.isValid())
        return false;

    const QString name = idx.data(kNameRole).isValid()
        ? idx.data(kNameRole).toString()
        : idx.data(Qt::DisplayRole).toString();
    return name.contains(filterText_, Qt::CaseInsensitive);
}

bool FileSortFilterProxyModel::lessThan(const QModelIndex& sourceLeft, const QModelIndex& sourceRight) const {
    const QModelIndex left0 = sourceLeft.siblingAtColumn(0);
    const QModelIndex right0 = sourceRight.siblingAtColumn(0);

    const bool leftIsDir = left0.data(kTypeRole).toInt() == static_cast<int>(FileType::Directory);
    const bool rightIsDir = right0.data(kTypeRole).toInt() == static_cast<int>(FileType::Directory);

    // Keep directories grouped at the top regardless of ascending/descending order.
    if (leftIsDir != rightIsDir) {
        return (sortOrder() == Qt::AscendingOrder) ? leftIsDir : rightIsDir;
    }

    const int col = sourceLeft.column();
    if (col == 1) {
        const qlonglong ls = left0.data(kSizeRole).toLongLong();
        const qlonglong rs = right0.data(kSizeRole).toLongLong();
        if (ls != rs)
            return ls < rs;
    } else if (col == 2) {
        const QString lp = left0.data(kPermissionsRole).toString();
        const QString rp = right0.data(kPermissionsRole).toString();
        const int cmp = lp.compare(rp, Qt::CaseInsensitive);
        if (cmp != 0)
            return cmp < 0;
    } else if (col == 3) {
        const QDateTime lt = left0.data(kModifiedTimeRole).toDateTime();
        const QDateTime rt = right0.data(kModifiedTimeRole).toDateTime();
        if (lt != rt)
            return lt < rt;
    }

    const QString ln = left0.data(kNameRole).isValid()
        ? left0.data(kNameRole).toString()
        : left0.data(Qt::DisplayRole).toString();
    const QString rn = right0.data(kNameRole).isValid()
        ? right0.data(kNameRole).toString()
        : right0.data(Qt::DisplayRole).toString();
    return ln.compare(rn, Qt::CaseInsensitive) < 0;
}

} // namespace cove
