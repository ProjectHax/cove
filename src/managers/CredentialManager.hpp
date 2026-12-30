#pragma once

#include "core/Result.hpp"
#include "core/Types.hpp"
#include <QObject>
#include <QString>
#include <memory>

namespace cove {

class CredentialManager : public QObject {
    Q_OBJECT

public:
    static CredentialManager& instance();

    CredentialManager(const CredentialManager&) = delete;
    CredentialManager& operator=(const CredentialManager&) = delete;

    Result<QString> getPassword(const QString& service, const QString& key);
    Result<void> setPassword(const QString& service, const QString& key, const QString& password);
    Result<void> deletePassword(const QString& service, const QString& key);

    Result<QString> getCredential(const BookmarkId& bookmarkId);
    Result<void> setCredential(const BookmarkId& bookmarkId, const QString& password);
    Result<void> deleteCredential(const BookmarkId& bookmarkId);

    Result<QString> getS3Secret(const BookmarkId& bookmarkId);
    Result<void> setS3Secret(const BookmarkId& bookmarkId, const QString& secretKey);
    Result<void> deleteS3Secret(const BookmarkId& bookmarkId);

    [[nodiscard]] bool isAvailable() const;

Q_SIGNALS:
    void credentialStored(const QString& service, const QString& key);
    void credentialDeleted(const QString& service, const QString& key);
    void error(const QString& message);

private:
    CredentialManager(QObject* parent = nullptr);
    ~CredentialManager() override;

    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cove
