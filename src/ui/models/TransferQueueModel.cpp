#include "TransferQueueModel.hpp"
#include <algorithm>

namespace cove {

TransferQueueModel::TransferQueueModel(QObject* parent)
    : QAbstractTableModel(parent)
{
}

TransferQueueModel::~TransferQueueModel() = default;

int TransferQueueModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(items_.size());
}

int TransferQueueModel::columnCount(const QModelIndex&) const {
    return ColumnCount;
}

QVariant TransferQueueModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(items_.size())) {
        return {};
    }

    const TransferItem& item = items_[static_cast<size_t>(index.row())];

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
            case ColumnName:
                return item.fileName();
            case ColumnDirection:
                return item.directionString();
            case ColumnSize:
                return QStringLiteral("%1 / %2")
                    .arg(item.transferredString())
                    .arg(item.sizeString());
            case ColumnProgress:
                return QStringLiteral("%1%").arg(item.progress(), 0, 'f', 1);
            case ColumnSpeed:
                return item.isActive() ? item.speedString() : QString();
            case ColumnStatus:
                return item.statusString();
        }
    } else if (role == Qt::ToolTipRole) {
        if (!item.errorMessage().isEmpty()) {
            return item.errorMessage();
        }
        return item.direction() == TransferDirection::Download
            ? QStringLiteral("%1 → %2").arg(item.remotePath(), item.localPath())
            : QStringLiteral("%1 → %2").arg(item.localPath(), item.remotePath());
    } else if (role == TransferIdRole) {
        return QVariant::fromValue(item.id());
    } else if (role == TransferItemRole) {
        return QVariant::fromValue(item);
    } else if (role == ProgressRole) {
        return item.progress();
    } else if (role == SpeedRole) {
        return item.speed();
    } else if (role == StatusRole) {
        return static_cast<int>(item.status());
    }

    return {};
}

QVariant TransferQueueModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return {};
    }

    switch (section) {
        case ColumnName: return tr("File");
        case ColumnDirection: return tr("Direction");
        case ColumnSize: return tr("Size");
        case ColumnProgress: return tr("Progress");
        case ColumnSpeed: return tr("Speed");
        case ColumnStatus: return tr("Status");
    }

    return {};
}

void TransferQueueModel::setTransfers(const std::vector<TransferItem>& items) {
    beginResetModel();
    items_ = items;
    endResetModel();
}

void TransferQueueModel::updateTransfer(const TransferItem& item) {
    int row = rowForId(item.id());
    if (row >= 0) {
        items_[row] = item;
        Q_EMIT dataChanged(index(row, 0), index(row, ColumnCount - 1));
    } else {
        const int row = static_cast<int>(items_.size());
        beginInsertRows({}, row, row);
        items_.push_back(item);
        endInsertRows();
    }
}

void TransferQueueModel::removeTransfer(const TransferId& id) {
    int row = rowForId(id);
    if (row >= 0) {
        beginRemoveRows({}, row, row);
        items_.erase(items_.begin() + row);
        endRemoveRows();
    }
}

void TransferQueueModel::clear() {
    beginResetModel();
    items_.clear();
    endResetModel();
}

TransferItem TransferQueueModel::transferAt(int row) const {
    if (row < 0 || row >= static_cast<int>(items_.size())) {
        return {};
    }
    return items_[row];
}

std::optional<TransferItem> TransferQueueModel::findById(const TransferId& id) const {
    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });
    if (it != items_.end()) {
        return *it;
    }
    return std::nullopt;
}

int TransferQueueModel::rowForId(const TransferId& id) const {
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].id() == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace cove
