#include "FtpHandler.hpp"
#include "CurlInit.hpp"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <algorithm>

namespace cove {

namespace {

constexpr size_t kMaxListingBytes = 16 * 1024 * 1024;

struct FtpTransferContext {
    QFile* file = nullptr;
    ProgressCallback progressCallback;
    CancelToken* cancelToken = nullptr;
    std::atomic<bool>* disconnecting = nullptr;
    FileSize resumeOffset = 0;
    FileSize totalBytes = 0;
    FileSize transferredBytes = 0;
    std::string* buffer = nullptr;
    bool bufferOverflow = false;
};

bool hasControlChars(const QString& s) {
    for (QChar ch : s) {
        ushort u = ch.unicode();
        if (u == '\r' || u == '\n' || u == '\0') {
            return true;
        }
    }
    return false;
}

QString encodeFtpPath(const QString& path) {
    QString normalized = path.isEmpty() ? QStringLiteral("/") : path;
    if (!normalized.startsWith('/')) {
        normalized.prepend('/');
    }
    QStringList segments = normalized.split('/');
    for (QString& seg : segments) {
        if (!seg.isEmpty()) {
            seg = QString::fromLatin1(seg.toUtf8().toPercentEncoding("-._~"));
        }
    }
    return segments.join('/');
}

QString normalizeRemotePath(const QString& path, const QString& fallback) {
    QString result = path.isEmpty() ? fallback : path;
    if (result.isEmpty()) {
        return QStringLiteral("/");
    }
    if (!result.startsWith('/')) {
        result.prepend('/');
    }
    while (result.size() > 1 && result.endsWith('/')) {
        result.chop(1);
    }
    return result;
}

size_t discardWriteCallback(char* /*ptr*/, size_t size, size_t nmemb, void* /*userdata*/) {
    return size * nmemb;
}

struct FtpCurlGuard {
    CURL* curl;
    std::atomic<bool>* disconnecting;
    curl_xferinfo_callback abortCb;
    struct curl_slist* quoteList = nullptr;

    FtpCurlGuard(CURL* c, std::atomic<bool>* disc, curl_xferinfo_callback cb)
        : curl(c), disconnecting(disc), abortCb(cb) {}

    ~FtpCurlGuard() {
        if (!curl) return;
        curl_easy_setopt(curl, CURLOPT_QUOTE, nullptr);
        curl_easy_setopt(curl, CURLOPT_POSTQUOTE, nullptr);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discardWriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, nullptr);
        curl_easy_setopt(curl, CURLOPT_READFUNCTION, nullptr);
        curl_easy_setopt(curl, CURLOPT_READDATA, nullptr);
        curl_easy_setopt(curl, CURLOPT_NOBODY, 0L);
        curl_easy_setopt(curl, CURLOPT_UPLOAD, 0L);
        curl_easy_setopt(curl, CURLOPT_APPEND, 0L);
        curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, static_cast<curl_off_t>(0));
        curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE, static_cast<curl_off_t>(-1));
        curl_easy_setopt(curl, CURLOPT_DIRLISTONLY, 0L);
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, nullptr);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, abortCb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, disconnecting);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        if (quoteList) {
            curl_slist_free_all(quoteList);
        }
    }
};

} // namespace

FtpHandler::FtpHandler(QObject* parent)
    : IProtocolHandler(parent)
    , connectionId_(QUuid::createUuid())
{
    ensureCurlInitialized();
}

FtpHandler::~FtpHandler() {
    disconnect();
}

Result<bool> FtpHandler::connect(const ConnectionParams& params) {
    {
        std::lock_guard lock(mutex_);

        if (connected_.load()) {
            cleanupLocked();
        }

        disconnecting_.store(false);
        params_ = params;
        curl_ = curl_easy_init();
        if (!curl_) {
            return Error(QStringLiteral("Failed to initialize CURL"));
        }

        setupCurl(curl_);

        FtpCurlGuard guard(curl_, &disconnecting_, abortCheckCallback);
        QByteArray testUrl = buildUrl(QStringLiteral("/")).toUtf8();
        curl_easy_setopt(curl_, CURLOPT_URL, testUrl.constData());
        curl_easy_setopt(curl_, CURLOPT_NOBODY, 1L);
        curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, discardWriteCallback);
        curl_easy_setopt(curl_, CURLOPT_WRITEDATA, nullptr);

        CURLcode res = curl_easy_perform(curl_);
        if (res != CURLE_OK) {
            QString errorMsg = QString::fromUtf8(curl_easy_strerror(res));
            cleanupLocked();
            return Error(QStringLiteral("Connection failed: %1").arg(errorMsg));
        }

        QString initialPath = normalizeRemotePath(params_.remotePath, QStringLiteral("/"));
        {
            std::lock_guard metaLock(metaMutex_);
            currentPath_ = initialPath;
            homePath_ = initialPath;
            serverInfo_ = QStringLiteral("%1:%2").arg(params_.host).arg(params_.port);
        }
        connected_.store(true);
    }

    emitConnected();
    return true;
}

void FtpHandler::disconnect() {
    bool expected = false;
    if (!disconnecting_.compare_exchange_strong(expected, true)) {
        return;
    }

    bool wasConnected = false;
    {
        std::lock_guard lock(mutex_);
        wasConnected = connected_.load();
        cleanupLocked();
    }

    if (wasConnected) {
        emitDisconnected();
    }
}

void FtpHandler::cleanupLocked() {
    if (curl_) {
        curl_easy_cleanup(curl_);
        curl_ = nullptr;
    }
    connected_.store(false);
}

bool FtpHandler::isConnected() const {
    return connected_.load();
}

QString FtpHandler::currentPath() const {
    std::lock_guard lock(metaMutex_);
    return currentPath_;
}

QString FtpHandler::homePath() const {
    std::lock_guard lock(metaMutex_);
    return homePath_;
}

QString FtpHandler::serverInfo() const {
    std::lock_guard lock(metaMutex_);
    return serverInfo_;
}

void FtpHandler::setupCurl(CURL* curl) {
    const long timeoutSec = params_.timeout > 0 ? static_cast<long>(params_.timeout) : 30L;

    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    if (!params_.username.isEmpty()) {
        QByteArray user = params_.username.toUtf8();
        curl_easy_setopt(curl, CURLOPT_USERNAME, user.constData());
    }
    if (!params_.password.isEmpty()) {
        QByteArray pass = params_.password.toUtf8();
        curl_easy_setopt(curl, CURLOPT_PASSWORD, pass.constData());
    }

    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, timeoutSec);
    curl_easy_setopt(curl, CURLOPT_FTP_RESPONSE_TIMEOUT, timeoutSec);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, timeoutSec);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discardWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, nullptr);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, abortCheckCallback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &disconnecting_);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);

    if (params_.passiveMode) {
        curl_easy_setopt(curl, CURLOPT_FTP_USE_EPSV, 1L);
    } else {
        curl_easy_setopt(curl, CURLOPT_FTP_USE_EPSV, 0L);
        curl_easy_setopt(curl, CURLOPT_FTPPORT, "-");
    }

    if (useTls()) {
        curl_easy_setopt(curl, CURLOPT_USE_SSL, CURLUSESSL_ALL);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    }
}

QString FtpHandler::buildUrl(const QString& path) const {
    // Port 990 uses implicit FTPS (ftps://); other FTPS ports use explicit TLS (ftp:// + CURLUSESSL_ALL)
    const bool implicitTls = useTls() && params_.port == 990;
    const QString scheme = implicitTls ? QStringLiteral("ftps") : QStringLiteral("ftp");

    QString host = params_.host;
    if (host.contains(':') && !host.startsWith('[')) {
        host = QStringLiteral("[%1]").arg(host);
    }

    QString url = QStringLiteral("%1://%2").arg(scheme, host);
    const int schemeDefaultPort = implicitTls ? 990 : 21;
    if (params_.port > 0 && params_.port != schemeDefaultPort) {
        url += QStringLiteral(":%1").arg(params_.port);
    }

    url += encodeFtpPath(path);
    return url;
}

Result<std::vector<FileItem>> FtpHandler::listDirectory(const QString& path,
                                                         const ListOptions& options) {
    std::lock_guard lock(mutex_);
    return listDirectoryLocked(path, options);
}

Result<std::vector<FileItem>> FtpHandler::listDirectoryLocked(const QString& path,
                                                               const ListOptions& options) {
    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    QString targetPath = normalizeRemotePath(path, currentPath());
    std::string buffer;
    FtpTransferContext ctx;
    ctx.buffer = &buffer;
    ctx.disconnecting = &disconnecting_;

    FtpCurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    QString url = buildUrl(targetPath);
    if (!url.endsWith('/')) {
        url += '/';
    }
    QByteArray urlBytes = url.toUtf8();

    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl_, CURLOPT_DIRLISTONLY, 0L);

    CURLcode res = curl_easy_perform(curl_);

    if (ctx.bufferOverflow) {
        return Error(QStringLiteral("Directory listing exceeded maximum allowed size"));
    }
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Failed to list directory: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    QString listing = QString::fromUtf8(buffer.data(), static_cast<qsizetype>(buffer.size()));
    return parseDirectoryListing(listing, targetPath, options);
}

std::vector<FileItem> FtpHandler::parseDirectoryListing(const QString& listing,
                                                         const QString& path,
                                                         const ListOptions& options) const {
    std::vector<FileItem> items;

    static const QRegularExpression unixRe(
        QStringLiteral(R"(^([d\-lbcp])([rwxstST\-]{9})[+@.]?\s+\d+\s+(\S+)\s+(\S+)\s+(\d+)\s+(\w+\s+\d+\s+[\d:]+)\s+(.+)$)")
    );

    QRegularExpression filterRe;
    if (!options.filter.isEmpty()) {
        filterRe = QRegularExpression(
            QRegularExpression::wildcardToRegularExpression(options.filter),
            QRegularExpression::CaseInsensitiveOption);
    }

    const QStringList lines = listing.split('\n', Qt::SkipEmptyParts);

    for (const QString& line : lines) {
        QString trimmedLine = line.trimmed();
        if (trimmedLine.isEmpty()) continue;

        QRegularExpressionMatch match = unixRe.match(trimmedLine);
        if (!match.hasMatch()) continue;

        FileItem item;
        QString typeChar = match.captured(1);
        if (typeChar == QLatin1String("d")) {
            item.setType(FileType::Directory);
        } else if (typeChar == QLatin1String("l")) {
            item.setType(FileType::Symlink);
        } else {
            item.setType(FileType::File);
        }

        QString permsStr = match.captured(2);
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
        item.setSize(std::max<FileSize>(0, match.captured(5).toLongLong()));

        const QString dateStr = match.captured(6).simplified();
        const QLocale cLoc = QLocale::c();
        QDateTime dt;
        if (dateStr.contains(QLatin1Char(':'))) {
            const int curYear = QDate::currentDate().year();
            dt = cLoc.toDateTime(QStringLiteral("%1 %2").arg(dateStr, QString::number(curYear)),
                                 QStringLiteral("MMM d HH:mm yyyy"));
            if (dt.isValid() && dt > QDateTime::currentDateTime().addDays(1)) {
                dt = dt.addYears(-1);
            }
        } else {
            dt = cLoc.toDateTime(dateStr, QStringLiteral("MMM d yyyy"));
        }
        if (dt.isValid()) {
            item.setModifiedTime(dt);
        }

        QString name = match.captured(7);
        if (item.type() == FileType::Symlink) {
            qsizetype arrowPos = name.indexOf(QStringLiteral(" -> "));
            if (arrowPos > 0) {
                item.setLinkTarget(name.mid(arrowPos + 4));
                name = name.left(arrowPos);
            }
        }

        if (name == QLatin1String(".") || name == QLatin1String("..")) continue;
        if (!options.includeHidden && name.startsWith(QLatin1Char('.'))) continue;
        if (!options.filter.isEmpty() && !filterRe.match(name).hasMatch()) continue;

        item.setName(name);
        QString itemPath = path;
        if (!itemPath.endsWith(QLatin1Char('/'))) itemPath += QLatin1Char('/');
        itemPath += name;
        item.setPath(itemPath);

        items.push_back(std::move(item));
    }

    std::sort(items.begin(), items.end());
    return items;
}

Result<void> FtpHandler::createDirectory(const QString& path) {
    if (hasControlChars(path)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::lock_guard lock(mutex_);
    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    FtpCurlGuard guard(curl_, &disconnecting_, abortCheckCallback);
    QByteArray rootUrl = buildUrl(QStringLiteral("/")).toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, rootUrl.constData());

    QByteArray mkdCmd = (QStringLiteral("MKD ") + path).toUtf8();
    guard.quoteList = curl_slist_append(guard.quoteList, mkdCmd.constData());

    curl_easy_setopt(curl_, CURLOPT_QUOTE, guard.quoteList);
    curl_easy_setopt(curl_, CURLOPT_NOBODY, 1L);

    CURLcode res = curl_easy_perform(curl_);
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Failed to create directory: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    return Ok();
}

Result<void> FtpHandler::removeDirectory(const QString& path) {
    if (hasControlChars(path)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::lock_guard lock(mutex_);
    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    FtpCurlGuard guard(curl_, &disconnecting_, abortCheckCallback);
    QByteArray rootUrl = buildUrl(QStringLiteral("/")).toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, rootUrl.constData());

    QByteArray rmdCmd = (QStringLiteral("RMD ") + path).toUtf8();
    guard.quoteList = curl_slist_append(guard.quoteList, rmdCmd.constData());

    curl_easy_setopt(curl_, CURLOPT_QUOTE, guard.quoteList);
    curl_easy_setopt(curl_, CURLOPT_NOBODY, 1L);

    CURLcode res = curl_easy_perform(curl_);
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Failed to remove directory: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    return Ok();
}

Result<void> FtpHandler::deleteFile(const QString& path) {
    if (hasControlChars(path)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::lock_guard lock(mutex_);
    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    FtpCurlGuard guard(curl_, &disconnecting_, abortCheckCallback);
    QByteArray rootUrl = buildUrl(QStringLiteral("/")).toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, rootUrl.constData());

    QByteArray deleCmd = (QStringLiteral("DELE ") + path).toUtf8();
    guard.quoteList = curl_slist_append(guard.quoteList, deleCmd.constData());

    curl_easy_setopt(curl_, CURLOPT_QUOTE, guard.quoteList);
    curl_easy_setopt(curl_, CURLOPT_NOBODY, 1L);

    CURLcode res = curl_easy_perform(curl_);
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Failed to delete file: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    return Ok();
}

Result<void> FtpHandler::rename(const QString& oldPath, const QString& newPath) {
    if (hasControlChars(oldPath) || hasControlChars(newPath)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::lock_guard lock(mutex_);
    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    FtpCurlGuard guard(curl_, &disconnecting_, abortCheckCallback);
    QByteArray rootUrl = buildUrl(QStringLiteral("/")).toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, rootUrl.constData());

    QByteArray rnfrCmd = (QStringLiteral("RNFR ") + oldPath).toUtf8();
    QByteArray rntoCmd = (QStringLiteral("RNTO ") + newPath).toUtf8();
    guard.quoteList = curl_slist_append(guard.quoteList, rnfrCmd.constData());
    guard.quoteList = curl_slist_append(guard.quoteList, rntoCmd.constData());

    curl_easy_setopt(curl_, CURLOPT_QUOTE, guard.quoteList);
    curl_easy_setopt(curl_, CURLOPT_NOBODY, 1L);

    CURLcode res = curl_easy_perform(curl_);
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Failed to rename: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    return Ok();
}

Result<FileItem> FtpHandler::stat(const QString& path) {
    std::lock_guard lock(mutex_);
    return statLocked(path, nullptr);
}

Result<FileItem> FtpHandler::statLocked(const QString& path, bool* notFound) {
    if (notFound) *notFound = false;

    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    QString normalized = normalizeRemotePath(path, currentPath());
    if (normalized == QLatin1String("/")) {
        FileItem root;
        root.setName(QStringLiteral("/"));
        root.setPath(QStringLiteral("/"));
        root.setType(FileType::Directory);
        return root;
    }

    QString parent = normalized.section(QLatin1Char('/'), 0, -2);
    if (parent.isEmpty()) {
        parent = QStringLiteral("/");
    }

    ListOptions opts;
    opts.includeHidden = true;
    auto result = listDirectoryLocked(parent, opts);
    if (!result) {
        return result.error();
    }

    QString fileName = normalized.section(QLatin1Char('/'), -1);
    for (const auto& item : result.value()) {
        if (item.name() == fileName) {
            return item;
        }
    }

    if (notFound) *notFound = true;
    return Error(QStringLiteral("File not found: %1").arg(normalized));
}

Result<bool> FtpHandler::exists(const QString& path) {
    std::lock_guard lock(mutex_);
    bool notFound = false;
    auto result = statLocked(path, &notFound);
    if (result.isOk()) {
        return true;
    }
    if (notFound) {
        return false;
    }
    return result.error();
}

Result<void> FtpHandler::download(const QString& remotePath,
                                   const QString& localPath,
                                   const TransferOptions& options,
                                   ProgressCallback progress,
                                   CancelToken* cancel) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    if (options.resumeOffset < 0) {
        return Error(QStringLiteral("Invalid negative resume offset"));
    }

    if (!options.overwrite && options.resumeOffset == 0 && QFileInfo::exists(localPath)) {
        return Error(QStringLiteral("Local file already exists: %1").arg(localPath));
    }

    QFile file(localPath);
    if (options.resumeOffset > 0) {
        if (!file.open(QIODevice::ReadWrite)) {
            return Error(QStringLiteral("Failed to open local file for resume: %1")
                         .arg(file.errorString()));
        }
        if (options.resumeOffset > file.size()) {
            return Error(QStringLiteral("Resume offset exceeds local file size"));
        }
        if (!file.resize(options.resumeOffset) || !file.seek(options.resumeOffset)) {
            return Error(QStringLiteral("Failed to seek local file for resume: %1")
                         .arg(file.errorString()));
        }
    } else {
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return Error(QStringLiteral("Failed to open local file: %1").arg(file.errorString()));
        }
    }

    FtpCurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    FtpTransferContext ctx;
    ctx.file = &file;
    ctx.progressCallback = progress;
    ctx.cancelToken = cancel;
    ctx.disconnecting = &disconnecting_;
    ctx.resumeOffset = options.resumeOffset;
    ctx.transferredBytes = options.resumeOffset;

    QByteArray urlBytes = buildUrl(remotePath).toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &ctx);

    if (options.resumeOffset > 0) {
        curl_easy_setopt(curl_, CURLOPT_RESUME_FROM_LARGE,
                        static_cast<curl_off_t>(options.resumeOffset));
    }

    curl_easy_setopt(curl_, CURLOPT_XFERINFOFUNCTION, progressCallback);
    curl_easy_setopt(curl_, CURLOPT_XFERINFODATA, &ctx);
    curl_easy_setopt(curl_, CURLOPT_NOPROGRESS, 0L);

    CURLcode res = curl_easy_perform(curl_);
    file.close();

    if (res != CURLE_OK) {
        if ((cancel && cancel->load()) || disconnecting_.load()) {
            return Error(QStringLiteral("Transfer cancelled"));
        }
        return Error(QStringLiteral("Download failed: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    return Ok();
}

Result<void> FtpHandler::upload(const QString& localPath,
                                 const QString& remotePath,
                                 const TransferOptions& options,
                                 ProgressCallback progress,
                                 CancelToken* cancel) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    if (options.resumeOffset < 0) {
        return Error(QStringLiteral("Invalid negative resume offset"));
    }

    QFile file(localPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return Error(QStringLiteral("Failed to open local file: %1").arg(file.errorString()));
    }

    const FileSize totalSize = file.size();
    if (options.resumeOffset > totalSize) {
        return Error(QStringLiteral("Resume offset exceeds local file size"));
    }

    if (options.resumeOffset > 0 && !file.seek(options.resumeOffset)) {
        return Error(QStringLiteral("Failed to seek local file: %1").arg(file.errorString()));
    }

    FtpCurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    FtpTransferContext ctx;
    ctx.file = &file;
    ctx.totalBytes = totalSize;
    ctx.resumeOffset = options.resumeOffset;
    ctx.transferredBytes = options.resumeOffset;
    ctx.progressCallback = progress;
    ctx.cancelToken = cancel;
    ctx.disconnecting = &disconnecting_;

    QByteArray urlBytes = buildUrl(remotePath).toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_UPLOAD, 1L);
    curl_easy_setopt(curl_, CURLOPT_READFUNCTION, readCallback);
    curl_easy_setopt(curl_, CURLOPT_READDATA, &ctx);
    curl_easy_setopt(curl_, CURLOPT_INFILESIZE_LARGE,
                    static_cast<curl_off_t>(totalSize - options.resumeOffset));

    if (options.resumeOffset > 0) {
        curl_easy_setopt(curl_, CURLOPT_APPEND, 1L);
    }

    curl_easy_setopt(curl_, CURLOPT_XFERINFOFUNCTION, progressCallback);
    curl_easy_setopt(curl_, CURLOPT_XFERINFODATA, &ctx);
    curl_easy_setopt(curl_, CURLOPT_NOPROGRESS, 0L);

    CURLcode res = curl_easy_perform(curl_);
    file.close();

    if (res != CURLE_OK) {
        if ((cancel && cancel->load()) || disconnecting_.load()) {
            return Error(QStringLiteral("Transfer cancelled"));
        }
        return Error(QStringLiteral("Upload failed: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    return Ok();
}

Result<void> FtpHandler::setPermissions(const QString& path, const Permissions& perms) {
    if (hasControlChars(path)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::lock_guard lock(mutex_);
    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    FtpCurlGuard guard(curl_, &disconnecting_, abortCheckCallback);
    QByteArray rootUrl = buildUrl(QStringLiteral("/")).toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, rootUrl.constData());

    QByteArray chmodCmd = QStringLiteral("SITE CHMOD %1 %2")
        .arg(perms.toOctal(), 3, 8, QLatin1Char('0'))
        .arg(path)
        .toUtf8();
    guard.quoteList = curl_slist_append(guard.quoteList, chmodCmd.constData());

    curl_easy_setopt(curl_, CURLOPT_QUOTE, guard.quoteList);
    curl_easy_setopt(curl_, CURLOPT_NOBODY, 1L);

    CURLcode res = curl_easy_perform(curl_);
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Failed to set permissions: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    return Ok();
}

Result<void> FtpHandler::setModifiedTime(const QString& /*path*/, const QDateTime& /*time*/) {
    return Error(QStringLiteral("Setting modified time not supported by FTP"));
}

Result<void> FtpHandler::changeDirectory(const QString& path) {
    QString targetPath;
    {
        std::lock_guard lock(mutex_);
        if (!connected_.load() || !curl_) {
            return Error(QStringLiteral("Not connected"));
        }

        targetPath = normalizeRemotePath(path, currentPath());
        auto result = listDirectoryLocked(targetPath, {});
        if (!result) {
            return result.error();
        }

        std::lock_guard metaLock(metaMutex_);
        currentPath_ = targetPath;
    }

    emitDirectoryChanged(targetPath);
    return Ok();
}

size_t FtpHandler::writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<FtpTransferContext*>(userdata);
    size_t totalSize = size * nmemb;

    if (!ctx) return totalSize;
    if ((ctx->cancelToken && ctx->cancelToken->load()) ||
        (ctx->disconnecting && ctx->disconnecting->load())) {
        return 0;
    }

    if (ctx->file) {
        qint64 written = ctx->file->write(ptr, static_cast<qint64>(totalSize));
        if (written < 0) return 0;
        ctx->transferredBytes += written;
        return static_cast<size_t>(written);
    } else if (ctx->buffer) {
        if (ctx->buffer->size() + totalSize > kMaxListingBytes) {
            ctx->bufferOverflow = true;
            return 0;
        }
        ctx->buffer->append(ptr, totalSize);
        return totalSize;
    }

    return totalSize;
}

size_t FtpHandler::readCallback(char* buffer, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<FtpTransferContext*>(userdata);
    size_t maxSize = size * nmemb;

    if (!ctx) return 0;
    if ((ctx->cancelToken && ctx->cancelToken->load()) ||
        (ctx->disconnecting && ctx->disconnecting->load())) {
        return CURL_READFUNC_ABORT;
    }

    if (ctx->file) {
        qint64 bytesRead = ctx->file->read(buffer, static_cast<qint64>(maxSize));
        if (bytesRead < 0) return CURL_READFUNC_ABORT;
        ctx->transferredBytes += bytesRead;
        return static_cast<size_t>(bytesRead);
    }

    return 0;
}

int FtpHandler::progressCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow,
                                  curl_off_t ultotal, curl_off_t ulnow) {
    auto* ctx = static_cast<FtpTransferContext*>(clientp);
    if (!ctx) return 0;

    if ((ctx->cancelToken && ctx->cancelToken->load()) ||
        (ctx->disconnecting && ctx->disconnecting->load())) {
        return 1;
    }

    if (ctx->progressCallback) {
        if (dltotal > 0) {
            ctx->progressCallback(ctx->resumeOffset + static_cast<FileSize>(dlnow),
                                  ctx->resumeOffset + static_cast<FileSize>(dltotal));
        } else if (ultotal > 0) {
            ctx->progressCallback(ctx->resumeOffset + static_cast<FileSize>(ulnow),
                                  ctx->resumeOffset + static_cast<FileSize>(ultotal));
        }
    }

    return 0;
}

int FtpHandler::abortCheckCallback(void* clientp, curl_off_t, curl_off_t,
                                    curl_off_t, curl_off_t) {
    auto* flag = static_cast<std::atomic<bool>*>(clientp);
    return (flag && flag->load()) ? 1 : 0;
}

} // namespace cove
