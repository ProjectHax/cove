#pragma once

#include "core/Result.hpp"
#include <QString>
#include <QStringList>
#include <QDateTime>

namespace cove {

struct SshKeyInfo {
    QString path;
    QString type;
    QString fingerprint;
    QString comment;
    int bits = 0;
    bool encrypted = false;
    QDateTime modifiedTime;
};

class SshKeyAuth {
public:
    SshKeyAuth() = delete;

    static QStringList findDefaultKeys();
    static QStringList findAllKeys(const QString& directory = {});

    static Result<SshKeyInfo> getKeyInfo(const QString& keyPath);
    static Result<bool> validateKeyPair(const QString& publicKeyPath,
                                         const QString& privateKeyPath);

    static bool isEncrypted(const QString& privateKeyPath);
    static bool needsPassphrase(const QString& privateKeyPath);

    static Result<QString> getPublicKeyPath(const QString& privateKeyPath);
    static Result<QString> extractPublicKey(const QString& privateKeyPath,
                                             const QString& passphrase = {});

    static QString defaultKeyDirectory();
    static QStringList knownKeyTypes();
};

} // namespace cove
