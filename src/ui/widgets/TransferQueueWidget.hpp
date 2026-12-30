#pragma once

#include "core/models/TransferItem.hpp"

#include <QWidget>

class QButtonGroup;
class QLabel;
class QSortFilterProxyModel;
class QTreeView;

namespace cove {

class TransferQueueModel;

class TransferQueueWidget : public QWidget {
    Q_OBJECT

public:
    explicit TransferQueueWidget(QWidget* parent = nullptr);
    ~TransferQueueWidget() override;

Q_SIGNALS:
    void collapseRequested();
    void summaryChanged(int activeCount, int totalCount, int failedCount,
                        int completedCount, double progressPercent, double speedBytesPerSec);

private Q_SLOTS:
    void onStartAll();
    void onPauseAll();
    void onCancelAll();
    void onClearCompleted();
    void onContextMenu(const QPoint& pos);
    void onTransferAdded(const TransferItem& item);
    void onTransferProgress(const TransferId& id, FileSize transferred, FileSize total, double speed);
    void onTransferCompleted(const TransferId& id);
    void onTransferFailed(const TransferId& id, const QString& error);

private:
    enum class FilterMode { All = 0, Active = 1, Failed = 2 };

    void setupUi();
    void setupConnections();
    void updateStats();

    QTreeView* treeView_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
    QButtonGroup* filterGroup_ = nullptr;
    TransferQueueModel* model_ = nullptr;
    QSortFilterProxyModel* proxy_ = nullptr;
};

} // namespace cove
