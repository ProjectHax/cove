#include "TransferManager.hpp"
#include "ConnectionManager.hpp"
#include "core/config/Config.hpp"
#include "transfer/BandwidthLimiter.hpp"
#include "transfer/TransferQueue.hpp"
#include "transfer/TransferWorker.hpp"
#include <QMetaObject>
#include <algorithm>

namespace cove {

TransferManager& TransferManager::instance() {
    static TransferManager instance;
    return instance;
}

TransferManager::TransferManager(QObject* parent)
    : QObject(parent)
    , queue_(std::make_unique<TransferQueue>())
    , bandwidthLimiter_(std::make_unique<BandwidthLimiter>())
    , maxConcurrent_(qBound(1, Config::instance().maxConcurrentTransfers(), 10))
{
    const auto& cfg = Config::instance();
    if (cfg.bandwidthLimitEnabled() && cfg.bandwidthLimit() > 0) {
        bandwidthLimiter_->setLimit(cfg.bandwidthLimit());
    }
}

TransferManager::~TransferManager() {
    blockSignals(true);

    for (auto& [id, worker] : activeWorkers_) {
        if (worker) {
            worker->disconnect(this);
            worker->cancel();
        }
    }
    for (auto& worker : retiringWorkers_) {
        if (worker) {
            worker->disconnect(this);
            worker->cancel();
        }
    }

    for (auto& [id, worker] : activeWorkers_) {
        if (worker) {
            worker->waitForFinished(5000);
        }
    }
    for (auto& worker : retiringWorkers_) {
        if (worker) {
            worker->waitForFinished(5000);
        }
    }

    activeWorkers_.clear();
    retiringWorkers_.clear();
    handlers_.clear();
}

TransferId TransferManager::queueDownload(ProtocolHandlerPtr handler,
                                           const QString& remotePath,
                                           const QString& localPath) {
    if (!handler) {
        return {};
    }

    TransferItem item(localPath, remotePath, TransferDirection::Download,
                      handler->connectionId());

    handlers_[item.id()] = std::move(handler);
    queue_->enqueue(item);

    Q_EMIT transferAdded(item);
    Q_EMIT queueChanged();

    processQueue();

    return item.id();
}

TransferId TransferManager::queueUpload(ProtocolHandlerPtr handler,
                                         const QString& localPath,
                                         const QString& remotePath) {
    if (!handler) {
        return {};
    }

    TransferItem item(localPath, remotePath, TransferDirection::Upload,
                      handler->connectionId());

    handlers_[item.id()] = std::move(handler);
    queue_->enqueue(item);

    Q_EMIT transferAdded(item);
    Q_EMIT queueChanged();

    processQueue();

    return item.id();
}

void TransferManager::processQueue() {
    if (paused_) {
        return;
    }

    const auto& cfg = Config::instance();
    const int bufferSize = cfg.transferBufferSize();
    const bool preserveTs = cfg.preserveTimestamps();
    const bool preservePerms = cfg.preservePermissions();

    while (static_cast<int>(activeWorkers_.size()) < maxConcurrent_ && !queue_->isEmpty()) {
        auto item = queue_->dequeue();
        if (!item) {
            break;
        }

        ProtocolHandlerPtr handler;
        if (auto handlerIt = handlers_.find(item->id()); handlerIt != handlers_.end()) {
            handler = handlerIt->second;
        }
        if (!handler) {
            handler = ConnectionManager::instance().getHandler(item->connectionId());
            if (handler) {
                handlers_[item->id()] = handler;
            }
        }

        if (!handler || !handler->isConnected()) {
            const QString err = QStringLiteral("Connection is no longer active");
            queue_->setFailed(item->id(), err);
            handlers_.erase(item->id());
            Q_EMIT transferFailed(item->id(), err);
            Q_EMIT queueChanged();
            continue;
        }

        auto worker = std::make_unique<TransferWorker>(
            *item, handler, bandwidthLimiter_.get(), bufferSize, preserveTs, preservePerms);
        TransferWorker* rawWorker = worker.get();

        connect(rawWorker, &TransferWorker::progress, this,
            [this](const TransferId& id, FileSize transferred, FileSize total, double speed) {
                updateTransferProgress(id, transferred, total, speed);
            }, Qt::QueuedConnection);

        connect(rawWorker, &TransferWorker::finished, this,
            [this](const TransferId& id, bool success, bool cancelled, const QString& error) {
                onTransferFinished(id, success, cancelled, error);
            }, Qt::QueuedConnection);

        // Store in activeWorkers_ BEFORE starting the thread to avoid races
        activeWorkers_[item->id()] = std::move(worker);
        rawWorker->start();

        if (QThread* thread = rawWorker->workerThread()) {
            connect(thread, &QThread::finished, this,
                [this, rawWorker]() {
                    reapRetiredWorker(rawWorker);
                }, Qt::QueuedConnection);
        }

        Q_EMIT transferStarted(item->id());
    }
}

void TransferManager::retireWorker(const TransferId& id, bool cancelWorker) {
    auto it = activeWorkers_.find(id);
    if (it == activeWorkers_.end()) {
        return;
    }

    std::unique_ptr<TransferWorker> worker = std::move(it->second);
    activeWorkers_.erase(it);

    if (!worker) {
        return;
    }

    TransferWorker* rawWorker = worker.get();
    // Disconnect progress/finished so stale queued signals from this worker are ignored
    rawWorker->disconnect(this);
    if (cancelWorker) {
        rawWorker->cancel();
    }

    retiringWorkers_.push_back(std::move(worker));

    // If the QThread already exited before retireWorker ran, reap on the next event loop turn
    if (!rawWorker->isRunning()) {
        QMetaObject::invokeMethod(this, [this, rawWorker]() {
            reapRetiredWorker(rawWorker);
        }, Qt::QueuedConnection);
    }
}

void TransferManager::reapRetiredWorker(TransferWorker* rawWorker) {
    auto it = std::find_if(retiringWorkers_.begin(), retiringWorkers_.end(),
        [rawWorker](const std::unique_ptr<TransferWorker>& w) {
            return w.get() == rawWorker;
        });

    if (it == retiringWorkers_.end()) {
        return;
    }

    if ((*it)->isRunning()) {
        // Wait briefly for OS thread teardown; if still running, QThread::finished will call us again
        if (!(*it)->waitForFinished(100)) {
            return;
        }
    }

    retiringWorkers_.erase(it);
}

void TransferManager::onTransferFinished(const TransferId& id, bool success,
                                          bool cancelled, const QString& error) {
    if (activeWorkers_.find(id) == activeWorkers_.end()) {
        // Already retired (cancelled, paused, or removed)
        return;
    }

    retireWorker(id, false);
    handlers_.erase(id);

    if (success) {
        queue_->setCompleted(id);
        Q_EMIT transferCompleted(id);
        if (Config::instance().autoClearCompleted()) {
            queue_->remove(id);
            Q_EMIT transferRemoved(id);
        }
    } else if (cancelled) {
        queue_->setCancelled(id);
        Q_EMIT transferCancelled(id);
    } else {
        queue_->setFailed(id, error);
        Q_EMIT transferFailed(id, error);
    }

    Q_EMIT queueChanged();
    processQueue();
}

void TransferManager::updateTransferProgress(const TransferId& id,
                                              FileSize transferred,
                                              FileSize total,
                                              double speed) {
    if (activeWorkers_.find(id) == activeWorkers_.end()) {
        return;
    }

    queue_->updateProgress(id, transferred, total, speed);
    Q_EMIT transferProgress(id, transferred, total, speed);
}

void TransferManager::startTransfer(const TransferId& id) {
    if (activeWorkers_.count(id) > 0) {
        return;
    }

    auto item = queue_->find(id);
    if (!item || item->status() != TransferStatus::Paused) {
        return;
    }

    paused_ = false;
    queue_->updateStatus(id, TransferStatus::Pending);
    Q_EMIT transferResumed(id);
    Q_EMIT queueChanged();
    processQueue();
}

void TransferManager::pauseTransfer(const TransferId& id) {
    auto item = queue_->find(id);
    if (!item) {
        return;
    }

    // Cancel the in-flight worker so the protocol handler mutex is immediately released,
    // while keeping transferredBytes in the queue so resumeTransfer() resumes from offset.
    if (activeWorkers_.count(id) > 0) {
        retireWorker(id, true);
        queue_->setPaused(id);
        Q_EMIT transferPaused(id);
        Q_EMIT queueChanged();
        processQueue();
    } else if (item->status() == TransferStatus::Pending) {
        queue_->setPaused(id);
        Q_EMIT transferPaused(id);
        Q_EMIT queueChanged();
    }
}

void TransferManager::resumeTransfer(const TransferId& id) {
    startTransfer(id);
}

void TransferManager::cancelTransfer(const TransferId& id) {
    retireWorker(id, true);
    queue_->remove(id);
    handlers_.erase(id);

    Q_EMIT transferCancelled(id);
    Q_EMIT queueChanged();
    processQueue();
}

void TransferManager::retryTransfer(const TransferId& id) {
    if (!queue_->markForRetry(id)) {
        return;
    }

    paused_ = false;
    Q_EMIT queueChanged();
    processQueue();
}

void TransferManager::removeTransfer(const TransferId& id) {
    retireWorker(id, true);
    queue_->remove(id);
    handlers_.erase(id);

    Q_EMIT transferRemoved(id);
    Q_EMIT queueChanged();
    processQueue();
}

void TransferManager::cancelTransfersForConnection(const ConnectionId& connectionId) {
    const auto ids = queue_->idsByConnection(connectionId);
    bool changed = false;

    for (const TransferId& id : ids) {
        const bool wasActive = activeWorkers_.count(id) > 0;
        if (wasActive) {
            retireWorker(id, true);
            queue_->setCancelled(id);
            handlers_.erase(id);
            Q_EMIT transferCancelled(id);
            changed = true;
        } else {
            auto item = queue_->find(id);
            if (item && (item->status() == TransferStatus::Pending ||
                         item->status() == TransferStatus::Paused)) {
                queue_->setCancelled(id);
                handlers_.erase(id);
                Q_EMIT transferCancelled(id);
                changed = true;
            } else {
                handlers_.erase(id);
            }
        }
    }

    if (changed) {
        Q_EMIT queueChanged();
        processQueue();
    }
}

void TransferManager::startAll() {
    paused_ = false;
    bool changed = false;

    for (const auto& item : queue_->allItems()) {
        if (item.status() == TransferStatus::Paused) {
            queue_->updateStatus(item.id(), TransferStatus::Pending);
            Q_EMIT transferResumed(item.id());
            changed = true;
        }
    }

    if (changed) {
        Q_EMIT queueChanged();
    }
    processQueue();
}

void TransferManager::pauseAll() {
    paused_ = true;

    std::vector<TransferId> activeIds;
    activeIds.reserve(activeWorkers_.size());
    for (const auto& [id, _] : activeWorkers_) {
        activeIds.push_back(id);
    }

    bool changed = false;
    for (const TransferId& id : activeIds) {
        retireWorker(id, true);
        queue_->setPaused(id);
        Q_EMIT transferPaused(id);
        changed = true;
    }

    for (const auto& item : queue_->allItems()) {
        if (item.status() == TransferStatus::Pending) {
            queue_->setPaused(item.id());
            Q_EMIT transferPaused(item.id());
            changed = true;
        }
    }

    if (changed) {
        Q_EMIT queueChanged();
    }
}

void TransferManager::cancelAll() {
    std::vector<TransferId> ids;
    ids.reserve(activeWorkers_.size());
    for (const auto& [id, _] : activeWorkers_) {
        ids.push_back(id);
    }

    for (const TransferId& id : ids) {
        retireWorker(id, true);
        handlers_.erase(id);
        Q_EMIT transferCancelled(id);
    }

    queue_->clear();
    handlers_.clear();
    paused_ = false;

    Q_EMIT queueChanged();
}

void TransferManager::clearCompleted() {
    queue_->removeCompleted();
    Q_EMIT queueChanged();
}

std::optional<TransferItem> TransferManager::getTransfer(const TransferId& id) const {
    return queue_->find(id);
}

std::vector<TransferItem> TransferManager::allTransfers() const {
    return queue_->allItems();
}

std::vector<TransferItem> TransferManager::activeTransfers() const {
    std::vector<TransferItem> result;
    for (const auto& item : queue_->allItems()) {
        if (item.status() == TransferStatus::InProgress) {
            result.push_back(item);
        }
    }
    return result;
}

std::vector<TransferItem> TransferManager::pendingTransfers() const {
    std::vector<TransferItem> result;
    for (const auto& item : queue_->allItems()) {
        if (item.status() == TransferStatus::Pending) {
            result.push_back(item);
        }
    }
    return result;
}

std::vector<TransferItem> TransferManager::completedTransfers() const {
    std::vector<TransferItem> result;
    for (const auto& item : queue_->allItems()) {
        if (item.status() == TransferStatus::Completed) {
            result.push_back(item);
        }
    }
    return result;
}

std::vector<TransferItem> TransferManager::failedTransfers() const {
    std::vector<TransferItem> result;
    for (const auto& item : queue_->allItems()) {
        if (item.status() == TransferStatus::Failed) {
            result.push_back(item);
        }
    }
    return result;
}

int TransferManager::transferCount() const {
    return queue_->size();
}

int TransferManager::activeTransferCount() const {
    return static_cast<int>(activeWorkers_.size());
}

int TransferManager::pendingTransferCount() const {
    return queue_->pendingCount();
}

double TransferManager::totalProgress() const {
    auto items = queue_->allItems();
    if (items.empty()) {
        return 0.0;
    }

    FileSize activeTotal = 0;
    FileSize activeTransferred = 0;
    bool hasInFlight = false;

    for (const auto& item : items) {
        if (item.status() == TransferStatus::InProgress ||
            item.status() == TransferStatus::Pending ||
            item.status() == TransferStatus::Paused) {
            hasInFlight = true;
            activeTotal += item.totalBytes();
            activeTransferred += std::min(item.transferredBytes(),
                                          item.totalBytes() > 0 ? item.totalBytes() : item.transferredBytes());
        }
    }

    if (hasInFlight) {
        if (activeTotal <= 0) return 0.0;
        return std::clamp(static_cast<double>(activeTransferred) /
                          static_cast<double>(activeTotal) * 100.0, 0.0, 100.0);
    }

    FileSize totalBytes = 0;
    FileSize transferredBytes = 0;
    for (const auto& item : items) {
        if (item.status() == TransferStatus::Completed) {
            totalBytes += item.totalBytes();
            transferredBytes += item.totalBytes();
        }
    }
    if (totalBytes <= 0) return 0.0;
    return std::clamp(static_cast<double>(transferredBytes) /
                      static_cast<double>(totalBytes) * 100.0, 0.0, 100.0);
}

double TransferManager::totalSpeed() const {
    double total = 0.0;
    for (const auto& [id, _] : activeWorkers_) {
        auto item = queue_->find(id);
        if (item && item->speed() > 0.0) {
            total += item->speed();
        }
    }
    return total;
}

void TransferManager::setMaxConcurrentTransfers(int count) {
    maxConcurrent_ = qBound(1, count, 10);
    processQueue();
}

int TransferManager::maxConcurrentTransfers() const {
    return maxConcurrent_;
}

void TransferManager::setBandwidthLimit(FileSize bytesPerSecond) {
    bandwidthLimiter_->setLimit(bytesPerSecond);
}

FileSize TransferManager::bandwidthLimit() const {
    return bandwidthLimiter_->limit();
}

} // namespace cove
