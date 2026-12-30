#include "TransferQueue.hpp"
#include <QDateTime>
#include <QMutexLocker>
#include <algorithm>

namespace cove {

bool TransferQueue::enqueue(const TransferItem& item) {
    QMutexLocker locker(&mutex_);

    auto existing = std::find_if(items_.begin(), items_.end(),
        [&item](const TransferItem& i) { return i.id() == item.id(); });
    if (existing != items_.end()) {
        return false;
    }

    items_.push_back(item);

    std::stable_sort(items_.begin(), items_.end(),
        [](const TransferItem& a, const TransferItem& b) {
            return a.priority() > b.priority();
        });
    return true;
}

std::optional<TransferItem> TransferQueue::dequeue() {
    QMutexLocker locker(&mutex_);

    for (auto it = items_.begin(); it != items_.end(); ++it) {
        if (it->status() == TransferStatus::Pending) {
            it->setStatus(TransferStatus::InProgress);
            it->setStartTime(QDateTime::currentDateTime());
            it->setSpeed(0.0);
            return *it;
        }
    }

    return std::nullopt;
}

void TransferQueue::remove(const TransferId& id) {
    QMutexLocker locker(&mutex_);
    items_.erase(
        std::remove_if(items_.begin(), items_.end(),
            [&id](const TransferItem& item) { return item.id() == id; }),
        items_.end()
    );
}

void TransferQueue::clear() {
    QMutexLocker locker(&mutex_);
    items_.clear();
}

std::optional<TransferItem> TransferQueue::find(const TransferId& id) const {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end()) {
        return *it;
    }

    return std::nullopt;
}

void TransferQueue::update(const TransferItem& item) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&item](const TransferItem& i) { return i.id() == item.id(); });

    if (it != items_.end()) {
        *it = item;
    }
}

void TransferQueue::updateProgress(const TransferId& id, FileSize transferred,
                                   FileSize total, double speed) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end()) {
        it->setTransferredBytes(transferred);
        if (total > 0 || it->totalBytes() == 0) {
            it->setTotalBytes(total);
        }
        if (speed >= 0.0) {
            it->setSpeed(speed);
        }
    }
}

void TransferQueue::updateStatus(const TransferId& id, TransferStatus status) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end()) {
        it->setStatus(status);
        if (status != TransferStatus::InProgress) {
            it->setSpeed(0.0);
        }
    }
}

void TransferQueue::setCompleted(const TransferId& id) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end()) {
        it->setStatus(TransferStatus::Completed);
        it->setSpeed(0.0);
        it->setErrorMessage({});
        it->setEndTime(QDateTime::currentDateTime());
        if (it->totalBytes() > 0 && it->transferredBytes() < it->totalBytes()) {
            it->setTransferredBytes(it->totalBytes());
        }
    }
}

void TransferQueue::setFailed(const TransferId& id, const QString& error) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end()) {
        it->setStatus(TransferStatus::Failed);
        it->setSpeed(0.0);
        it->setErrorMessage(error);
        it->setEndTime(QDateTime::currentDateTime());
    }
}

void TransferQueue::setPaused(const TransferId& id) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end()) {
        it->setStatus(TransferStatus::Paused);
        it->setSpeed(0.0);
    }
}

void TransferQueue::setCancelled(const TransferId& id) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end()) {
        it->setStatus(TransferStatus::Cancelled);
        it->setSpeed(0.0);
        it->setEndTime(QDateTime::currentDateTime());
    }
}

bool TransferQueue::markForRetry(const TransferId& id) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it == items_.end()) {
        return false;
    }
    if (it->status() != TransferStatus::Failed &&
        it->status() != TransferStatus::Cancelled) {
        return false;
    }

    it->setStatus(TransferStatus::Pending);
    it->setSpeed(0.0);
    it->setErrorMessage({});
    it->incrementRetryCount();
    return true;
}

std::vector<TransferItem> TransferQueue::allItems() const {
    QMutexLocker locker(&mutex_);
    return items_;
}

std::vector<TransferItem> TransferQueue::pendingItems() const {
    QMutexLocker locker(&mutex_);

    std::vector<TransferItem> result;
    std::copy_if(items_.begin(), items_.end(), std::back_inserter(result),
        [](const TransferItem& item) { return item.status() == TransferStatus::Pending; });

    return result;
}

std::vector<TransferId> TransferQueue::idsByConnection(const ConnectionId& connectionId) const {
    QMutexLocker locker(&mutex_);

    std::vector<TransferId> ids;
    for (const auto& item : items_) {
        if (item.connectionId() == connectionId) {
            ids.push_back(item.id());
        }
    }
    return ids;
}

void TransferQueue::removeCompleted() {
    QMutexLocker locker(&mutex_);
    items_.erase(
        std::remove_if(items_.begin(), items_.end(),
            [](const TransferItem& item) {
                return item.status() == TransferStatus::Completed;
            }),
        items_.end()
    );
}

void TransferQueue::removeFailed() {
    QMutexLocker locker(&mutex_);
    items_.erase(
        std::remove_if(items_.begin(), items_.end(),
            [](const TransferItem& item) {
                return item.status() == TransferStatus::Failed;
            }),
        items_.end()
    );
}

int TransferQueue::size() const {
    QMutexLocker locker(&mutex_);
    return static_cast<int>(items_.size());
}

int TransferQueue::pendingCount() const {
    QMutexLocker locker(&mutex_);
    return static_cast<int>(std::count_if(items_.begin(), items_.end(),
        [](const TransferItem& item) { return item.status() == TransferStatus::Pending; }));
}

bool TransferQueue::isEmpty() const {
    QMutexLocker locker(&mutex_);
    return items_.empty();
}

void TransferQueue::setPriority(const TransferId& id, int priority) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end()) {
        it->setPriority(priority);

        std::stable_sort(items_.begin(), items_.end(),
            [](const TransferItem& a, const TransferItem& b) {
                return a.priority() > b.priority();
            });
    }
}

void TransferQueue::moveToFront(const TransferId& id) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end() && it != items_.begin()) {
        TransferItem item = *it;
        items_.erase(it);
        items_.insert(items_.begin(), item);
    }
}

void TransferQueue::moveToBack(const TransferId& id) {
    QMutexLocker locker(&mutex_);

    auto it = std::find_if(items_.begin(), items_.end(),
        [&id](const TransferItem& item) { return item.id() == id; });

    if (it != items_.end() && it != items_.end() - 1) {
        TransferItem item = *it;
        items_.erase(it);
        items_.push_back(item);
    }
}

} // namespace cove
