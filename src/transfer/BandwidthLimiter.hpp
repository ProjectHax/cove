#pragma once

#include "core/Types.hpp"
#include <QElapsedTimer>
#include <QMutex>
#include <QWaitCondition>
#include <atomic>

namespace cove {

class BandwidthLimiter {
public:
    BandwidthLimiter();
    ~BandwidthLimiter() = default;

    void setLimit(FileSize bytesPerSecond);
    [[nodiscard]] FileSize limit() const;

    void setEnabled(bool enabled);
    [[nodiscard]] bool isEnabled() const;

    void throttle(FileSize bytes, const std::atomic<bool>* cancel = nullptr);
    void reset();

    [[nodiscard]] double currentSpeed() const;
    [[nodiscard]] FileSize bytesThisPeriod() const;

private:
    void refillLocked();
    void updateStatsLocked(FileSize addedBytes);

    std::atomic<FileSize> limit_{0};
    std::atomic<bool> enabled_{false};

    mutable QMutex mutex_;
    QWaitCondition cond_;
    QElapsedTimer tokenTimer_;
    QElapsedTimer statsTimer_;
    double tokens_{0.0};
    FileSize bytesThisPeriod_{0};
    double lastSpeed_{0.0};

    static constexpr qint64 StatsWindowMs = 1000;
};

} // namespace cove
