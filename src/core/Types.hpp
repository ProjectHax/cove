#pragma once

#include <QString>
#include <QDateTime>
#include <QUuid>
#include <cstdint>

namespace cove {

using FileSize = std::int64_t;
using TransferId = QUuid;
using ConnectionId = QUuid;
using BookmarkId = QUuid;

enum class Protocol {
    FTP,
    FTPS,
    SFTP,
    SCP,
    S3,
    WebDAV,
    WebDAVS
};

enum class FileType {
    File,
    Directory,
    Symlink,
    Unknown
};

enum class TransferDirection {
    Download,
    Upload
};

enum class TransferStatus {
    Pending,
    InProgress,
    Paused,
    Completed,
    Failed,
    Cancelled
};

enum class ConnectionState {
    Disconnected,
    Connecting,
    Connected,
    Disconnecting,
    Error
};

enum class AuthMethod {
    Password,
    PublicKey,
    KeyboardInteractive,
    Agent
};

enum class TitleBarMode {
    Auto = 0,
    Integrated = 1,
    System = 2
};

struct Permissions {
    bool ownerRead = false;
    bool ownerWrite = false;
    bool ownerExecute = false;
    bool groupRead = false;
    bool groupWrite = false;
    bool groupExecute = false;
    bool otherRead = false;
    bool otherWrite = false;
    bool otherExecute = false;

    [[nodiscard]] QString toString() const {
        QString result;
        result += ownerRead ? 'r' : '-';
        result += ownerWrite ? 'w' : '-';
        result += ownerExecute ? 'x' : '-';
        result += groupRead ? 'r' : '-';
        result += groupWrite ? 'w' : '-';
        result += groupExecute ? 'x' : '-';
        result += otherRead ? 'r' : '-';
        result += otherWrite ? 'w' : '-';
        result += otherExecute ? 'x' : '-';
        return result;
    }

    [[nodiscard]] int toOctal() const {
        int mode = 0;
        if (ownerRead) mode |= 0400;
        if (ownerWrite) mode |= 0200;
        if (ownerExecute) mode |= 0100;
        if (groupRead) mode |= 040;
        if (groupWrite) mode |= 020;
        if (groupExecute) mode |= 010;
        if (otherRead) mode |= 04;
        if (otherWrite) mode |= 02;
        if (otherExecute) mode |= 01;
        return mode;
    }

    bool operator==(const Permissions& other) const {
        return ownerRead == other.ownerRead && ownerWrite == other.ownerWrite &&
               ownerExecute == other.ownerExecute && groupRead == other.groupRead &&
               groupWrite == other.groupWrite && groupExecute == other.groupExecute &&
               otherRead == other.otherRead && otherWrite == other.otherWrite &&
               otherExecute == other.otherExecute;
    }
    bool operator!=(const Permissions& other) const { return !(*this == other); }

    static Permissions fromOctal(int mode) {
        Permissions p;
        p.ownerRead = (mode & 0400) != 0;
        p.ownerWrite = (mode & 0200) != 0;
        p.ownerExecute = (mode & 0100) != 0;
        p.groupRead = (mode & 040) != 0;
        p.groupWrite = (mode & 020) != 0;
        p.groupExecute = (mode & 010) != 0;
        p.otherRead = (mode & 04) != 0;
        p.otherWrite = (mode & 02) != 0;
        p.otherExecute = (mode & 01) != 0;
        return p;
    }
};

inline QString protocolToString(Protocol protocol) {
    switch (protocol) {
        case Protocol::FTP: return QStringLiteral("ftp");
        case Protocol::FTPS: return QStringLiteral("ftps");
        case Protocol::SFTP: return QStringLiteral("sftp");
        case Protocol::SCP: return QStringLiteral("scp");
        case Protocol::S3: return QStringLiteral("s3");
        case Protocol::WebDAV: return QStringLiteral("webdav");
        case Protocol::WebDAVS: return QStringLiteral("webdavs");
    }
    return QStringLiteral("unknown");
}

inline Protocol protocolFromString(const QString& str) {
    const QString lower = str.trimmed().toLower();
    if (lower == QLatin1String("ftp")) return Protocol::FTP;
    if (lower == QLatin1String("ftps")) return Protocol::FTPS;
    if (lower == QLatin1String("sftp")) return Protocol::SFTP;
    if (lower == QLatin1String("scp")) return Protocol::SCP;
    if (lower == QLatin1String("s3")) return Protocol::S3;
    if (lower == QLatin1String("webdav")) return Protocol::WebDAV;
    if (lower == QLatin1String("webdavs")) return Protocol::WebDAVS;
    return Protocol::SFTP;
}

inline int defaultPort(Protocol protocol) {
    switch (protocol) {
        case Protocol::FTP: return 21;
        case Protocol::FTPS: return 990;
        case Protocol::SFTP:
        case Protocol::SCP: return 22;
        case Protocol::S3: return 443;
        case Protocol::WebDAV: return 80;
        case Protocol::WebDAVS: return 443;
    }
    return 22;
}

} // namespace cove
