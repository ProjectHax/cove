#pragma once

#include "core/Types.hpp"
#include "core/models/TransferItem.hpp"
#include "protocol/IProtocolHandler.hpp"
#include <QElapsedTimer>
#include <QObject>
#include <QThread>
#include <atomic>
#include <memory>

namespace cove {

class BandwidthLimiter;

class TransferWorker : public QObject {
    Q_OBJECT

public:
    TransferWorker(const TransferItem& item, ProtocolHandlerPtr handler,
                   BandwidthLimiter* limiter = nullptr,
                   int bufferSize = DefaultBufferSize,
                   bool preserveTimestamp = true,
                   bool preservePermissions = true,
                   QObject* parent = nullptr);
    ~TransferWorker() override;

    void start();
    void cancel();

    bool waitForFinished(int timeoutMs = 5000);

    [[nodiscard]] bool isRunning() const { return thread_ && thread_->isRunning(); }
    [[nodiscard]] bool isCancelled() const { return cancelled_.load(); }
    [[nodiscard]] QThread* workerThread() const { return thread_.get(); }
    [[nodiscard]] TransferId transferId() const { return item_.id(); }

Q_SIGNALS:
    void started(const TransferId& id);
    void progress(const TransferId& id, FileSize transferred, FileSize total, double speed);
    void finished(const TransferId& id, bool success, bool cancelled, const QString& error);

private:
    void run();
    Result<void> performDownload();
    Result<void> performUpload();
    void onProgress(FileSize transferred, FileSize total);

    TransferItem item_;
    ProtocolHandlerPtr handler_;
    BandwidthLimiter* limiter_;
    int bufferSize_;
    bool preserveTimestamp_ = true;
    bool preservePermissions_ = true;
    // TransferWorker owns its QThread directly; TransferManager retires the worker
    // asynchronously after QThread::finished so QThread is never destroyed while running.
    std::unique_ptr<QThread> thread_;
    std::atomic<bool> started_{false};
    std::atomic<bool> cancelled_{false};
    QElapsedTimer speedTimer_;
    QElapsedTimer emitTimer_;
    FileSize lastSpeedBytes_{0};
};

} // namespace cove
