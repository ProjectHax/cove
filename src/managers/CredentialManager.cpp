#include "CredentialManager.hpp"
#include <QEventLoop>
#include <QTimer>
#include <qt6keychain/keychain.h>

namespace cove {

namespace {

constexpr int kKeychainTimeoutMs = 10000;

QString defaultServiceName() {
    return QStringLiteral("cove");
}

QString s3SecretKeyName(const BookmarkId& bookmarkId) {
    return bookmarkId.toString() + QStringLiteral(":s3secret");
}

bool waitForJob(QKeychain::Job& job) {
    bool finished = false;
    QEventLoop loop;
    QObject::connect(&job, &QKeychain::Job::finished, &loop, [&finished, &loop]() {
        finished = true;
        loop.quit();
    });

    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);

    job.start();
    if (!finished) {
        timer.start(kKeychainTimeoutMs);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    }

    job.disconnect(&loop);
    return finished;
}

} // namespace

class CredentialManager::Impl {
public:
    bool available = true;
};

CredentialManager& CredentialManager::instance() {
    static CredentialManager instance;
    return instance;
}

CredentialManager::CredentialManager(QObject* parent)
    : QObject(parent)
    , impl_(std::make_unique<Impl>())
{
}

CredentialManager::~CredentialManager() = default;

bool CredentialManager::isAvailable() const {
    return impl_->available;
}

Result<QString> CredentialManager::getPassword(const QString& service, const QString& key) {
    QKeychain::ReadPasswordJob job(service);
    job.setAutoDelete(false);
    job.setKey(key);

    if (!waitForJob(job)) {
        const QString msg = QStringLiteral("Keychain read timed out");
        Q_EMIT error(msg);
        return Error(msg);
    }

    if (job.error() != QKeychain::NoError) {
        if (job.error() == QKeychain::NoBackendAvailable) {
            impl_->available = false;
        }
        if (job.error() == QKeychain::EntryNotFound) {
            return Error(QStringLiteral("Password not found"), static_cast<int>(job.error()));
        }
        Q_EMIT error(job.errorString());
        return Error(job.errorString(), static_cast<int>(job.error()));
    }

    impl_->available = true;
    return job.textData();
}

Result<void> CredentialManager::setPassword(const QString& service, const QString& key,
                                             const QString& password) {
    QKeychain::WritePasswordJob job(service);
    job.setAutoDelete(false);
    job.setKey(key);
    job.setTextData(password);

    if (!waitForJob(job)) {
        const QString msg = QStringLiteral("Keychain write timed out");
        Q_EMIT error(msg);
        return Error(msg);
    }

    if (job.error() != QKeychain::NoError) {
        if (job.error() == QKeychain::NoBackendAvailable) {
            impl_->available = false;
        }
        Q_EMIT error(job.errorString());
        return Error(job.errorString(), static_cast<int>(job.error()));
    }

    impl_->available = true;
    Q_EMIT credentialStored(service, key);
    return Ok();
}

Result<void> CredentialManager::deletePassword(const QString& service, const QString& key) {
    QKeychain::DeletePasswordJob job(service);
    job.setAutoDelete(false);
    job.setKey(key);

    if (!waitForJob(job)) {
        const QString msg = QStringLiteral("Keychain delete timed out");
        Q_EMIT error(msg);
        return Error(msg);
    }

    if (job.error() != QKeychain::NoError && job.error() != QKeychain::EntryNotFound) {
        if (job.error() == QKeychain::NoBackendAvailable) {
            impl_->available = false;
        }
        Q_EMIT error(job.errorString());
        return Error(job.errorString(), static_cast<int>(job.error()));
    }

    Q_EMIT credentialDeleted(service, key);
    return Ok();
}

Result<QString> CredentialManager::getCredential(const BookmarkId& bookmarkId) {
    return getPassword(defaultServiceName(), bookmarkId.toString());
}

Result<void> CredentialManager::setCredential(const BookmarkId& bookmarkId,
                                               const QString& password) {
    return setPassword(defaultServiceName(), bookmarkId.toString(), password);
}

Result<void> CredentialManager::deleteCredential(const BookmarkId& bookmarkId) {
    return deletePassword(defaultServiceName(), bookmarkId.toString());
}

Result<QString> CredentialManager::getS3Secret(const BookmarkId& bookmarkId) {
    return getPassword(defaultServiceName(), s3SecretKeyName(bookmarkId));
}

Result<void> CredentialManager::setS3Secret(const BookmarkId& bookmarkId,
                                             const QString& secretKey) {
    return setPassword(defaultServiceName(), s3SecretKeyName(bookmarkId), secretKey);
}

Result<void> CredentialManager::deleteS3Secret(const BookmarkId& bookmarkId) {
    return deletePassword(defaultServiceName(), s3SecretKeyName(bookmarkId));
}

} // namespace cove
