#include "TransferWorker.hpp"
#include "BandwidthLimiter.hpp"
#include "protocol/ProtocolTypes.hpp"
#include <QDateTime>
#include <QDebug>

namespace cove {

TransferWorker::TransferWorker(const TransferItem& item, ProtocolHandlerPtr handler,
                               BandwidthLimiter* limiter, int bufferSize,
                               bool preserveTimestamp, bool preservePermissions,
                               QObject* parent)
    : QObject(parent)
    , item_(item)
    , handler_(std::move(handler))
    , limiter_(limiter)
    , bufferSize_(bufferSize > 0 ? bufferSize : DefaultBufferSize)
    , preserveTimestamp_(preserveTimestamp)
    , preservePermissions_(preservePermissions)
{
}

TransferWorker::~TransferWorker() {
    cancel();
    if (thread_ && thread_->isRunning()) {
        if (QThread::currentThread() != thread_.get()) {
            thread_->quit();
            if (!thread_->wait(5000)) {
                qWarning() << "TransferWorker thread did not quit within timeout for transfer"
                           << item_.id();
            }
        }
    }
}

bool TransferWorker::waitForFinished(int timeoutMs) {
    if (!thread_ || !thread_->isRunning()) {
        return true;
    }
    thread_->quit();
    return thread_->wait(timeoutMs);
}

void TransferWorker::start() {
    if (started_.exchange(true)) {
        return;
    }

    thread_ = std::make_unique<QThread>();
    moveToThread(thread_.get());

    connect(thread_.get(), &QThread::started, this, &TransferWorker::run);
    thread_->start();
}

void TransferWorker::cancel() {
    cancelled_.store(true);
}

void TransferWorker::run() {
    const TransferId id = item_.id();
    Q_EMIT started(id);

    item_.setStartTime(QDateTime::currentDateTime());
    item_.setStatus(TransferStatus::InProgress);

    bool success = false;
    bool cancelled = false;
    QString error;

    if (!handler_) {
        error = QStringLiteral("Protocol handler is not available");
        item_.setStatus(TransferStatus::Failed);
        item_.setErrorMessage(error);
    } else {
        Result<void> result = (item_.direction() == TransferDirection::Download)
            ? performDownload()
            : performUpload();

        if (result.isOk()) {
            success = true;
            item_.setStatus(TransferStatus::Completed);
            if (item_.totalBytes() > 0) {
                item_.setTransferredBytes(item_.totalBytes());
            }
            Q_EMIT progress(id, item_.transferredBytes(), item_.totalBytes(), 0.0);
        } else if (cancelled_.load()) {
            cancelled = true;
            item_.setStatus(TransferStatus::Cancelled);
        } else {
            error = result.error().message;
            item_.setStatus(TransferStatus::Failed);
            item_.setErrorMessage(error);
        }
    }

    item_.setEndTime(QDateTime::currentDateTime());
    Q_EMIT finished(id, success, cancelled, error);

    if (thread_) {
        thread_->quit();
    }
}

Result<void> TransferWorker::performDownload() {
    TransferOptions options;
    options.bufferSize = bufferSize_;
    options.preserveTimestamp = preserveTimestamp_;
    options.preservePermissions = preservePermissions_;
    if (handler_->supportsResume() && item_.transferredBytes() > 0) {
        options.resumeOffset = item_.transferredBytes();
    }

    auto progressCallback = [this](FileSize transferred, FileSize total) {
        onProgress(transferred, total);
    };

    return handler_->download(item_.remotePath(), item_.localPath(),
                              options, progressCallback, &cancelled_);
}

Result<void> TransferWorker::performUpload() {
    TransferOptions options;
    options.bufferSize = bufferSize_;
    options.preserveTimestamp = preserveTimestamp_;
    options.preservePermissions = preservePermissions_;

    // Single-PUT protocols (S3, WebDAV) only support download resume, not upload resume
    const Protocol proto = handler_->protocol();
    const bool supportsUploadResume = handler_->supportsResume() &&
        proto != Protocol::S3 &&
        proto != Protocol::WebDAV &&
        proto != Protocol::WebDAVS;
    if (supportsUploadResume && item_.transferredBytes() > 0) {
        options.resumeOffset = item_.transferredBytes();
    } else {
        item_.setTransferredBytes(0);
    }

    auto progressCallback = [this](FileSize transferred, FileSize total) {
        onProgress(transferred, total);
    };

    return handler_->upload(item_.localPath(), item_.remotePath(),
                            options, progressCallback, &cancelled_);
}

void TransferWorker::onProgress(FileSize transferred, FileSize total) {
    const FileSize delta = transferred - item_.transferredBytes();
    if (limiter_ && delta > 0 && !cancelled_.load()) {
        limiter_->throttle(delta, &cancelled_);
    }

    item_.setTransferredBytes(transferred);
    if (total > 0) {
        item_.setTotalBytes(total);
    }

    if (!speedTimer_.isValid()) {
        speedTimer_.start();
        emitTimer_.start();
        lastSpeedBytes_ = transferred;
        Q_EMIT progress(item_.id(), transferred, item_.totalBytes(), item_.speed());
        return;
    }

    const qint64 speedElapsed = speedTimer_.elapsed();
    if (speedElapsed >= 500) {
        const FileSize bytesThisPeriod = transferred - lastSpeedBytes_;
        if (bytesThisPeriod >= 0) {
            const double seconds = static_cast<double>(speedElapsed) / 1000.0;
            item_.setSpeed(static_cast<double>(bytesThisPeriod) / seconds);
        }
        speedTimer_.restart();
        lastSpeedBytes_ = transferred;
    }

    const bool isFinal = (total > 0 && transferred >= total);
    if (isFinal || emitTimer_.elapsed() >= 80) {
        emitTimer_.restart();
        Q_EMIT progress(item_.id(), transferred, item_.totalBytes(), item_.speed());
    }
}

} // namespace cove
