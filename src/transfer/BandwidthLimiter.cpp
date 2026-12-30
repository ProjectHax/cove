#include "BandwidthLimiter.hpp"
#include <QMutexLocker>
#include <algorithm>
#include <cmath>

namespace cove {

BandwidthLimiter::BandwidthLimiter() {
    tokenTimer_.start();
    statsTimer_.start();
}

void BandwidthLimiter::setLimit(FileSize bytesPerSecond) {
    const FileSize clamped = bytesPerSecond > 0 ? bytesPerSecond : 0;
    QMutexLocker locker(&mutex_);
    limit_.store(clamped);
    enabled_.store(clamped > 0);
    if (clamped > 0) {
        const double maxBurst = std::max(1.0, static_cast<double>(clamped) * 0.1);
        tokens_ = std::min(tokens_, maxBurst);
    } else {
        tokens_ = 0.0;
    }
    tokenTimer_.restart();
    cond_.wakeAll();
}

FileSize BandwidthLimiter::limit() const {
    return limit_.load();
}

void BandwidthLimiter::setEnabled(bool enabled) {
    QMutexLocker locker(&mutex_);
    enabled_.store(enabled);
    if (enabled) {
        tokenTimer_.restart();
    } else {
        cond_.wakeAll();
    }
}

bool BandwidthLimiter::isEnabled() const {
    return enabled_.load();
}

void BandwidthLimiter::throttle(FileSize bytes, const std::atomic<bool>* cancel) {
    if (bytes <= 0) {
        return;
    }
    if (!enabled_.load() || limit_.load() <= 0) {
        return;
    }

    QMutexLocker locker(&mutex_);

    refillLocked();
    updateStatsLocked(bytes);
    tokens_ -= static_cast<double>(bytes);

    while (tokens_ < 0.0 && enabled_.load()) {
        const FileSize currentLimit = limit_.load();
        if (currentLimit <= 0) {
            break;
        }
        if (cancel && cancel->load()) {
            break;
        }

        const double neededSeconds = (-tokens_) / static_cast<double>(currentLimit);
        const double neededMs = std::ceil(neededSeconds * 1000.0);
        const unsigned long sleepMs = static_cast<unsigned long>(
            std::clamp(neededMs, 1.0, 50.0));

        cond_.wait(&mutex_, sleepMs);
        refillLocked();
    }
}

void BandwidthLimiter::reset() {
    QMutexLocker locker(&mutex_);
    tokens_ = 0.0;
    bytesThisPeriod_ = 0;
    lastSpeed_ = 0.0;
    tokenTimer_.restart();
    statsTimer_.restart();
    cond_.wakeAll();
}

void BandwidthLimiter::refillLocked() {
    const FileSize currentLimit = limit_.load();
    const qint64 elapsedNs = tokenTimer_.nsecsElapsed();
    tokenTimer_.restart();

    if (currentLimit <= 0 || elapsedNs <= 0) {
        return;
    }

    const double elapsedSec = static_cast<double>(elapsedNs) / 1e9;
    const double maxBurst = std::max(1.0, static_cast<double>(currentLimit) * 0.1);
    tokens_ = std::min(maxBurst, tokens_ + static_cast<double>(currentLimit) * elapsedSec);
}

void BandwidthLimiter::updateStatsLocked(FileSize addedBytes) {
    const qint64 elapsed = statsTimer_.elapsed();
    if (elapsed >= StatsWindowMs) {
        lastSpeed_ = static_cast<double>(bytesThisPeriod_) / (static_cast<double>(elapsed) / 1000.0);
        bytesThisPeriod_ = 0;
        statsTimer_.restart();
    }
    bytesThisPeriod_ += addedBytes;
}

double BandwidthLimiter::currentSpeed() const {
    QMutexLocker locker(&mutex_);
    const qint64 elapsed = statsTimer_.elapsed();
    if (elapsed <= 0) {
        return lastSpeed_;
    }
    if (bytesThisPeriod_ > 0) {
        return static_cast<double>(bytesThisPeriod_) / (static_cast<double>(elapsed) / 1000.0);
    }
    return elapsed > StatsWindowMs * 2 ? 0.0 : lastSpeed_;
}

FileSize BandwidthLimiter::bytesThisPeriod() const {
    QMutexLocker locker(&mutex_);
    return bytesThisPeriod_;
}

} // namespace cove
