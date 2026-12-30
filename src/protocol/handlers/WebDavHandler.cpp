#include "WebDavHandler.hpp"
#include "core/utils/MimeType.hpp"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <neon/ne_alloc.h>
#include <neon/ne_auth.h>
#include <neon/ne_basic.h>
#include <neon/ne_uri.h>
#include <neon/ne_utils.h>
#include <neon/ne_xml.h>
#include <algorithm>
#include <cstring>
#include <string>

namespace cove {

namespace {

void initNeon() {
    static std::once_flag neonInitFlag;
    std::call_once(neonInitFlag, []() {
        ne_sock_init();
    });
}

constexpr int kStateResourceType = NE_PROPS_STATE_TOP + 1;
constexpr int kStateCollection = NE_PROPS_STATE_TOP + 2;

struct PropPrivate {
    bool isCollection = false;
};

struct PropfindContext {
    std::vector<FileItem>* items = nullptr;
    QString basePathNormalized;
    const ListOptions* options = nullptr;
    bool skipSelf = false;
    QRegularExpression filterRe;
};

struct UploadProviderContext {
    QFile* file = nullptr;
    ne_session* session = nullptr;
    ProgressCallback progressCallback;
    CancelToken* cancelToken = nullptr;
    std::atomic<bool>* disconnecting = nullptr;
    FileSize totalBytes = 0;
    FileSize uploadedBytes = 0;
    bool cancelled = false;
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

std::string escapeNeonPath(const QString& path) {
    QByteArray utf8 = path.toUtf8();
    char* escaped = ne_path_escape(utf8.constData());
    if (!escaped) {
        return {};
    }
    std::string result(escaped);
    ne_free(escaped);
    return result;
}

QString unescapeNeonPath(const char* escapedPath) {
    if (!escapedPath) {
        return {};
    }
    char* unescaped = ne_path_unescape(escapedPath);
    if (!unescaped) {
        return QString::fromUtf8(escapedPath);
    }
    QString result = QString::fromUtf8(unescaped);
    ne_free(unescaped);
    return result;
}

QString normalizePath(const QString& path) {
    QString normalized = path.isEmpty() ? QStringLiteral("/") : path;
    if (!normalized.startsWith(QLatin1Char('/'))) {
        normalized.prepend(QLatin1Char('/'));
    }
    while (normalized.size() > 1 && normalized.endsWith(QLatin1Char('/'))) {
        normalized.chop(1);
    }
    return normalized;
}

void* createPropPrivate(void* /*userdata*/, const ne_uri* /*uri*/) {
    return new PropPrivate();
}

void destroyPropPrivate(void* /*userdata*/, void* priv) {
    delete static_cast<PropPrivate*>(priv);
}

int propfindXmlStartElm(void* userdata, int parent,
                        const char* nspace, const char* name,
                        const char** /*atts*/) {
    auto* pfh = static_cast<ne_propfind_handler*>(userdata);
    if (!nspace || !name) {
        return NE_XML_DECLINE;
    }

    if (parent == NE_207_STATE_PROP &&
        std::strcmp(nspace, "DAV:") == 0 &&
        std::strcmp(name, "resourcetype") == 0) {
        return kStateResourceType;
    }

    if (parent == kStateResourceType &&
        std::strcmp(nspace, "DAV:") == 0 &&
        std::strcmp(name, "collection") == 0) {
        auto* priv = static_cast<PropPrivate*>(ne_propfind_current_private(pfh));
        if (priv) {
            priv->isCollection = true;
        }
        return kStateCollection;
    }

    return NE_XML_DECLINE;
}

ssize_t uploadBodyProvider(void* userdata, char* buffer, size_t buflen) {
    auto* ctx = static_cast<UploadProviderContext*>(userdata);
    if (!ctx || !ctx->file) {
        return -1;
    }

    if ((ctx->cancelToken && ctx->cancelToken->load()) ||
        (ctx->disconnecting && ctx->disconnecting->load())) {
        ctx->cancelled = true;
        if (ctx->session) {
            ne_set_error(ctx->session, "Transfer cancelled");
        }
        return -1;
    }

    // neon calls with buflen == 0 before each transmission attempt (including auth retries)
    if (buflen == 0) {
        ctx->uploadedBytes = 0;
        if (!ctx->file->seek(0)) {
            if (ctx->session) {
                ne_set_error(ctx->session, "Failed to rewind local file");
            }
            return -1;
        }
        return 0;
    }

    qint64 n = ctx->file->read(buffer, static_cast<qint64>(buflen));
    if (n < 0) {
        if (ctx->session) {
            ne_set_error(ctx->session, "Failed to read local file");
        }
        return -1;
    }

    if (n > 0) {
        ctx->uploadedBytes += n;
        if (ctx->progressCallback) {
            ctx->progressCallback(ctx->uploadedBytes, ctx->totalBytes);
        }
    }
    return static_cast<ssize_t>(n);
}

static const ne_propname kDavProps[] = {
    { "DAV:", "resourcetype" },
    { "DAV:", "getcontentlength" },
    { "DAV:", "getlastmodified" },
    { "DAV:", "creationdate" },
    { nullptr, nullptr }
};

} // namespace

WebDavHandler::WebDavHandler(bool useHttps, QObject* parent)
    : IProtocolHandler(parent)
    , connectionId_(QUuid::createUuid())
    , useHttps_(useHttps)
{
    initNeon();
}

WebDavHandler::~WebDavHandler() {
    disconnect();
}

Result<bool> WebDavHandler::connect(const ConnectionParams& params) {
    {
        std::lock_guard lock(mutex_);

        if (connected_.load()) {
            cleanupLocked();
        }

        disconnecting_.store(false);
        params_ = params;

        const QString probePath = params.remotePath.isEmpty()
            ? QStringLiteral("/")
            : normalizePath(params.remotePath);
        if (hasControlChars(probePath)) {
            return Error(QStringLiteral("Invalid remote path: contains control characters"));
        }

        session_ = ne_session_create(useHttps_ ? "https" : "http",
                                      params.host.toUtf8().constData(),
                                      params.port);
        if (!session_) {
            return Error(QStringLiteral("Failed to create WebDAV session"));
        }

        const int timeoutSec = params.timeout > 0 ? params.timeout : 30;
        ne_set_useragent(session_, "Cove/1.0");
        ne_set_connect_timeout(session_, timeoutSec);
        ne_set_read_timeout(session_, timeoutSec);

        if (!params.username.isEmpty()) {
            ne_set_server_auth(session_, authCallback, &params_);
        }

        if (useHttps_) {
            ne_ssl_trust_default_ca(session_);
        }

        const std::string escapedProbe = escapeNeonPath(probePath);
        unsigned int caps = 0;
        int rc = ne_options2(session_, escapedProbe.c_str(), &caps);
        if (rc != NE_OK) {
            QString error = neonErrorString();
            cleanupLocked();
            return Error(QStringLiteral("Connection failed: %1").arg(error));
        }

        const char* server = ne_get_server_hostport(session_);
        {
            std::lock_guard metaLock(metaMutex_);
            currentPath_ = probePath;
            serverInfo_ = server ? QString::fromUtf8(server) : QString();
        }
        connected_.store(true);
    }

    emitConnected();
    return true;
}

void WebDavHandler::disconnect() {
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

void WebDavHandler::cleanupLocked() {
    if (session_) {
        ne_session_destroy(session_);
        session_ = nullptr;
    }
    connected_.store(false);
}

bool WebDavHandler::isConnected() const {
    return connected_.load();
}

QString WebDavHandler::currentPath() const {
    std::lock_guard lock(metaMutex_);
    return currentPath_;
}

QString WebDavHandler::serverInfo() const {
    std::lock_guard lock(metaMutex_);
    return serverInfo_;
}

int WebDavHandler::authCallback(void* userdata, const char* /*realm*/, int attempt,
                                 char* username, char* password) {
    if (attempt > 0) {
        return -1;
    }

    auto* params = static_cast<ConnectionParams*>(userdata);
    if (!params) {
        return -1;
    }

    QByteArray userBytes = params->username.toUtf8().left(NE_ABUFSIZ - 1);
    QByteArray passBytes = params->password.toUtf8().left(NE_ABUFSIZ - 1);
    std::memcpy(username, userBytes.constData(), static_cast<size_t>(userBytes.size()) + 1);
    std::memcpy(password, passBytes.constData(), static_cast<size_t>(passBytes.size()) + 1);
    return 0;
}

void WebDavHandler::propfindCallback(void* userdata, const ne_uri* uri,
                                      const ne_prop_result_set* results) {
    auto* ctx = static_cast<PropfindContext*>(userdata);
    if (!ctx || !uri || !uri->path) {
        return;
    }

    QString rawPath = unescapeNeonPath(uri->path);
    const bool hadTrailingSlash = rawPath.size() > 1 && rawPath.endsWith(QLatin1Char('/'));
    QString normalized = normalizePath(rawPath);

    if (ctx->skipSelf && normalized == ctx->basePathNormalized) {
        return;
    }

    FileItem item;
    QString name = (normalized == QLatin1String("/"))
        ? QStringLiteral("/")
        : normalized.section(QLatin1Char('/'), -1);
    item.setName(name);
    item.setPath(normalized);

    bool isCollection = false;
    if (const auto* priv = static_cast<const PropPrivate*>(ne_propset_private(results))) {
        isCollection = priv->isCollection;
    }
    if (!isCollection) {
        const char* resourceType = ne_propset_value(results, &kDavProps[0]);
        if ((resourceType && std::strstr(resourceType, "collection")) ||
            hadTrailingSlash || normalized == QLatin1String("/")) {
            isCollection = true;
        }
    }

    if (isCollection) {
        item.setType(FileType::Directory);
    } else {
        item.setType(FileType::File);
        const char* contentLength = ne_propset_value(results, &kDavProps[1]);
        if (contentLength) {
            item.setSize(std::max<FileSize>(0, QString::fromUtf8(contentLength).toLongLong()));
        }
    }

    const char* lastModified = ne_propset_value(results, &kDavProps[2]);
    if (lastModified) {
        QDateTime dt = QDateTime::fromString(QString::fromUtf8(lastModified), Qt::RFC2822Date);
        if (!dt.isValid()) {
            dt = QDateTime::fromString(QString::fromUtf8(lastModified), Qt::ISODate);
        }
        if (dt.isValid()) {
            item.setModifiedTime(dt);
        }
    }

    if (ctx->options) {
        if (!ctx->options->includeHidden && item.name().startsWith(QLatin1Char('.'))) {
            return;
        }
        if (!ctx->options->filter.isEmpty() && !ctx->filterRe.match(item.name()).hasMatch()) {
            return;
        }
    }

    ctx->items->push_back(std::move(item));
}

Result<std::vector<FileItem>> WebDavHandler::listDirectory(const QString& path,
                                                            const ListOptions& options) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    QString dirPath = buildPathLocked(path);
    if (hasControlChars(dirPath)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    QString normalizedBase = normalizePath(dirPath);
    QString requestPath = normalizedBase;
    if (!requestPath.endsWith(QLatin1Char('/'))) {
        requestPath += QLatin1Char('/');
    }

    std::string escapedPath = escapeNeonPath(requestPath);
    ne_propfind_handler* pfh = ne_propfind_create(session_, escapedPath.c_str(), NE_DEPTH_ONE);
    if (!pfh) {
        return Error(QStringLiteral("Failed to create PROPFIND handler"));
    }

    std::vector<FileItem> items;
    PropfindContext ctx;
    ctx.items = &items;
    ctx.basePathNormalized = normalizedBase;
    ctx.options = &options;
    ctx.skipSelf = true;
    if (!options.filter.isEmpty()) {
        ctx.filterRe = QRegularExpression(
            QRegularExpression::wildcardToRegularExpression(options.filter),
            QRegularExpression::CaseInsensitiveOption);
    }

    ne_propfind_set_private(pfh, createPropPrivate, destroyPropPrivate, nullptr);
    ne_xml_push_handler(ne_propfind_get_parser(pfh),
                        propfindXmlStartElm, nullptr, nullptr, pfh);

    int rc = ne_propfind_named(pfh, kDavProps, propfindCallback, &ctx);
    ne_propfind_destroy(pfh);

    if (rc != NE_OK) {
        return Error(QStringLiteral("Failed to list directory: %1").arg(neonErrorString()));
    }

    std::sort(items.begin(), items.end());
    return items;
}

Result<void> WebDavHandler::createDirectory(const QString& path) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    QString dirPath = buildPathLocked(path);
    if (hasControlChars(dirPath)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }
    if (!dirPath.endsWith(QLatin1Char('/'))) {
        dirPath += QLatin1Char('/');
    }

    std::string escaped = escapeNeonPath(dirPath);
    int rc = ne_mkcol(session_, escaped.c_str());
    if (rc != NE_OK) {
        return Error(QStringLiteral("Failed to create directory: %1").arg(neonErrorString()));
    }

    return Ok();
}

Result<void> WebDavHandler::removeDirectory(const QString& path) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    QString dirPath = buildPathLocked(path);
    if (hasControlChars(dirPath)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::string escaped = escapeNeonPath(dirPath);
    int rc = ne_delete(session_, escaped.c_str());
    if (rc != NE_OK) {
        return Error(QStringLiteral("Failed to remove directory: %1").arg(neonErrorString()));
    }

    return Ok();
}

Result<void> WebDavHandler::deleteFile(const QString& path) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    QString filePath = buildPathLocked(path);
    if (hasControlChars(filePath)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::string escaped = escapeNeonPath(filePath);
    int rc = ne_delete(session_, escaped.c_str());
    if (rc != NE_OK) {
        return Error(QStringLiteral("Failed to delete file: %1").arg(neonErrorString()));
    }

    return Ok();
}

Result<void> WebDavHandler::rename(const QString& oldPath, const QString& newPath) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    QString srcPath = buildPathLocked(oldPath);
    QString dstPath = buildPathLocked(newPath);
    if (hasControlChars(srcPath) || hasControlChars(dstPath)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::string escapedSrc = escapeNeonPath(srcPath);
    std::string escapedDst = escapeNeonPath(dstPath);

    int rc = ne_move(session_, 0, escapedSrc.c_str(), escapedDst.c_str());
    if (rc != NE_OK) {
        return Error(QStringLiteral("Failed to rename: %1").arg(neonErrorString()));
    }

    return Ok();
}

Result<FileItem> WebDavHandler::stat(const QString& path) {
    std::lock_guard lock(mutex_);
    return statLocked(path, nullptr);
}

Result<FileItem> WebDavHandler::statLocked(const QString& path, bool* notFound) {
    if (notFound) *notFound = false;

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    QString filePath = buildPathLocked(path);
    if (hasControlChars(filePath)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::string escapedPath = escapeNeonPath(filePath);
    ne_propfind_handler* pfh = ne_propfind_create(session_, escapedPath.c_str(), NE_DEPTH_ZERO);
    if (!pfh) {
        return Error(QStringLiteral("Failed to create PROPFIND handler"));
    }

    ListOptions options;
    options.includeHidden = true;

    std::vector<FileItem> items;
    PropfindContext ctx;
    ctx.items = &items;
    ctx.basePathNormalized = normalizePath(filePath);
    ctx.options = &options;
    ctx.skipSelf = false;

    ne_propfind_set_private(pfh, createPropPrivate, destroyPropPrivate, nullptr);
    ne_xml_push_handler(ne_propfind_get_parser(pfh),
                        propfindXmlStartElm, nullptr, nullptr, pfh);

    int rc = ne_propfind_named(pfh, kDavProps, propfindCallback, &ctx);
    const ne_status* st = ne_get_status(ne_propfind_get_request(pfh));
    int httpCode = st ? st->code : 0;
    ne_propfind_destroy(pfh);

    if (rc != NE_OK || items.empty()) {
        if (httpCode == 404) {
            if (notFound) *notFound = true;
            return Error(QStringLiteral("File not found: %1").arg(filePath));
        }
        return Error(QStringLiteral("Failed to stat %1: %2").arg(filePath, neonErrorString()));
    }

    return items[0];
}

Result<bool> WebDavHandler::exists(const QString& path) {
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

Result<void> WebDavHandler::download(const QString& remotePath,
                                      const QString& localPath,
                                      const TransferOptions& options,
                                      ProgressCallback progress,
                                      CancelToken* cancel) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    if (options.resumeOffset < 0) {
        return Error(QStringLiteral("Invalid negative resume offset"));
    }

    if (!options.overwrite && options.resumeOffset == 0 && QFileInfo::exists(localPath)) {
        return Error(QStringLiteral("Local file already exists: %1").arg(localPath));
    }

    if (options.resumeOffset > 0) {
        QFileInfo existingInfo(localPath);
        if (!existingInfo.exists() || options.resumeOffset > existingInfo.size()) {
            return Error(QStringLiteral("Resume offset exceeds local file size"));
        }
    }

    QString srcPath = buildPathLocked(remotePath);
    if (hasControlChars(srcPath)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::string escapedSrc = escapeNeonPath(srcPath);
    ne_request* req = ne_request_create(session_, "GET", escapedSrc.c_str());
    if (!req) {
        return Error(QStringLiteral("Failed to create WebDAV GET request"));
    }

    if (options.resumeOffset > 0) {
        QByteArray rangeHdr = QStringLiteral("bytes=%1-").arg(options.resumeOffset).toLatin1();
        ne_add_request_header(req, "Range", rangeHdr.constData());
    }

    int ret = NE_RETRY;
    QFile file(localPath);
    bool cancelled = false;
    QString ioError;

    do {
        ret = ne_begin_request(req);
        if (ret != NE_OK) {
            break;
        }

        const ne_status* st = ne_get_status(req);
        if (!st) {
            ret = NE_ERROR;
            break;
        }

        // Only stream response body to disk for final 2xx (and 206 when resuming)
        const bool statusOk = options.resumeOffset > 0
            ? (st->code == 206)
            : (st->klass == 2);

        if (statusOk) {
            if (file.isOpen()) {
                file.close();
            }
            if (options.resumeOffset > 0) {
                if (!file.open(QIODevice::ReadWrite) ||
                    !file.resize(options.resumeOffset) ||
                    !file.seek(options.resumeOffset)) {
                    ioError = QStringLiteral("Failed to open local file for resume: %1")
                              .arg(file.errorString());
                    ne_discard_response(req);
                    ret = NE_ERROR;
                    break;
                }
            } else {
                if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    ioError = QStringLiteral("Failed to open local file: %1")
                              .arg(file.errorString());
                    ne_discard_response(req);
                    ret = NE_ERROR;
                    break;
                }
            }

            FileSize contentLen = 0;
            if (const char* clHdr = ne_get_response_header(req, "Content-Length")) {
                bool ok = false;
                qint64 parsed = QString::fromLatin1(clHdr).toLongLong(&ok);
                if (ok && parsed > 0) {
                    contentLen = parsed;
                }
            }
            const FileSize totalBytes = contentLen > 0 ? options.resumeOffset + contentLen : 0;
            FileSize downloaded = 0;

            char buf[65536];
            ssize_t n = 0;
            while ((n = ne_read_response_block(req, buf, sizeof(buf))) > 0) {
                if ((cancel && cancel->load()) || disconnecting_.load()) {
                    cancelled = true;
                    break;
                }
                qint64 written = file.write(buf, static_cast<qint64>(n));
                if (written != static_cast<qint64>(n)) {
                    ioError = QStringLiteral("Failed to write local file: %1")
                              .arg(file.errorString());
                    break;
                }
                downloaded += written;
                if (progress) {
                    progress(options.resumeOffset + downloaded, totalBytes);
                }
            }

            if (cancelled || !ioError.isEmpty()) {
                ret = NE_ERROR;
                break;
            }
            if (n < 0) {
                ret = NE_ERROR;
                break;
            }
        } else {
            ne_discard_response(req);
        }

        ret = ne_end_request(req);
    } while (ret == NE_RETRY);

    if (file.isOpen()) {
        file.close();
    }

    const ne_status* finalStatus = ne_get_status(req);
    const int finalCode = finalStatus ? finalStatus->code : 0;
    const QString finalReason = finalStatus && finalStatus->reason_phrase
        ? QString::fromUtf8(finalStatus->reason_phrase)
        : QString();

    ne_request_destroy(req);

    if (cancelled) {
        return Error(QStringLiteral("Transfer cancelled"));
    }
    if (!ioError.isEmpty()) {
        return Error(ioError);
    }
    if (ret != NE_OK) {
        return Error(QStringLiteral("Download failed: %1").arg(neonErrorString()));
    }
    if (options.resumeOffset > 0 && finalCode != 206) {
        return Error(QStringLiteral("Download resume failed: server returned HTTP %1 %2")
                     .arg(finalCode).arg(finalReason));
    }
    if (finalCode < 200 || finalCode >= 300) {
        return Error(QStringLiteral("Download failed: HTTP %1 %2")
                     .arg(finalCode).arg(finalReason));
    }

    return Ok();
}

Result<void> WebDavHandler::upload(const QString& localPath,
                                    const QString& remotePath,
                                    const TransferOptions& options,
                                    ProgressCallback progress,
                                    CancelToken* cancel) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !session_) {
        return Error(QStringLiteral("Not connected"));
    }

    if (options.resumeOffset > 0) {
        return Error(QStringLiteral("WebDAV PUT upload does not support resume"));
    }

    QFile file(localPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return Error(QStringLiteral("Failed to open local file: %1").arg(file.errorString()));
    }

    QString dstPath = buildPathLocked(remotePath);
    if (hasControlChars(dstPath)) {
        return Error(QStringLiteral("Invalid path: contains control characters"));
    }

    std::string escapedDst = escapeNeonPath(dstPath);
    ne_request* req = ne_request_create(session_, "PUT", escapedDst.c_str());
    if (!req) {
        return Error(QStringLiteral("Failed to create WebDAV PUT request"));
    }

    const QString contentType = mimeTypeForUpload(dstPath, localPath);
    ne_add_request_header(req, "Content-Type", contentType.toUtf8().constData());

    UploadProviderContext ctx;
    ctx.file = &file;
    ctx.session = session_;
    ctx.progressCallback = progress;
    ctx.cancelToken = cancel;
    ctx.disconnecting = &disconnecting_;
    ctx.totalBytes = file.size();

    ne_set_request_body_provider(req, static_cast<ne_off_t>(file.size()),
                                 uploadBodyProvider, &ctx);

    int rc = ne_request_dispatch(req);
    const ne_status* st = ne_get_status(req);
    const int httpCode = st ? st->code : 0;
    const QString reason = st && st->reason_phrase
        ? QString::fromUtf8(st->reason_phrase)
        : QString();

    ne_request_destroy(req);
    file.close();

    if (ctx.cancelled) {
        return Error(QStringLiteral("Transfer cancelled"));
    }
    if (rc != NE_OK) {
        return Error(QStringLiteral("Upload failed: %1").arg(neonErrorString()));
    }
    if (httpCode < 200 || httpCode >= 300) {
        return Error(QStringLiteral("Upload failed: HTTP %1 %2").arg(httpCode).arg(reason));
    }

    return Ok();
}

Result<void> WebDavHandler::setPermissions(const QString& /*path*/, const Permissions& /*perms*/) {
    return Error(QStringLiteral("WebDAV does not support Unix permissions"));
}

Result<void> WebDavHandler::setModifiedTime(const QString& /*path*/, const QDateTime& /*time*/) {
    return Error(QStringLiteral("WebDAV does not support setting modification time"));
}

Result<void> WebDavHandler::changeDirectory(const QString& path) {
    QString targetPath;
    {
        std::lock_guard lock(mutex_);

        if (!connected_.load() || !session_) {
            return Error(QStringLiteral("Not connected"));
        }

        targetPath = normalizePath(buildPathLocked(path));
        auto result = statLocked(targetPath, nullptr);
        if (!result) {
            return result.error();
        }

        if (result.value().type() != FileType::Directory) {
            return Error(QStringLiteral("Not a directory"));
        }

        std::lock_guard metaLock(metaMutex_);
        currentPath_ = targetPath;
    }

    emitDirectoryChanged(targetPath);
    return Ok();
}

QString WebDavHandler::buildPathLocked(const QString& path) const {
    QString cur;
    {
        std::lock_guard metaLock(metaMutex_);
        cur = currentPath_;
    }

    if (path.isEmpty()) {
        return cur.isEmpty() ? QStringLiteral("/") : cur;
    }

    if (path.startsWith(QLatin1Char('/'))) {
        return path;
    }

    QString base = cur.isEmpty() ? QStringLiteral("/") : cur;
    if (!base.endsWith(QLatin1Char('/'))) {
        base += QLatin1Char('/');
    }

    return base + path;
}

QString WebDavHandler::neonErrorString() const {
    if (!session_) {
        return QStringLiteral("No session");
    }
    return QString::fromUtf8(ne_get_error(session_));
}

} // namespace cove
