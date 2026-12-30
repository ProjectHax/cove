#pragma once

#include "core/Types.hpp"
#include <QString>
#include <QUuid>
#include <QDateTime>
#include <QMetaType>
#include <atomic>

namespace cove {

class TransferItem {
public:
    TransferItem();
    TransferItem(const QString& localPath, const QString& remotePath,
                 TransferDirection direction, ConnectionId connectionId);

    [[nodiscard]] TransferId id() const { return id_; }
    void setId(const TransferId& id) { id_ = id; }

    [[nodiscard]] const QString& localPath() const { return localPath_; }
    void setLocalPath(const QString& path) { localPath_ = path; }

    [[nodiscard]] const QString& remotePath() const { return remotePath_; }
    void setRemotePath(const QString& path) { remotePath_ = path; }

    [[nodiscard]] TransferDirection direction() const { return direction_; }
    void setDirection(TransferDirection dir) { direction_ = dir; }

    [[nodiscard]] TransferStatus status() const { return status_; }
    void setStatus(TransferStatus status) { status_ = status; }

    [[nodiscard]] ConnectionId connectionId() const { return connectionId_; }
    void setConnectionId(const ConnectionId& id) { connectionId_ = id; }

    [[nodiscard]] FileSize totalBytes() const { return totalBytes_; }
    void setTotalBytes(FileSize bytes) { totalBytes_ = bytes; }

    [[nodiscard]] FileSize transferredBytes() const { return transferredBytes_; }
    void setTransferredBytes(FileSize bytes) { transferredBytes_ = bytes; }

    [[nodiscard]] double progress() const;
    [[nodiscard]] double speed() const { return speed_; }
    void setSpeed(double bytesPerSecond) { speed_ = bytesPerSecond; }

    [[nodiscard]] int remainingSeconds() const;
    [[nodiscard]] QString etaString() const;
    [[nodiscard]] QString speedString() const;

    [[nodiscard]] const QDateTime& startTime() const { return startTime_; }
    void setStartTime(const QDateTime& time) { startTime_ = time; }

    [[nodiscard]] const QDateTime& endTime() const { return endTime_; }
    void setEndTime(const QDateTime& time) { endTime_ = time; }

    [[nodiscard]] const QString& errorMessage() const { return errorMessage_; }
    void setErrorMessage(const QString& msg) { errorMessage_ = msg; }

    [[nodiscard]] int retryCount() const { return retryCount_; }
    void setRetryCount(int count) { retryCount_ = count; }
    void incrementRetryCount() { ++retryCount_; }

    [[nodiscard]] int priority() const { return priority_; }
    void setPriority(int prio) { priority_ = prio; }

    [[nodiscard]] bool isResumable() const { return resumable_; }
    void setResumable(bool resumable) { resumable_ = resumable; }

    [[nodiscard]] QString fileName() const;
    [[nodiscard]] QString statusString() const;
    [[nodiscard]] QString directionString() const;
    [[nodiscard]] QString sizeString() const;
    [[nodiscard]] QString transferredString() const;

    [[nodiscard]] bool isActive() const {
        return status_ == TransferStatus::InProgress;
    }

    [[nodiscard]] bool isPending() const {
        return status_ == TransferStatus::Pending;
    }

    [[nodiscard]] bool isCompleted() const {
        return status_ == TransferStatus::Completed;
    }

    [[nodiscard]] bool isFailed() const {
        return status_ == TransferStatus::Failed;
    }

    bool operator==(const TransferItem& other) const;

private:
    TransferId id_;
    QString localPath_;
    QString remotePath_;
    TransferDirection direction_ = TransferDirection::Download;
    TransferStatus status_ = TransferStatus::Pending;
    ConnectionId connectionId_;
    FileSize totalBytes_ = 0;
    FileSize transferredBytes_ = 0;
    double speed_ = 0.0;
    QDateTime startTime_;
    QDateTime endTime_;
    QString errorMessage_;
    int retryCount_ = 0;
    int priority_ = 0;
    bool resumable_ = true;
};

} // namespace cove

Q_DECLARE_METATYPE(cove::TransferItem)
