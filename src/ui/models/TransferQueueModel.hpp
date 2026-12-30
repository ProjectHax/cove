#pragma once

#include "core/models/TransferItem.hpp"
#include <QAbstractTableModel>
#include <vector>

namespace cove {

class TransferQueueModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Columns {
        ColumnName = 0,
        ColumnDirection,
        ColumnSize,
        ColumnProgress,
        ColumnSpeed,
        ColumnStatus,
        ColumnCount
    };

    enum Roles {
        TransferIdRole = Qt::UserRole + 1,
        TransferItemRole,
        ProgressRole,
        SpeedRole,
        StatusRole
    };

    explicit TransferQueueModel(QObject* parent = nullptr);
    ~TransferQueueModel() override;

    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    void setTransfers(const std::vector<TransferItem>& items);
    void updateTransfer(const TransferItem& item);
    void removeTransfer(const TransferId& id);
    void clear();

    [[nodiscard]] TransferItem transferAt(int row) const;
    [[nodiscard]] std::optional<TransferItem> findById(const TransferId& id) const;
    [[nodiscard]] int rowForId(const TransferId& id) const;

private:
    std::vector<TransferItem> items_;
};

} // namespace cove
