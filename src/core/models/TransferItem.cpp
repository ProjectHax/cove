#include "TransferItem.hpp"
#include <QFileInfo>
#include <QLocale>
#include <algorithm>
#include <cmath>
#include <limits>

namespace cove {

TransferItem::TransferItem()
    : id_(QUuid::createUuid())
{
}

TransferItem::TransferItem(const QString& localPath, const QString& remotePath,
                           TransferDirection direction, ConnectionId connectionId)
    : id_(QUuid::createUuid())
    , localPath_(localPath)
    , remotePath_(remotePath)
    , direction_(direction)
    , connectionId_(connectionId)
{
}

double TransferItem::progress() const {
    if (totalBytes_ <= 0) {
        return status_ == TransferStatus::Completed ? 100.0 : 0.0;
    }
    const double pct = static_cast<double>(transferredBytes_) / static_cast<double>(totalBytes_) * 100.0;
    return std::clamp(pct, 0.0, 100.0);
}

int TransferItem::remainingSeconds() const {
    if (speed_ <= 0.0 || transferredBytes_ >= totalBytes_) {
        return 0;
    }
    const FileSize remaining = totalBytes_ - transferredBytes_;
    const double secs = static_cast<double>(remaining) / speed_;
    if (!std::isfinite(secs) || secs <= 0.0) {
        return 0;
    }
    const double maxInt = static_cast<double>(std::numeric_limits<int>::max());
    return static_cast<int>(std::min(secs, maxInt));
}

QString TransferItem::etaString() const {
    int seconds = remainingSeconds();
    if (seconds <= 0) {
        return {};
    }

    int hours = seconds / 3600;
    int mins = (seconds % 3600) / 60;
    int secs = seconds % 60;

    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(mins, 2, 10, QChar('0'))
            .arg(secs, 2, 10, QChar('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(mins, 2, 10, QChar('0'))
        .arg(secs, 2, 10, QChar('0'));
}

QString TransferItem::speedString() const {
    constexpr double KB = 1024.0;
    constexpr double MB = KB * 1024.0;
    constexpr double GB = MB * 1024.0;

    QLocale locale;

    if (speed_ >= GB) {
        return locale.toString(speed_ / GB, 'f', 2) + " GB/s";
    }
    if (speed_ >= MB) {
        return locale.toString(speed_ / MB, 'f', 2) + " MB/s";
    }
    if (speed_ >= KB) {
        return locale.toString(speed_ / KB, 'f', 2) + " KB/s";
    }
    return locale.toString(speed_, 'f', 0) + " B/s";
}

QString TransferItem::fileName() const {
    if (direction_ == TransferDirection::Download) {
        QString cleaned = remotePath_;
        while (cleaned.size() > 1 && cleaned.endsWith(QLatin1Char('/'))) {
            cleaned.chop(1);
        }
        const qsizetype lastSlash = cleaned.lastIndexOf(QLatin1Char('/'));
        return lastSlash >= 0 ? cleaned.mid(lastSlash + 1) : cleaned;
    } else {
        QFileInfo info(localPath_);
        return info.fileName();
    }
}

QString TransferItem::statusString() const {
    switch (status_) {
        case TransferStatus::Pending: return QStringLiteral("Pending");
        case TransferStatus::InProgress: return QStringLiteral("In Progress");
        case TransferStatus::Paused: return QStringLiteral("Paused");
        case TransferStatus::Completed: return QStringLiteral("Completed");
        case TransferStatus::Failed: return QStringLiteral("Failed");
        case TransferStatus::Cancelled: return QStringLiteral("Cancelled");
    }
    return QStringLiteral("Unknown");
}

QString TransferItem::directionString() const {
    return direction_ == TransferDirection::Download
        ? QStringLiteral("Download")
        : QStringLiteral("Upload");
}

bool TransferItem::operator==(const TransferItem& other) const {
    return id_ == other.id_;
}

namespace {
    QString formatBytes(FileSize bytes) {
        constexpr FileSize KB = 1024;
        constexpr FileSize MB = KB * 1024;
        constexpr FileSize GB = MB * 1024;
        constexpr FileSize TB = GB * 1024;

        QLocale locale;

        if (bytes >= TB) {
            return locale.toString(static_cast<double>(bytes) / TB, 'f', 2) + " TB";
        }
        if (bytes >= GB) {
            return locale.toString(static_cast<double>(bytes) / GB, 'f', 2) + " GB";
        }
        if (bytes >= MB) {
            return locale.toString(static_cast<double>(bytes) / MB, 'f', 2) + " MB";
        }
        if (bytes >= KB) {
            return locale.toString(static_cast<double>(bytes) / KB, 'f', 2) + " KB";
        }
        return locale.toString(bytes) + " B";
    }
}

QString TransferItem::sizeString() const {
    return formatBytes(totalBytes_);
}

QString TransferItem::transferredString() const {
    return formatBytes(transferredBytes_);
}

} // namespace cove
