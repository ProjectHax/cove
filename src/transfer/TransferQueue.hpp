#pragma once

#include "core/Types.hpp"
#include "core/models/TransferItem.hpp"
#include <QMutex>
#include <optional>
#include <vector>

namespace cove {

class TransferQueue {
public:
    TransferQueue() = default;
    ~TransferQueue() = default;

    bool enqueue(const TransferItem& item);
    std::optional<TransferItem> dequeue();
    void remove(const TransferId& id);
    void clear();

    [[nodiscard]] std::optional<TransferItem> find(const TransferId& id) const;
    void update(const TransferItem& item);
    void updateProgress(const TransferId& id, FileSize transferred, FileSize total, double speed = -1.0);
    void updateStatus(const TransferId& id, TransferStatus status);

    void setCompleted(const TransferId& id);
    void setFailed(const TransferId& id, const QString& error);
    void setPaused(const TransferId& id);
    void setCancelled(const TransferId& id);
    bool markForRetry(const TransferId& id);

    [[nodiscard]] std::vector<TransferItem> allItems() const;
    [[nodiscard]] std::vector<TransferItem> pendingItems() const;
    [[nodiscard]] std::vector<TransferId> idsByConnection(const ConnectionId& connectionId) const;

    void removeCompleted();
    void removeFailed();

    [[nodiscard]] int size() const;
    [[nodiscard]] int pendingCount() const;
    [[nodiscard]] bool isEmpty() const;

    void setPriority(const TransferId& id, int priority);
    void moveToFront(const TransferId& id);
    void moveToBack(const TransferId& id);

private:
    mutable QMutex mutex_;
    std::vector<TransferItem> items_;
};

} // namespace cove
