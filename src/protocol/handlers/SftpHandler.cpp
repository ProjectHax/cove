#include "SftpHandler.hpp"
#include "protocol/ssh/SshChannel.hpp"
#include "protocol/ssh/SshKeyAuth.hpp"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <cerrno>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <poll.h>
#endif

namespace cove {

namespace {

// Wait for socket readiness using poll() (avoids FD_SET stack OOB on invalid/high FDs).
int pollSocket(LIBSSH2_SESSION* session, libssh2_socket_t sock, int timeoutMs) {
    if (!session || sock == LIBSSH2_INVALID_SOCKET)
        return -1;

    const int dir = libssh2_session_block_directions(session);
    short events = 0;
    if (dir & LIBSSH2_SESSION_BLOCK_INBOUND)
        events |= POLLIN;
    if (dir & LIBSSH2_SESSION_BLOCK_OUTBOUND)
        events |= POLLOUT;
    if (events == 0)
        events = POLLIN;

#ifdef _WIN32
    WSAPOLLFD pfd{};
    pfd.fd = sock;
    pfd.events = events;
    const int rc = WSAPoll(&pfd, 1, timeoutMs);
    if (rc > 0 && (pfd.revents & (POLLERR | POLLNVAL)))
        return -1;
    return rc;
#else
    struct pollfd pfd{};
    pfd.fd = sock;
    pfd.events = events;
    int rc = 0;
    do {
        rc = ::poll(&pfd, 1, timeoutMs);
    } while (rc < 0 && errno == EINTR);
    if (rc > 0 && (pfd.revents & (POLLERR | POLLNVAL)))
        return -1;
    return rc;
#endif
}

long qtPermissionsToPosix(QFileDevice::Permissions p) {
    long mode = 0;
    if (p & QFileDevice::ReadOwner)  mode |= 0400;
    if (p & QFileDevice::WriteOwner) mode |= 0200;
    if (p & QFileDevice::ExeOwner)   mode |= 0100;
    if (p & QFileDevice::ReadGroup)  mode |= 0040;
    if (p & QFileDevice::WriteGroup) mode |= 0020;
    if (p & QFileDevice::ExeGroup)   mode |= 0010;
    if (p & QFileDevice::ReadOther)  mode |= 0004;
    if (p & QFileDevice::WriteOther) mode |= 0002;
    if (p & QFileDevice::ExeOther)   mode |= 0001;
    return mode == 0 ? 0644 : mode;
}

QFileDevice::Permissions posixToQtPermissions(unsigned long mode) {
    QFileDevice::Permissions p;
    if (mode & 0400) p |= QFileDevice::ReadOwner;
    if (mode & 0200) p |= QFileDevice::WriteOwner;
    if (mode & 0100) p |= QFileDevice::ExeOwner;
    if (mode & 0040) p |= QFileDevice::ReadGroup;
    if (mode & 0020) p |= QFileDevice::WriteGroup;
    if (mode & 0010) p |= QFileDevice::ExeGroup;
    if (mode & 0004) p |= QFileDevice::ReadOther;
    if (mode & 0002) p |= QFileDevice::WriteOther;
    if (mode & 0001) p |= QFileDevice::ExeOther;
    return p;
}

QString escapeShellArg(const QString& arg) {
    QString escaped = arg;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

bool isValidOwnerToken(const QString& token) {
    if (token.isEmpty())
        return true;
    static const QRegularExpression re(QStringLiteral("^[a-zA-Z0-9._-]+$"));
    return re.match(token).hasMatch();
}

} // namespace

SftpHandler::SftpHandler(QObject* parent)
    : IProtocolHandler(parent)
    , session_(std::make_shared<SshSession>())
    , connectionId_(QUuid::createUuid())
{
}

SftpHandler::~SftpHandler() {
    disconnect();
}

Result<bool> SftpHandler::connect(const ConnectionParams& params) {
    {
        std::lock_guard lock(mutex_);
        disconnecting_.store(false);

        if (sftp_) {
            cleanupLocked();
        }

        params_ = params;

        if (hostKeyCallback_) {
            session_->setHostKeyVerifyCallback(hostKeyCallback_);
        }

        auto connectResult = session_->connect(params.host, params.port, params.timeout, params.verifyHostKey);
        if (!connectResult) {
            return connectResult.error();
        }

        auto authResult = authenticate(params);
        if (!authResult) {
            session_->disconnect();
            return authResult.error();
        }

        sftp_ = libssh2_sftp_init(session_->session());
        if (!sftp_) {
            const QString err = session_->lastError();
            session_->disconnect();
            return Error(QStringLiteral("Failed to initialize SFTP subsystem: %1").arg(err));
        }

        char homeBuf[4096];
        const int realRc = libssh2_sftp_realpath(sftp_, ".", homeBuf, sizeof(homeBuf));
        QString resolvedHome;
        if (realRc > 0) {
            resolvedHome = QString::fromUtf8(homeBuf, realRc);
        } else {
            resolvedHome = params.username == QLatin1String("root")
                ? QStringLiteral("/root")
                : (QStringLiteral("/home/") + params.username);
        }

        {
            std::lock_guard metaLock(metaMutex_);
            homePath_ = resolvedHome;
            currentPath_ = params.remotePath.isEmpty() ? homePath_ : params.remotePath;
        }
        connected_.store(true);
    }

    emitConnected();
    return true;
}

Result<bool> SftpHandler::authenticate(const ConnectionParams& params) {
    switch (params.authMethod) {
        case AuthMethod::Password:
            return session_->authenticateWithPassword(params.username, params.password);

        case AuthMethod::PublicKey: {
            QString pubKey;
            auto pubKeyResult = SshKeyAuth::getPublicKeyPath(params.keyPath);
            if (pubKeyResult) {
                pubKey = pubKeyResult.value();
            }
            return session_->authenticateWithKey(params.username, pubKey,
                                                 params.keyPath, params.keyPassphrase);
        }

        case AuthMethod::Agent:
            return session_->authenticateWithAgent(params.username);

        case AuthMethod::KeyboardInteractive: {
            auto r = session_->authenticateWithKeyboardInteractive(params.username, params.password);
            if (r)
                return r;
            return session_->authenticateWithPassword(params.username, params.password);
        }
    }

    return Error(QStringLiteral("Unknown authentication method"));
}

void SftpHandler::disconnect() {
    bool expected = false;
    if (!disconnecting_.compare_exchange_strong(expected, true)) {
        return;
    }

    connected_.store(false);
    if (session_) {
        session_->closeSocket();
    }

    std::lock_guard lock(mutex_);
    cleanupLocked();
}

void SftpHandler::cleanupLocked() {
    connected_.store(false);
    if (session_) {
        session_->closeSocket();
    }
    if (sftp_) {
        libssh2_sftp_shutdown(sftp_);
        sftp_ = nullptr;
    }
    if (session_) {
        session_->disconnect();
    }
}

bool SftpHandler::isConnected() const {
    return connected_.load() && session_ && session_->isConnected();
}

QString SftpHandler::currentPath() const {
    std::lock_guard lock(metaMutex_);
    return currentPath_;
}

QString SftpHandler::homePath() const {
    std::lock_guard lock(metaMutex_);
    return homePath_;
}

QString SftpHandler::serverInfo() const {
    return session_ ? session_->serverBanner() : QString();
}

void SftpHandler::setHostKeyVerifyCallback(HostKeyVerifyCallback callback) {
    std::lock_guard lock(mutex_);
    hostKeyCallback_ = std::move(callback);
    if (session_)
        session_->setHostKeyVerifyCallback(hostKeyCallback_);
}

Result<std::vector<FileItem>> SftpHandler::listDirectory(const QString& path,
                                                         const ListOptions& options) {
    std::lock_guard lock(mutex_);

    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString dirPath = normalizePathLocked(path.isEmpty() ? currentPath() : path);
    const QByteArray dirUtf8 = dirPath.toUtf8();
    LIBSSH2_SFTP_HANDLE* handle = libssh2_sftp_opendir(sftp_, dirUtf8.constData());
    if (!handle)
        return Error(QStringLiteral("Failed to open directory: %1").arg(getLastErrorLocked()));

    std::vector<FileItem> items;
    std::vector<char> buffer(4096);
    std::vector<char> longentry(4096);
    LIBSSH2_SFTP_ATTRIBUTES attrs{};

    while (true) {
        const int rc = libssh2_sftp_readdir_ex(handle, buffer.data(), buffer.size(),
                                               longentry.data(), longentry.size(), &attrs);
        if (rc == 0)
            break;
        if (rc < 0) {
            const QString err = getLastErrorLocked();
            libssh2_sftp_closedir(handle);
            return Error(QStringLiteral("Failed to read directory: %1").arg(err));
        }

        const QString name = QString::fromUtf8(buffer.data(), rc);
        if (name == QLatin1String(".") || name == QLatin1String(".."))
            continue;
        if (!options.includeHidden && name.startsWith(QLatin1Char('.')))
            continue;
        if (!options.filter.isEmpty() && !name.contains(options.filter, Qt::CaseInsensitive))
            continue;

        QString itemPath = dirPath;
        if (!itemPath.endsWith(QLatin1Char('/')))
            itemPath += QLatin1Char('/');
        itemPath += name;

        LIBSSH2_SFTP_ATTRIBUTES effectiveAttrs = attrs;
        if (options.followSymlinks &&
            (attrs.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS) &&
            LIBSSH2_SFTP_S_ISLNK(attrs.permissions)) {
            LIBSSH2_SFTP_ATTRIBUTES targetAttrs{};
            if (libssh2_sftp_stat(sftp_, itemPath.toUtf8().constData(), &targetAttrs) == 0) {
                effectiveAttrs = targetAttrs;
            }
        }

        FileItem item = attributesToFileItem(name, itemPath, effectiveAttrs);

        // Prefer human-readable owner/group from longentry when available
        if (longentry[0] != '\0') {
            static const QRegularExpression lsRegex(
                QStringLiteral("^\\S+\\s+\\d+\\s+(\\S+)\\s+(\\S+)"));
            const QRegularExpressionMatch match = lsRegex.match(QString::fromUtf8(longentry.data()));
            if (match.hasMatch()) {
                item.setOwner(match.captured(1));
                item.setGroup(match.captured(2));
            }
        }

        items.push_back(std::move(item));
    }

    libssh2_sftp_closedir(handle);
    std::sort(items.begin(), items.end());
    return items;
}

FileItem SftpHandler::attributesToFileItem(const QString& name, const QString& path,
                                           const LIBSSH2_SFTP_ATTRIBUTES& attrs) const {
    FileItem item;
    item.setName(name);
    item.setPath(path);

    if (attrs.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS) {
        if (LIBSSH2_SFTP_S_ISDIR(attrs.permissions))
            item.setType(FileType::Directory);
        else if (LIBSSH2_SFTP_S_ISLNK(attrs.permissions))
            item.setType(FileType::Symlink);
        else
            item.setType(FileType::File);

        item.setPermissions(Permissions::fromOctal(static_cast<int>(attrs.permissions & 0777)));
    }

    if (attrs.flags & LIBSSH2_SFTP_ATTR_SIZE) {
        item.setSize(static_cast<FileSize>(attrs.filesize));
    }

    if (attrs.flags & LIBSSH2_SFTP_ATTR_ACMODTIME) {
        item.setModifiedTime(QDateTime::fromSecsSinceEpoch(static_cast<qint64>(attrs.mtime)));
        item.setAccessedTime(QDateTime::fromSecsSinceEpoch(static_cast<qint64>(attrs.atime)));
    }

    if (attrs.flags & LIBSSH2_SFTP_ATTR_UIDGID) {
        item.setOwner(QString::number(attrs.uid));
        item.setGroup(QString::number(attrs.gid));
    }

    return item;
}

Result<void> SftpHandler::createDirectory(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QByteArray dirPath = normalizePathLocked(path).toUtf8();
    if (libssh2_sftp_mkdir(sftp_, dirPath.constData(), 0755) != 0)
        return Error(QStringLiteral("Failed to create directory: %1").arg(getLastErrorLocked()));
    return Ok();
}

Result<void> SftpHandler::removeDirectory(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QByteArray dirPath = normalizePathLocked(path).toUtf8();
    if (libssh2_sftp_rmdir(sftp_, dirPath.constData()) != 0)
        return Error(QStringLiteral("Failed to remove directory: %1").arg(getLastErrorLocked()));
    return Ok();
}

Result<void> SftpHandler::deleteFile(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QByteArray filePath = normalizePathLocked(path).toUtf8();
    if (libssh2_sftp_unlink(sftp_, filePath.constData()) != 0)
        return Error(QStringLiteral("Failed to delete file: %1").arg(getLastErrorLocked()));
    return Ok();
}

Result<void> SftpHandler::rename(const QString& oldPath, const QString& newPath) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QByteArray srcPath = normalizePathLocked(oldPath).toUtf8();
    const QByteArray dstPath = normalizePathLocked(newPath).toUtf8();
    if (libssh2_sftp_rename(sftp_, srcPath.constData(), dstPath.constData()) != 0)
        return Error(QStringLiteral("Failed to rename: %1").arg(getLastErrorLocked()));
    return Ok();
}

Result<FileItem> SftpHandler::stat(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString filePath = normalizePathLocked(path);
    LIBSSH2_SFTP_ATTRIBUTES attrs{};
    if (libssh2_sftp_stat(sftp_, filePath.toUtf8().constData(), &attrs) != 0)
        return Error(QStringLiteral("Failed to stat file: %1").arg(getLastErrorLocked()),
                     static_cast<int>(libssh2_sftp_last_error(sftp_)));

    const QString name = filePath == QLatin1String("/") ? QStringLiteral("/") : filePath.section(QLatin1Char('/'), -1);
    return attributesToFileItem(name, filePath, attrs);
}

Result<bool> SftpHandler::exists(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString filePath = normalizePathLocked(path);
    LIBSSH2_SFTP_ATTRIBUTES attrs{};
    if (libssh2_sftp_stat(sftp_, filePath.toUtf8().constData(), &attrs) == 0)
        return true;

    const unsigned long sftpErr = libssh2_sftp_last_error(sftp_);
    if (sftpErr == LIBSSH2_FX_NO_SUCH_FILE || sftpErr == LIBSSH2_FX_NO_SUCH_PATH)
        return false;

    return Error(QStringLiteral("Failed to check file existence: %1").arg(getLastErrorLocked()),
                 static_cast<int>(sftpErr));
}

Result<void> SftpHandler::download(const QString& remotePath,
                                   const QString& localPath,
                                   const TransferOptions& options,
                                   ProgressCallback progress,
                                   CancelToken* cancel) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString srcPath = normalizePathLocked(remotePath);
    const QByteArray srcUtf8 = srcPath.toUtf8();

    LIBSSH2_SFTP_ATTRIBUTES attrs{};
    if (libssh2_sftp_stat(sftp_, srcUtf8.constData(), &attrs) != 0)
        return Error(QStringLiteral("Remote file not found: %1").arg(getLastErrorLocked()));

    const FileSize totalBytes = static_cast<FileSize>(attrs.filesize);

    if (!options.overwrite && options.resumeOffset == 0 && QFile::exists(localPath))
        return Error(QStringLiteral("Local file already exists"));

    LIBSSH2_SFTP_HANDLE* handle = libssh2_sftp_open(sftp_, srcUtf8.constData(), LIBSSH2_FXF_READ, 0);
    if (!handle)
        return Error(QStringLiteral("Failed to open remote file: %1").arg(getLastErrorLocked()));

    QFile localFile(localPath);
    if (options.resumeOffset > 0) {
        if (!localFile.open(QIODevice::ReadWrite)) {
            libssh2_sftp_close(handle);
            return Error(QStringLiteral("Failed to open local file: %1").arg(localFile.errorString()));
        }
        if (options.resumeOffset > localFile.size()) {
            localFile.close();
            libssh2_sftp_close(handle);
            return Error(QStringLiteral("Invalid resume offset"));
        }
        if (!localFile.resize(options.resumeOffset) || !localFile.seek(options.resumeOffset)) {
            localFile.close();
            libssh2_sftp_close(handle);
            return Error(QStringLiteral("Failed to seek local file for resume"));
        }
        libssh2_sftp_seek64(handle, static_cast<libssh2_uint64_t>(options.resumeOffset));
    } else {
        if (!localFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            libssh2_sftp_close(handle);
            return Error(QStringLiteral("Failed to open local file: %1").arg(localFile.errorString()));
        }
    }

    constexpr size_t chunkSize = 65536;
    std::vector<char> buffer(static_cast<size_t>(options.validatedBufferSize()));
    FileSize transferredBytes = options.resumeOffset;
    const qint64 stallLimitMs = static_cast<qint64>(std::clamp(params_.timeout, 5, 300)) * 1000;

    libssh2_session_set_blocking(session_->session(), 0);
    auto restoreAndClose = [&]() {
        if (session_ && session_->session())
            libssh2_session_set_blocking(session_->session(), 1);
        localFile.close();
        libssh2_sftp_close(handle);
    };

    while (true) {
        if ((cancel && cancel->load()) || disconnecting_.load()) {
            restoreAndClose();
            return Error(QStringLiteral("Transfer cancelled"));
        }

        size_t bufferOffset = 0;
        QElapsedTimer stallTimer;
        stallTimer.start();

        while (bufferOffset < buffer.size()) {
            if ((cancel && cancel->load()) || disconnecting_.load()) {
                restoreAndClose();
                return Error(QStringLiteral("Transfer cancelled"));
            }

            const size_t toRead = std::min(chunkSize, buffer.size() - bufferOffset);
            const ssize_t bytesRead = libssh2_sftp_read(handle, buffer.data() + bufferOffset, toRead);

            if (bytesRead == LIBSSH2_ERROR_EAGAIN) {
                const int prc = pollSocket(session_->session(), session_->socket(), 150);
                if (prc < 0) {
                    restoreAndClose();
                    return Error(QStringLiteral("Connection lost during download"));
                }
                if (prc == 0 && stallTimer.elapsed() >= stallLimitMs) {
                    restoreAndClose();
                    return Error(QStringLiteral("Download timed out"));
                }
                continue;
            }

            if (bytesRead < 0) {
                const QString err = getLastErrorLocked();
                restoreAndClose();
                return Error(QStringLiteral("Read error: %1").arg(err));
            }

            if (bytesRead == 0)
                break;

            stallTimer.restart();
            bufferOffset += static_cast<size_t>(bytesRead);
            if (bytesRead < static_cast<ssize_t>(toRead))
                break;
        }

        if (bufferOffset == 0)
            break;

        const qint64 bytesWritten = localFile.write(buffer.data(), static_cast<qint64>(bufferOffset));
        if (bytesWritten != static_cast<qint64>(bufferOffset)) {
            const QString err = localFile.errorString();
            restoreAndClose();
            return Error(QStringLiteral("Write error: %1").arg(err));
        }

        transferredBytes += static_cast<FileSize>(bufferOffset);
        if (progress)
            progress(transferredBytes, totalBytes);
    }

    if (session_ && session_->session())
        libssh2_session_set_blocking(session_->session(), 1);
    localFile.close();
    const int closeRc = libssh2_sftp_close(handle);
    if (closeRc != 0)
        return Error(QStringLiteral("Failed to close remote file: %1").arg(getLastErrorLocked()));

    if (options.preservePermissions && (attrs.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS)) {
        QFile::setPermissions(localPath, posixToQtPermissions(attrs.permissions));
    }

    if (options.preserveTimestamp && (attrs.flags & LIBSSH2_SFTP_ATTR_ACMODTIME)) {
        QFile file(localPath);
        if (file.open(QIODevice::ReadWrite)) {
            file.setFileTime(QDateTime::fromSecsSinceEpoch(static_cast<qint64>(attrs.mtime)),
                             QFileDevice::FileModificationTime);
            file.close();
        }
    }

    return Ok();
}

Result<void> SftpHandler::upload(const QString& localPath,
                                 const QString& remotePath,
                                 const TransferOptions& options,
                                 ProgressCallback progress,
                                 CancelToken* cancel) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    QFile localFile(localPath);
    if (!localFile.open(QIODevice::ReadOnly))
        return Error(QStringLiteral("Failed to open local file: %1").arg(localFile.errorString()));

    const FileSize totalBytes = localFile.size();
    const QString dstPath = normalizePathLocked(remotePath);
    const QByteArray dstUtf8 = dstPath.toUtf8();

    if (options.resumeOffset > totalBytes) {
        localFile.close();
        return Error(QStringLiteral("Invalid resume offset"));
    }

    if (!options.overwrite && options.resumeOffset == 0) {
        LIBSSH2_SFTP_ATTRIBUTES existing{};
        if (libssh2_sftp_stat(sftp_, dstUtf8.constData(), &existing) == 0) {
            localFile.close();
            return Error(QStringLiteral("Remote file already exists"));
        }
    }

    // Do NOT combine LIBSSH2_FXF_APPEND with libssh2_sftp_seek64()
    unsigned long flags = LIBSSH2_FXF_WRITE | LIBSSH2_FXF_CREAT;
    if (options.resumeOffset > 0) {
        if (!localFile.seek(options.resumeOffset)) {
            localFile.close();
            return Error(QStringLiteral("Failed to seek local file for resume"));
        }
    } else {
        flags |= LIBSSH2_FXF_TRUNC;
    }

    long mode = 0644;
    if (options.preservePermissions) {
        mode = qtPermissionsToPosix(localFile.permissions());
    } else {
        LIBSSH2_SFTP_ATTRIBUTES attrs{};
        if (libssh2_sftp_stat(sftp_, dstUtf8.constData(), &attrs) == 0 &&
            (attrs.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS)) {
            mode = static_cast<long>(attrs.permissions & 0777);
        }
    }

    LIBSSH2_SFTP_HANDLE* handle = libssh2_sftp_open(sftp_, dstUtf8.constData(), flags, mode);
    if (!handle) {
        localFile.close();
        return Error(QStringLiteral("Failed to open remote file: %1").arg(getLastErrorLocked()));
    }

    if (options.resumeOffset > 0) {
        libssh2_sftp_seek64(handle, static_cast<libssh2_uint64_t>(options.resumeOffset));
    }

    constexpr size_t chunkSize = 65536;
    std::vector<char> buffer(static_cast<size_t>(options.validatedBufferSize()));
    FileSize transferredBytes = options.resumeOffset;
    const qint64 stallLimitMs = static_cast<qint64>(std::clamp(params_.timeout, 5, 300)) * 1000;

    libssh2_session_set_blocking(session_->session(), 0);
    auto restoreAndClose = [&]() {
        if (session_ && session_->session())
            libssh2_session_set_blocking(session_->session(), 1);
        localFile.close();
        libssh2_sftp_close(handle);
    };

    while (!localFile.atEnd()) {
        if ((cancel && cancel->load()) || disconnecting_.load()) {
            restoreAndClose();
            return Error(QStringLiteral("Transfer cancelled"));
        }

        const qint64 bytesRead = localFile.read(buffer.data(), static_cast<qint64>(buffer.size()));
        if (bytesRead < 0) {
            const QString err = localFile.errorString();
            restoreAndClose();
            return Error(QStringLiteral("Read error: %1").arg(err));
        }
        if (bytesRead == 0)
            break;

        qint64 totalWritten = 0;
        QElapsedTimer stallTimer;
        stallTimer.start();

        while (totalWritten < bytesRead) {
            if ((cancel && cancel->load()) || disconnecting_.load()) {
                restoreAndClose();
                return Error(QStringLiteral("Transfer cancelled"));
            }

            const size_t toWrite = std::min(chunkSize, static_cast<size_t>(bytesRead - totalWritten));
            const ssize_t bytesWritten = libssh2_sftp_write(handle, buffer.data() + totalWritten, toWrite);

            if (bytesWritten == LIBSSH2_ERROR_EAGAIN) {
                const int prc = pollSocket(session_->session(), session_->socket(), 150);
                if (prc < 0) {
                    restoreAndClose();
                    return Error(QStringLiteral("Connection lost during upload"));
                }
                if (prc == 0 && stallTimer.elapsed() >= stallLimitMs) {
                    restoreAndClose();
                    return Error(QStringLiteral("Upload timed out"));
                }
                continue;
            }

            if (bytesWritten < 0) {
                const QString err = getLastErrorLocked();
                restoreAndClose();
                return Error(QStringLiteral("Write error: %1").arg(err));
            }
            if (bytesWritten == 0) {
                if (stallTimer.elapsed() >= stallLimitMs) {
                    restoreAndClose();
                    return Error(QStringLiteral("Upload stalled"));
                }
                pollSocket(session_->session(), session_->socket(), 100);
                continue;
            }

            stallTimer.restart();
            totalWritten += static_cast<qint64>(bytesWritten);
        }

        transferredBytes += bytesRead;
        if (progress)
            progress(transferredBytes, totalBytes);
    }

    if (session_ && session_->session())
        libssh2_session_set_blocking(session_->session(), 1);
    localFile.close();
    if (libssh2_sftp_close(handle) != 0)
        return Error(QStringLiteral("Failed to close remote file: %1").arg(getLastErrorLocked()));

    if (options.preserveTimestamp) {
        const QFileInfo info(localPath);
        LIBSSH2_SFTP_ATTRIBUTES attrs{};
        attrs.flags = LIBSSH2_SFTP_ATTR_ACMODTIME;
        attrs.atime = static_cast<unsigned long>(info.lastRead().toSecsSinceEpoch());
        attrs.mtime = static_cast<unsigned long>(info.lastModified().toSecsSinceEpoch());
        libssh2_sftp_setstat(sftp_, dstUtf8.constData(), &attrs);
    }

    return Ok();
}

Result<void> SftpHandler::setPermissions(const QString& path, const Permissions& perms) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QByteArray filePath = normalizePathLocked(path).toUtf8();
    LIBSSH2_SFTP_ATTRIBUTES attrs{};
    attrs.flags = LIBSSH2_SFTP_ATTR_PERMISSIONS;
    attrs.permissions = static_cast<unsigned long>(perms.toOctal());

    if (libssh2_sftp_setstat(sftp_, filePath.constData(), &attrs) != 0)
        return Error(QStringLiteral("Failed to set permissions: %1").arg(getLastErrorLocked()));
    return Ok();
}

Result<void> SftpHandler::setModifiedTime(const QString& path, const QDateTime& time) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));
    if (!time.isValid())
        return Error(QStringLiteral("Invalid timestamp"));

    const QByteArray filePath = normalizePathLocked(path).toUtf8();
    LIBSSH2_SFTP_ATTRIBUTES attrs{};
    attrs.flags = LIBSSH2_SFTP_ATTR_ACMODTIME;
    attrs.mtime = static_cast<unsigned long>(time.toSecsSinceEpoch());
    attrs.atime = attrs.mtime;

    if (libssh2_sftp_setstat(sftp_, filePath.constData(), &attrs) != 0)
        return Error(QStringLiteral("Failed to set modified time: %1").arg(getLastErrorLocked()));
    return Ok();
}

Result<void> SftpHandler::setOwner(const QString& path, const QString& owner, const QString& group) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    if (owner.isEmpty() && group.isEmpty())
        return Ok();

    if (!isValidOwnerToken(owner) || !isValidOwnerToken(group))
        return Error(QStringLiteral("Invalid owner or group name"));

    const QString filePath = normalizePathLocked(path);
    QString ownerGroup = owner;
    if (!group.isEmpty())
        ownerGroup += QLatin1Char(':') + group;

    const QString command = QStringLiteral("chown -- %1 %2")
        .arg(escapeShellArg(ownerGroup), escapeShellArg(filePath));
    auto result = executeCommandLocked(command);
    if (!result)
        return Error(QStringLiteral("Failed to change ownership: %1").arg(result.error().message));

    return Ok();
}

Result<QString> SftpHandler::executeCommandLocked(const QString& command) {
    if (!session_ || !session_->isConnected())
        return Error(QStringLiteral("Not connected"));

    auto channelResult = SshChannelFactory::openExec(*session_, command);
    if (!channelResult)
        return channelResult.error();

    auto channel = std::move(channelResult.value());
    channel->setBlocking(false);

    std::string stdoutBuf;
    std::string stderrBuf;
    char buffer[4096];
    QElapsedTimer timer;
    timer.start();
    const qint64 limitMs = static_cast<qint64>(std::clamp(params_.timeout, 5, 300)) * 1000;

    while (!channel->isEof()) {
        bool progressed = false;

        auto outRes = channel->read(buffer, sizeof(buffer));
        if (!outRes)
            break;
        if (outRes.value() > 0) {
            stdoutBuf.append(buffer, static_cast<size_t>(outRes.value()));
            progressed = true;
        }

        auto errRes = channel->readStderr(buffer, sizeof(buffer));
        if (!errRes)
            break;
        if (errRes.value() > 0) {
            stderrBuf.append(buffer, static_cast<size_t>(errRes.value()));
            progressed = true;
        }

        if (progressed) {
            timer.restart();
            continue;
        }

        if (disconnecting_.load()) {
            channel->setBlocking(true);
            return Error(QStringLiteral("Disconnected"));
        }

        if (outRes.value() == LIBSSH2_ERROR_EAGAIN || errRes.value() == LIBSSH2_ERROR_EAGAIN) {
            const int prc = pollSocket(session_->session(), session_->socket(), 100);
            if (prc < 0 || (prc == 0 && timer.elapsed() >= limitMs))
                break;
        } else {
            break;
        }
    }

    channel->setBlocking(true);
    channel->close();
    channel->waitClosed();

    const int status = channel->exitStatus();
    if (status != 0) {
        const QString errMsg = QString::fromUtf8(stderrBuf.data(), static_cast<qsizetype>(stderrBuf.size())).trimmed();
        return Error(errMsg.isEmpty()
            ? QStringLiteral("Remote command exited with status %1").arg(status)
            : errMsg, status);
    }

    return QString::fromUtf8(stdoutBuf.data(), static_cast<qsizetype>(stdoutBuf.size()));
}

Result<void> SftpHandler::changeDirectory(const QString& path) {
    QString dirPath;
    {
        std::lock_guard lock(mutex_);
        if (!sftp_ || !connected_.load())
            return Error(QStringLiteral("Not connected"));

        dirPath = normalizePathLocked(path);
        LIBSSH2_SFTP_ATTRIBUTES attrs{};
        if (libssh2_sftp_stat(sftp_, dirPath.toUtf8().constData(), &attrs) != 0)
            return Error(QStringLiteral("Directory not found: %1").arg(getLastErrorLocked()));

        if (!(attrs.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS) || !LIBSSH2_SFTP_S_ISDIR(attrs.permissions))
            return Error(QStringLiteral("Not a directory"));

        std::lock_guard metaLock(metaMutex_);
        currentPath_ = dirPath;
    }

    emitDirectoryChanged(dirPath);
    return Ok();
}

Result<QString> SftpHandler::readSymlink(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QByteArray linkPath = normalizePathLocked(path).toUtf8();
    char buffer[4096];
    const int rc = libssh2_sftp_readlink(sftp_, linkPath.constData(), buffer, sizeof(buffer));
    if (rc < 0)
        return Error(QStringLiteral("Failed to read symlink: %1").arg(getLastErrorLocked()));

    return QString::fromUtf8(buffer, rc);
}

Result<void> SftpHandler::createSymlink(const QString& target, const QString& linkPath) {
    std::lock_guard lock(mutex_);
    if (!sftp_ || !connected_.load())
        return Error(QStringLiteral("Not connected"));

    // Preserve relative symlink targets as-is; only normalize linkPath.
    const QByteArray targetUtf8 = target.toUtf8();
    QByteArray linkUtf8 = normalizePathLocked(linkPath).toUtf8();

    const int rc = libssh2_sftp_symlink(sftp_, targetUtf8.constData(), linkUtf8.data());
    if (rc != 0)
        return Error(QStringLiteral("Failed to create symlink: %1").arg(getLastErrorLocked()));

    return Ok();
}

QString SftpHandler::normalizePathLocked(const QString& path) const {
    const QString cur = currentPath();
    if (path.isEmpty())
        return cur.isEmpty() ? QStringLiteral("/") : cur;

    QString combined;
    if (path.startsWith(QLatin1Char('/'))) {
        combined = path;
    } else {
        combined = cur;
        if (!combined.endsWith(QLatin1Char('/')))
            combined += QLatin1Char('/');
        combined += path;
    }

    QStringList components;
    for (const QString& part : combined.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (part == QLatin1String(".")) {
            continue;
        } else if (part == QLatin1String("..")) {
            if (!components.isEmpty())
                components.pop_back();
        } else {
            components.append(part);
        }
    }

    return QLatin1Char('/') + components.join(QLatin1Char('/'));
}

QString SftpHandler::getLastErrorLocked() const {
    if (!sftp_)
        return session_ ? session_->lastError() : QStringLiteral("No session");

    const unsigned long sftpError = libssh2_sftp_last_error(sftp_);
    switch (sftpError) {
        case LIBSSH2_FX_OK: return QStringLiteral("No error");
        case LIBSSH2_FX_EOF: return QStringLiteral("End of file");
        case LIBSSH2_FX_NO_SUCH_FILE: return QStringLiteral("No such file");
        case LIBSSH2_FX_PERMISSION_DENIED: return QStringLiteral("Permission denied");
        case LIBSSH2_FX_FAILURE: return QStringLiteral("General failure");
        case LIBSSH2_FX_BAD_MESSAGE: return QStringLiteral("Bad message");
        case LIBSSH2_FX_NO_CONNECTION: return QStringLiteral("No connection");
        case LIBSSH2_FX_CONNECTION_LOST: return QStringLiteral("Connection lost");
        case LIBSSH2_FX_OP_UNSUPPORTED: return QStringLiteral("Operation unsupported");
        case LIBSSH2_FX_INVALID_HANDLE: return QStringLiteral("Invalid handle");
        case LIBSSH2_FX_NO_SUCH_PATH: return QStringLiteral("No such path");
        case LIBSSH2_FX_FILE_ALREADY_EXISTS: return QStringLiteral("File already exists");
        case LIBSSH2_FX_WRITE_PROTECT: return QStringLiteral("Write protected");
        case LIBSSH2_FX_NO_MEDIA: return QStringLiteral("No media");
        default: return QStringLiteral("SFTP error %1").arg(sftpError);
    }
}

} // namespace cove
