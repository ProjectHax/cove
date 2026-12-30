#include "ScpHandler.hpp"
#include "protocol/ssh/SshChannel.hpp"
#include "protocol/ssh/SshKeyAuth.hpp"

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

int qtPermissionsToPosix(QFileDevice::Permissions p) {
    int mode = 0;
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

} // namespace

ScpHandler::ScpHandler(QObject* parent)
    : IProtocolHandler(parent)
    , session_(std::make_shared<SshSession>())
    , connectionId_(QUuid::createUuid())
{
}

ScpHandler::~ScpHandler() {
    disconnect();
}

Result<bool> ScpHandler::connect(const ConnectionParams& params) {
    {
        std::lock_guard lock(mutex_);
        disconnecting_.store(false);
        connected_.store(false);

        params_ = params;

        if (hostKeyCallback_)
            session_->setHostKeyVerifyCallback(hostKeyCallback_);

        auto connectResult = session_->connect(params.host, params.port, params.timeout, params.verifyHostKey);
        if (!connectResult)
            return connectResult.error();

        auto authResult = authenticate(params);
        if (!authResult) {
            session_->disconnect();
            return authResult.error();
        }

        auto pwdResult = executeCommandLocked(QStringLiteral("pwd"));
        QString resolvedHome;
        if (pwdResult && !pwdResult.value().trimmed().isEmpty()) {
            resolvedHome = pwdResult.value().trimmed();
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

Result<bool> ScpHandler::authenticate(const ConnectionParams& params) {
    switch (params.authMethod) {
        case AuthMethod::Password:
            return session_->authenticateWithPassword(params.username, params.password);

        case AuthMethod::PublicKey: {
            QString pubKey;
            auto pubKeyResult = SshKeyAuth::getPublicKeyPath(params.keyPath);
            if (pubKeyResult)
                pubKey = pubKeyResult.value();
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

void ScpHandler::disconnect() {
    bool expected = false;
    if (!disconnecting_.compare_exchange_strong(expected, true))
        return;

    connected_.store(false);
    if (session_)
        session_->closeSocket();

    std::lock_guard lock(mutex_);
    if (session_)
        session_->disconnect();
}

bool ScpHandler::isConnected() const {
    return connected_.load() && session_ && session_->isConnected();
}

QString ScpHandler::currentPath() const {
    std::lock_guard lock(metaMutex_);
    return currentPath_;
}

QString ScpHandler::homePath() const {
    std::lock_guard lock(metaMutex_);
    return homePath_;
}

QString ScpHandler::serverInfo() const {
    return session_ ? session_->serverBanner() : QString();
}

void ScpHandler::setHostKeyVerifyCallback(HostKeyVerifyCallback callback) {
    std::lock_guard lock(mutex_);
    hostKeyCallback_ = std::move(callback);
    if (session_)
        session_->setHostKeyVerifyCallback(hostKeyCallback_);
}

Result<QString> ScpHandler::executeCommandLocked(const QString& command) {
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

Result<std::vector<FileItem>> ScpHandler::listDirectory(const QString& path,
                                                        const ListOptions& options) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString dirPath = path.isEmpty() ? currentPath() : path;
    const QString command = QStringLiteral("LC_ALL=C ls -la -- %1").arg(escapeShellArg(dirPath));

    auto result = executeCommandLocked(command);
    if (!result)
        return result.error();

    return parseLsOutput(result.value(), dirPath, options.includeHidden, options.filter);
}

std::vector<FileItem> ScpHandler::parseLsOutput(const QString& output, const QString& path,
                                                bool includeHidden, const QString& filter) {
    std::vector<FileItem> items;

    static const QRegularExpression lsRe(
        QStringLiteral(R"(^([d\-lcbps])([rwxstST\-]{9})[@+.]?\s+\d+\s+(\S+)\s+(\S+)\s+(\d+)\s+(\w+\s+\d+\s+[\d:]+)\s+(.+)$)"));

    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        if (line.startsWith(QLatin1String("total")))
            continue;

        const QRegularExpressionMatch match = lsRe.match(line);
        if (!match.hasMatch())
            continue;

        QString rawName = match.captured(7);
        if (rawName.endsWith(QLatin1Char('\r')))
            rawName.chop(1);

        QString name = rawName;
        QString linkTarget;
        const QString typeChar = match.captured(1);
        if (typeChar == QLatin1String("l")) {
            const int arrowPos = rawName.indexOf(QStringLiteral(" -> "));
            if (arrowPos > 0) {
                name = rawName.left(arrowPos);
                linkTarget = rawName.mid(arrowPos + 4);
            }
        }

        if (name == QLatin1String(".") || name == QLatin1String(".."))
            continue;
        if (!includeHidden && name.startsWith(QLatin1Char('.')))
            continue;
        if (!filter.isEmpty() && !name.contains(filter, Qt::CaseInsensitive))
            continue;

        FileItem item;
        item.setName(name);

        QString itemPath;
        if (name.startsWith(QLatin1Char('/'))) {
            itemPath = name;
            item.setName(name == QLatin1String("/") ? QStringLiteral("/") : name.section(QLatin1Char('/'), -1));
        } else {
            itemPath = path;
            if (!itemPath.endsWith(QLatin1Char('/')))
                itemPath += QLatin1Char('/');
            itemPath += name;
        }
        item.setPath(itemPath);

        if (typeChar == QLatin1String("d")) {
            item.setType(FileType::Directory);
        } else if (typeChar == QLatin1String("l")) {
            item.setType(FileType::Symlink);
            item.setLinkTarget(linkTarget);
        } else {
            item.setType(FileType::File);
        }

        const QString permsStr = match.captured(2);
        Permissions perms;
        perms.ownerRead = permsStr[0] == QLatin1Char('r');
        perms.ownerWrite = permsStr[1] == QLatin1Char('w');
        perms.ownerExecute = permsStr[2] == QLatin1Char('x') || permsStr[2] == QLatin1Char('s');
        perms.groupRead = permsStr[3] == QLatin1Char('r');
        perms.groupWrite = permsStr[4] == QLatin1Char('w');
        perms.groupExecute = permsStr[5] == QLatin1Char('x') || permsStr[5] == QLatin1Char('s');
        perms.otherRead = permsStr[6] == QLatin1Char('r');
        perms.otherWrite = permsStr[7] == QLatin1Char('w');
        perms.otherExecute = permsStr[8] == QLatin1Char('x') || permsStr[8] == QLatin1Char('t');
        item.setPermissions(perms);

        item.setOwner(match.captured(3));
        item.setGroup(match.captured(4));
        item.setSize(match.captured(5).toLongLong());

        items.push_back(std::move(item));
    }

    std::sort(items.begin(), items.end());
    return items;
}

Result<void> ScpHandler::createDirectory(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString command = QStringLiteral("mkdir -p -- %1").arg(escapeShellArg(path));
    auto result = executeCommandLocked(command);
    if (!result)
        return result.error();
    return Ok();
}

Result<void> ScpHandler::removeDirectory(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString command = QStringLiteral("rmdir -- %1").arg(escapeShellArg(path));
    auto result = executeCommandLocked(command);
    if (!result)
        return result.error();
    return Ok();
}

Result<void> ScpHandler::deleteFile(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString command = QStringLiteral("rm -- %1").arg(escapeShellArg(path));
    auto result = executeCommandLocked(command);
    if (!result)
        return result.error();
    return Ok();
}

Result<void> ScpHandler::rename(const QString& oldPath, const QString& newPath) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString command = QStringLiteral("mv -- %1 %2").arg(escapeShellArg(oldPath), escapeShellArg(newPath));
    auto result = executeCommandLocked(command);
    if (!result)
        return result.error();
    return Ok();
}

Result<FileItem> ScpHandler::stat(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString command = QStringLiteral("LC_ALL=C ls -ld -- %1").arg(escapeShellArg(path));
    auto result = executeCommandLocked(command);
    if (!result)
        return result.error();

    QString parentDir = path.section(QLatin1Char('/'), 0, -2);
    if (parentDir.isEmpty())
        parentDir = QStringLiteral("/");
    auto items = parseLsOutput(result.value(), parentDir, true, {});
    if (!items.empty())
        return items.front();

    return Error(QStringLiteral("File not found"));
}

Result<bool> ScpHandler::exists(const QString& path) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString command = QStringLiteral("if test -e %1; then echo exists; else echo missing; fi")
        .arg(escapeShellArg(path));
    auto result = executeCommandLocked(command);
    if (!result)
        return result.error();

    return result.value().trimmed() == QLatin1String("exists");
}

Result<void> ScpHandler::download(const QString& remotePath,
                                  const QString& localPath,
                                  const TransferOptions& options,
                                  ProgressCallback progress,
                                  CancelToken* cancel) {
    std::lock_guard lock(mutex_);
    if (!connected_.load() || !session_->isConnected())
        return Error(QStringLiteral("Not connected"));

    if (!options.overwrite && QFile::exists(localPath))
        return Error(QStringLiteral("Local file already exists"));

    libssh2_struct_stat fileinfo{};
    LIBSSH2_CHANNEL* channel = libssh2_scp_recv2(session_->session(),
                                                 remotePath.toUtf8().constData(),
                                                 &fileinfo);
    if (!channel)
        return Error(QStringLiteral("Failed to initiate SCP receive: %1").arg(session_->lastError()));

    if (fileinfo.st_size < 0) {
        libssh2_channel_free(channel);
        return Error(QStringLiteral("Invalid remote file size"));
    }

    QFile localFile(localPath);
    if (!localFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        libssh2_channel_free(channel);
        return Error(QStringLiteral("Failed to open local file: %1").arg(localFile.errorString()));
    }

    const FileSize totalBytes = static_cast<FileSize>(fileinfo.st_size);
    FileSize transferredBytes = 0;
    std::vector<char> buffer(static_cast<size_t>(options.validatedBufferSize()));

    while (transferredBytes < totalBytes) {
        if ((cancel && cancel->load()) || disconnecting_.load()) {
            localFile.close();
            libssh2_channel_free(channel);
            return Error(QStringLiteral("Transfer cancelled"));
        }

        const size_t toRead = std::min(buffer.size(), static_cast<size_t>(totalBytes - transferredBytes));
        const ssize_t bytesRead = libssh2_channel_read(channel, buffer.data(), toRead);

        if (bytesRead < 0) {
            localFile.close();
            libssh2_channel_free(channel);
            return Error(QStringLiteral("Read error: %1").arg(session_->lastError()));
        }
        if (bytesRead == 0)
            break;

        const qint64 bytesWritten = localFile.write(buffer.data(), static_cast<qint64>(bytesRead));
        if (bytesWritten != static_cast<qint64>(bytesRead)) {
            localFile.close();
            libssh2_channel_free(channel);
            return Error(QStringLiteral("Write error: %1").arg(localFile.errorString()));
        }

        transferredBytes += static_cast<FileSize>(bytesRead);
        if (progress)
            progress(transferredBytes, totalBytes);
    }

    localFile.close();
    libssh2_channel_free(channel);

    if (transferredBytes != totalBytes)
        return Error(QStringLiteral("Download truncated (%1 of %2 bytes received)")
                         .arg(transferredBytes).arg(totalBytes));

    return Ok();
}

Result<void> ScpHandler::upload(const QString& localPath,
                                const QString& remotePath,
                                const TransferOptions& options,
                                ProgressCallback progress,
                                CancelToken* cancel) {
    std::lock_guard lock(mutex_);
    if (!connected_.load() || !session_->isConnected())
        return Error(QStringLiteral("Not connected"));

    QFile localFile(localPath);
    if (!localFile.open(QIODevice::ReadOnly))
        return Error(QStringLiteral("Failed to open local file: %1").arg(localFile.errorString()));

    const FileSize totalBytes = localFile.size();
    int mode = 0644;
    if (options.preservePermissions) {
        mode = qtPermissionsToPosix(localFile.permissions());
    }

    LIBSSH2_CHANNEL* channel = libssh2_scp_send64(session_->session(),
                                                  remotePath.toUtf8().constData(),
                                                  mode,
                                                  static_cast<libssh2_int64_t>(totalBytes),
                                                  0, 0);
    if (!channel) {
        localFile.close();
        return Error(QStringLiteral("Failed to initiate SCP send: %1").arg(session_->lastError()));
    }

    FileSize transferredBytes = 0;
    std::vector<char> buffer(static_cast<size_t>(options.validatedBufferSize()));

    while (!localFile.atEnd()) {
        if ((cancel && cancel->load()) || disconnecting_.load()) {
            localFile.close();
            libssh2_channel_free(channel);
            return Error(QStringLiteral("Transfer cancelled"));
        }

        const qint64 bytesRead = localFile.read(buffer.data(), static_cast<qint64>(buffer.size()));
        if (bytesRead < 0) {
            localFile.close();
            libssh2_channel_free(channel);
            return Error(QStringLiteral("Read error: %1").arg(localFile.errorString()));
        }
        if (bytesRead == 0)
            break;

        qint64 totalWritten = 0;
        while (totalWritten < bytesRead) {
            const ssize_t bytesWritten = libssh2_channel_write(
                channel, buffer.data() + totalWritten, static_cast<size_t>(bytesRead - totalWritten));
            if (bytesWritten < 0) {
                localFile.close();
                libssh2_channel_free(channel);
                return Error(QStringLiteral("Write error: %1").arg(session_->lastError()));
            }
            totalWritten += static_cast<qint64>(bytesWritten);
        }

        transferredBytes += bytesRead;
        if (progress)
            progress(transferredBytes, totalBytes);
    }

    localFile.close();

    const int eofRc = libssh2_channel_send_eof(channel);
    const int waitEofRc = (eofRc == 0) ? libssh2_channel_wait_eof(channel) : eofRc;
    const int waitCloseRc = (waitEofRc == 0) ? libssh2_channel_wait_closed(channel) : waitEofRc;
    const int exitStatus = libssh2_channel_get_exit_status(channel);
    libssh2_channel_free(channel);

    if (waitCloseRc != 0 || exitStatus != 0)
        return Error(QStringLiteral("SCP upload failed on remote end (status %1)").arg(exitStatus));

    return Ok();
}

Result<void> ScpHandler::setPermissions(const QString& path, const Permissions& perms) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));

    const QString command = QStringLiteral("chmod %1 -- %2")
        .arg(perms.toOctal(), 3, 8, QChar('0'))
        .arg(escapeShellArg(path));
    auto result = executeCommandLocked(command);
    if (!result)
        return result.error();
    return Ok();
}

Result<void> ScpHandler::setModifiedTime(const QString& path, const QDateTime& time) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));
    if (!time.isValid())
        return Error(QStringLiteral("Invalid timestamp"));

    const QString timestamp = time.toString(QStringLiteral("yyyyMMddHHmm.ss"));
    const QString command = QStringLiteral("touch -t %1 -- %2").arg(timestamp, escapeShellArg(path));
    auto result = executeCommandLocked(command);
    if (!result)
        return result.error();
    return Ok();
}

Result<void> ScpHandler::setOwner(const QString& path, const QString& owner, const QString& group) {
    std::lock_guard lock(mutex_);
    if (!connected_.load())
        return Error(QStringLiteral("Not connected"));
    if (owner.isEmpty() && group.isEmpty())
        return Ok();
    if (!isValidOwnerToken(owner) || !isValidOwnerToken(group))
        return Error(QStringLiteral("Invalid owner or group name"));

    QString ownerGroup = owner;
    if (!group.isEmpty())
        ownerGroup += QLatin1Char(':') + group;

    const QString command = QStringLiteral("chown -- %1 %2")
        .arg(escapeShellArg(ownerGroup), escapeShellArg(path));
    auto result = executeCommandLocked(command);
    if (!result)
        return Error(QStringLiteral("Failed to change ownership: %1").arg(result.error().message));
    return Ok();
}

Result<void> ScpHandler::changeDirectory(const QString& path) {
    QString newDir;
    {
        std::lock_guard lock(mutex_);
        if (!connected_.load())
            return Error(QStringLiteral("Not connected"));

        const QString command = QStringLiteral("cd -- %1 && pwd").arg(escapeShellArg(path));
        auto result = executeCommandLocked(command);
        if (!result)
            return result.error();

        newDir = result.value().trimmed();
        if (newDir.isEmpty())
            return Error(QStringLiteral("Failed to change directory"));

        std::lock_guard metaLock(metaMutex_);
        currentPath_ = newDir;
    }

    emitDirectoryChanged(newDir);
    return Ok();
}

} // namespace cove
