#pragma once

#include "core/Result.hpp"
#include "core/models/TransferItem.hpp"
#include "protocol/IProtocolHandler.hpp"
#include <QObject>
#include <QString>
#include <map>
#include <memory>
#include <vector>

namespace cove {

class TransferQueue;
class TransferWorker;
class BandwidthLimiter;

class TransferManager : public QObject {
    Q_OBJECT

public:
    static TransferManager& instance();

    TransferManager(const TransferManager&) = delete;
    TransferManager& operator=(const TransferManager&) = delete;

    TransferId queueDownload(ProtocolHandlerPtr handler,
                             const QString& remotePath,
                             const QString& localPath);

    TransferId queueUpload(ProtocolHandlerPtr handler,
                           const QString& localPath,
                           const QString& remotePath);

    void startTransfer(const TransferId& id);
    void pauseTransfer(const TransferId& id);
    void resumeTransfer(const TransferId& id);
    void cancelTransfer(const TransferId& id);
    void retryTransfer(const TransferId& id);
    void removeTransfer(const TransferId& id);

    void cancelTransfersForConnection(const ConnectionId& connectionId);

    void startAll();
    void pauseAll();
    void cancelAll();
    void clearCompleted();

    [[nodiscard]] std::optional<TransferItem> getTransfer(const TransferId& id) const;
    [[nodiscard]] std::vector<TransferItem> allTransfers() const;
    [[nodiscard]] std::vector<TransferItem> activeTransfers() const;
    [[nodiscard]] std::vector<TransferItem> pendingTransfers() const;
    [[nodiscard]] std::vector<TransferItem> completedTransfers() const;
    [[nodiscard]] std::vector<TransferItem> failedTransfers() const;

    [[nodiscard]] int transferCount() const;
    [[nodiscard]] int activeTransferCount() const;
    [[nodiscard]] int pendingTransferCount() const;

    [[nodiscard]] double totalProgress() const;
    [[nodiscard]] double totalSpeed() const;

    void setMaxConcurrentTransfers(int count);
    [[nodiscard]] int maxConcurrentTransfers() const;

    void setBandwidthLimit(FileSize bytesPerSecond);
    [[nodiscard]] FileSize bandwidthLimit() const;

Q_SIGNALS:
    void transferAdded(const TransferItem& item);
    void transferStarted(const TransferId& id);
    void transferProgress(const TransferId& id, FileSize transferred, FileSize total, double speed);
    void transferCompleted(const TransferId& id);
    void transferFailed(const TransferId& id, const QString& error);
    void transferCancelled(const TransferId& id);
    void transferPaused(const TransferId& id);
    void transferResumed(const TransferId& id);
    void transferRemoved(const TransferId& id);
    void queueChanged();

private:
    TransferManager(QObject* parent = nullptr);
    ~TransferManager() override;

    void processQueue();
    void retireWorker(const TransferId& id, bool cancelWorker);
    void reapRetiredWorker(TransferWorker* rawWorker);
    void onTransferFinished(const TransferId& id, bool success, bool cancelled, const QString& error);
    void updateTransferProgress(const TransferId& id, FileSize transferred, FileSize total, double speed);

    std::unique_ptr<TransferQueue> queue_;
    std::unique_ptr<BandwidthLimiter> bandwidthLimiter_;
    std::map<TransferId, std::unique_ptr<TransferWorker>> activeWorkers_;
    std::vector<std::unique_ptr<TransferWorker>> retiringWorkers_;
    std::map<TransferId, ProtocolHandlerPtr> handlers_;
    int maxConcurrent_ = 3;
    bool paused_ = false;
};

} // namespace cove
