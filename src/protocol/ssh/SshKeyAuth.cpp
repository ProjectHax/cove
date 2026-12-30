#include "SshKeyAuth.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QtEndian>

namespace cove {

namespace {

constexpr qint64 kMaxKeyFileBytes = 256 * 1024;

struct OpenSshHeaderInfo {
    bool valid = false;
    bool encrypted = false;
    QString keyType;
};

// Parses binary openssh-key-v1 header:
//   "openssh-key-v1\0" + string ciphername + string kdfname + string kdfoptions
//   + uint32 numkeys + string pubkey_blob (whose first string is key type).
OpenSshHeaderInfo parseOpenSshKey(const QByteArray& pemContent) {
    OpenSshHeaderInfo out;
    const QByteArray beginMarker("-----BEGIN OPENSSH PRIVATE KEY-----");
    const QByteArray endMarker("-----END OPENSSH PRIVATE KEY-----");
    const qsizetype start = pemContent.indexOf(beginMarker);
    if (start < 0)
        return out;
    const qsizetype bodyStart = start + beginMarker.size();
    const qsizetype end = pemContent.indexOf(endMarker, bodyStart);
    if (end < 0)
        return out;

    QByteArray b64 = pemContent.mid(bodyStart, end - bodyStart);
    b64.replace('\r', "");
    b64.replace('\n', "");
    b64.replace(' ', "");
    const QByteArray raw = QByteArray::fromBase64(b64);

    static const QByteArray kMagic("openssh-key-v1\0", 15);
    if (!raw.startsWith(kMagic))
        return out;

    qsizetype pos = kMagic.size();
    auto readString = [&](QByteArray& str) -> bool {
        if (pos + 4 > raw.size())
            return false;
        const quint32 len = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(raw.constData() + pos));
        pos += 4;
        if (len > static_cast<quint32>(raw.size() - pos))
            return false;
        str = raw.mid(pos, static_cast<qsizetype>(len));
        pos += static_cast<qsizetype>(len);
        return true;
    };

    QByteArray cipher, kdf, kdfOpts;
    if (!readString(cipher) || !readString(kdf) || !readString(kdfOpts))
        return out;

    out.valid = true;
    out.encrypted = (cipher != "none" && !cipher.isEmpty()) || (kdf != "none" && !kdf.isEmpty());

    if (pos + 4 <= raw.size()) {
        const quint32 numKeys = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(raw.constData() + pos));
        pos += 4;
        QByteArray pubBlob;
        if (numKeys >= 1 && readString(pubBlob) && pubBlob.size() >= 4) {
            const quint32 typeLen = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(pubBlob.constData()));
            if (4 + static_cast<qsizetype>(typeLen) <= pubBlob.size()) {
                const QByteArray kt = pubBlob.mid(4, static_cast<qsizetype>(typeLen));
                if (kt.contains("ed25519"))
                    out.keyType = QStringLiteral("ED25519");
                else if (kt.contains("ecdsa"))
                    out.keyType = QStringLiteral("ECDSA");
                else if (kt.contains("rsa"))
                    out.keyType = QStringLiteral("RSA");
                else if (kt.contains("dss"))
                    out.keyType = QStringLiteral("DSA");
                else
                    out.keyType = QString::fromLatin1(kt);
            }
        }
    }

    return out;
}

} // namespace

QStringList SshKeyAuth::findDefaultKeys() {
    QStringList keys;
    const QString sshDir = defaultKeyDirectory();

    const QStringList defaultNames = {
        QStringLiteral("id_ed25519"),
        QStringLiteral("id_ecdsa"),
        QStringLiteral("id_rsa"),
        QStringLiteral("id_dsa")
    };

    for (const QString& name : defaultNames) {
        const QString path = sshDir + QLatin1Char('/') + name;
        if (QFile::exists(path))
            keys.append(path);
    }

    return keys;
}

QStringList SshKeyAuth::findAllKeys(const QString& directory) {
    QStringList keys;
    const QString searchDir = directory.isEmpty() ? defaultKeyDirectory() : directory;

    QDir dir(searchDir);
    if (!dir.exists())
        return keys;

    const QStringList entries = dir.entryList(QDir::Files | QDir::Readable);
    for (const QString& entry : entries) {
        if (entry.endsWith(QLatin1String(".pub")))
            continue;

        const QString path = dir.filePath(entry);
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray header = file.read(128);
            if (header.contains("PRIVATE KEY"))
                keys.append(path);
        }
    }

    return keys;
}

Result<SshKeyInfo> SshKeyAuth::getKeyInfo(const QString& keyPath) {
    QFile file(keyPath);
    if (!file.open(QIODevice::ReadOnly))
        return Error(QStringLiteral("Failed to open key file"));

    const QByteArray content = file.read(kMaxKeyFileBytes);
    file.close();

    SshKeyInfo info;
    info.path = keyPath;
    info.modifiedTime = QFileInfo(keyPath).lastModified();

    const OpenSshHeaderInfo openSsh = parseOpenSshKey(content);
    if (openSsh.valid) {
        info.type = openSsh.keyType.isEmpty() ? QStringLiteral("OpenSSH") : openSsh.keyType;
        info.encrypted = openSsh.encrypted;
    } else {
        static const QRegularExpression typeRe(QStringLiteral(R"(-----BEGIN ([A-Z0-9 ]+) PRIVATE KEY-----)"));
        const QRegularExpressionMatch match = typeRe.match(QString::fromUtf8(content));
        if (match.hasMatch()) {
            const QString typeStr = match.captured(1).trimmed();
            if (typeStr == QLatin1String("RSA"))
                info.type = QStringLiteral("RSA");
            else if (typeStr == QLatin1String("DSA"))
                info.type = QStringLiteral("DSA");
            else if (typeStr == QLatin1String("EC"))
                info.type = QStringLiteral("ECDSA");
            else if (typeStr == QLatin1String("ENCRYPTED"))
                info.type = QStringLiteral("PKCS#8");
            else
                info.type = typeStr;
        }
        info.encrypted = content.contains("BEGIN ENCRYPTED PRIVATE KEY") ||
                         content.contains("Proc-Type: 4,ENCRYPTED");
    }

    const QString pubKeyPath = keyPath + QStringLiteral(".pub");
    if (QFile::exists(pubKeyPath)) {
        QFile pubFile(pubKeyPath);
        if (pubFile.open(QIODevice::ReadOnly)) {
            const QString pubContent = QString::fromUtf8(pubFile.read(kMaxKeyFileBytes)).trimmed();
            static const QRegularExpression wsRe(QStringLiteral("\\s+"));
            const QStringList parts = pubContent.split(wsRe, Qt::SkipEmptyParts);
            if (parts.size() >= 2) {
                const QByteArray keyData = QByteArray::fromBase64(parts[1].toLatin1());
                const QByteArray digest = QCryptographicHash::hash(keyData, QCryptographicHash::Sha256);
                info.fingerprint = QStringLiteral("SHA256:") +
                    QString::fromLatin1(digest.toBase64(QByteArray::Base64Encoding | QByteArray::OmitTrailingEquals));
                if (parts.size() >= 3)
                    info.comment = parts.mid(2).join(QLatin1Char(' '));
            }
        }
    }

    return info;
}

Result<bool> SshKeyAuth::validateKeyPair(const QString& publicKeyPath,
                                         const QString& privateKeyPath) {
    if (!QFile::exists(publicKeyPath))
        return Error(QStringLiteral("Public key file not found"));
    if (!QFile::exists(privateKeyPath))
        return Error(QStringLiteral("Private key file not found"));

    QFile privFile(privateKeyPath);
    if (!privFile.open(QIODevice::ReadOnly))
        return Error(QStringLiteral("Failed to open private key"));
    const QByteArray privContent = privFile.read(kMaxKeyFileBytes);
    if (!privContent.contains("PRIVATE KEY"))
        return Error(QStringLiteral("Invalid private key format"));

    QFile pubFile(publicKeyPath);
    if (!pubFile.open(QIODevice::ReadOnly))
        return Error(QStringLiteral("Failed to open public key"));
    const QString pubContent = QString::fromUtf8(pubFile.read(kMaxKeyFileBytes)).trimmed();
    static const QRegularExpression wsRe(QStringLiteral("\\s+"));
    const QStringList parts = pubContent.split(wsRe, Qt::SkipEmptyParts);
    if (parts.size() < 2 || QByteArray::fromBase64(parts[1].toLatin1()).isEmpty())
        return Error(QStringLiteral("Invalid public key format"));

    return true;
}

bool SshKeyAuth::isEncrypted(const QString& privateKeyPath) {
    QFile file(privateKeyPath);
    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QByteArray content = file.read(kMaxKeyFileBytes);
    const OpenSshHeaderInfo openSsh = parseOpenSshKey(content);
    if (openSsh.valid)
        return openSsh.encrypted;

    return content.contains("BEGIN ENCRYPTED PRIVATE KEY") ||
           content.contains("Proc-Type: 4,ENCRYPTED");
}

bool SshKeyAuth::needsPassphrase(const QString& privateKeyPath) {
    return isEncrypted(privateKeyPath);
}

Result<QString> SshKeyAuth::getPublicKeyPath(const QString& privateKeyPath) {
    const QString pubPath = privateKeyPath + QStringLiteral(".pub");
    if (QFile::exists(pubPath))
        return pubPath;
    return Error(QStringLiteral("Public key not found"));
}

Result<QString> SshKeyAuth::extractPublicKey(const QString&, const QString&) {
    return Error(QStringLiteral("Public key extraction requires ssh-keygen"));
}

QString SshKeyAuth::defaultKeyDirectory() {
    return QDir::homePath() + QStringLiteral("/.ssh");
}

QStringList SshKeyAuth::knownKeyTypes() {
    return {
        QStringLiteral("ED25519"),
        QStringLiteral("ECDSA"),
        QStringLiteral("RSA"),
        QStringLiteral("DSA")
    };
}

} // namespace cove
