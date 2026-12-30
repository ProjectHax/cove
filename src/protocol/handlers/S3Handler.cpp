#include "S3Handler.hpp"
#include "CurlInit.hpp"
#include "core/utils/MimeType.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QMessageAuthenticationCode>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <algorithm>

namespace cove {

namespace {

constexpr size_t kMaxXmlBytes = 16 * 1024 * 1024;
constexpr size_t kMaxErrorBodyBytes = 64 * 1024;

struct S3TransferContext {
    QFile* file = nullptr;
    QString localPath;
    bool openForDownload = false;
    bool fileOpened = false;
    bool fileOpenError = false;
    QString fileErrorString;

    ProgressCallback progressCallback;
    CancelToken* cancelToken = nullptr;
    std::atomic<bool>* disconnecting = nullptr;
    FileSize resumeOffset = 0;
    FileSize totalBytes = 0;
    FileSize transferredBytes = 0;

    std::string* buffer = nullptr;
    bool bufferOverflow = false;

    // Download HTTP status gating so 4xx/5xx error XML never overwrites local files
    bool checkHttpStatus = false;
    bool requirePartialContent = false;
    long httpStatus = 0;
    bool statusRejected = false;
    std::string errorBuffer;
};

size_t discardWriteCallback(char* /*ptr*/, size_t size, size_t nmemb, void* /*userdata*/) {
    return size * nmemb;
}

struct S3CurlGuard {
    CURL* curl;
    std::atomic<bool>* disconnecting;
    curl_xferinfo_callback abortCb;
    struct curl_slist* headers = nullptr;

    S3CurlGuard(CURL* c, std::atomic<bool>* disc, curl_xferinfo_callback cb)
        : curl(c), disconnecting(disc), abortCb(cb) {}

    ~S3CurlGuard() {
        if (!curl) return;
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, nullptr);
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, nullptr);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, nullptr);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, -1L);
        curl_easy_setopt(curl, CURLOPT_UPLOAD, 0L);
        curl_easy_setopt(curl, CURLOPT_NOBODY, 0L);
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
        curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE, static_cast<curl_off_t>(-1));
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discardWriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, nullptr);
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, nullptr);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, nullptr);
        curl_easy_setopt(curl, CURLOPT_READFUNCTION, nullptr);
        curl_easy_setopt(curl, CURLOPT_READDATA, nullptr);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, abortCb);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, disconnecting);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        if (headers) {
            curl_slist_free_all(headers);
        }
    }
};

// RFC 3986 / AWS SigV4 URI encoding: unreserved chars A-Z a-z 0-9 - _ . ~ stay unencoded
QString sigV4Encode(const QString& input) {
    return QString::fromLatin1(input.toUtf8().toPercentEncoding("-._~"));
}

// Percent-encode each path segment while preserving '/' delimiters
QString sigV4EncodePath(const QString& rawPath) {
    QString path = rawPath;
    if (!path.startsWith(QLatin1Char('/'))) {
        path.prepend(QLatin1Char('/'));
    }
    QStringList segments = path.split(QLatin1Char('/'));
    for (QString& seg : segments) {
        if (!seg.isEmpty()) {
            seg = sigV4Encode(seg);
        }
    }
    return segments.join(QLatin1Char('/'));
}

// Build sorted, SigV4-encoded query string used identically in HTTP URL and canonical request
QString buildCanonicalQueryString(const QList<QPair<QString, QString>>& params) {
    if (params.isEmpty()) {
        return {};
    }
    QList<QPair<QString, QString>> encoded;
    encoded.reserve(params.size());
    for (const auto& [k, v] : params) {
        encoded.append({sigV4Encode(k), sigV4Encode(v)});
    }
    std::sort(encoded.begin(), encoded.end(),
              [](const auto& a, const auto& b) {
                  if (a.first != b.first) return a.first < b.first;
                  return a.second < b.second;
              });
    QStringList parts;
    parts.reserve(encoded.size());
    for (const auto& [k, v] : encoded) {
        parts << (k + QLatin1Char('=') + v);
    }
    return parts.join(QLatin1Char('&'));
}

QString sha256Hex(const QByteArray& data) {
    return QString::fromLatin1(
        QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

bool isValidBucketName(const QString& bucket) {
    if (bucket.isEmpty()) return false;
    for (QChar ch : bucket) {
        ushort u = ch.unicode();
        if (u <= 0x20 || u == 0x7F || ch == QLatin1Char('/') || ch == QLatin1Char('\\') ||
            ch == QLatin1Char('?') || ch == QLatin1Char('#') || ch == QLatin1Char('@')) {
            return false;
        }
    }
    return true;
}

QString parseS3ErrorResponse(const std::string& buffer, long responseCode) {
    QByteArray xml(buffer.data(), static_cast<qsizetype>(buffer.size()));
    QXmlStreamReader reader(xml);
    QString code, message;

    while (!reader.atEnd() && !reader.hasError()) {
        reader.readNext();
        if (reader.tokenType() == QXmlStreamReader::StartElement) {
            if (reader.name() == QStringLiteral("Code")) {
                code = reader.readElementText();
            } else if (reader.name() == QStringLiteral("Message")) {
                message = reader.readElementText();
            }
        }
    }

    if (!message.isEmpty()) {
        if (!code.isEmpty()) {
            return QStringLiteral("%1: %2").arg(code, message);
        }
        return message;
    }
    return QStringLiteral("HTTP %1").arg(responseCode);
}

QRegularExpression compileFilter(const QString& filter) {
    if (filter.isEmpty()) {
        return {};
    }
    return QRegularExpression(
        QRegularExpression::wildcardToRegularExpression(filter),
        QRegularExpression::CaseInsensitiveOption);
}

} // namespace

S3Handler::S3Handler(QObject* parent)
    : IProtocolHandler(parent)
    , connectionId_(QUuid::createUuid())
{
    ensureCurlInitialized();
}

S3Handler::~S3Handler() {
    disconnect();
}

Result<bool> S3Handler::connect(const ConnectionParams& params) {
    {
        std::lock_guard lock(mutex_);

        if (connected_.load()) {
            cleanupLocked();
        }

        disconnecting_.store(false);
        params_ = params;

        // Sanitize bucket name: strip slashes, treat "/" as empty (multi-bucket mode)
        params_.s3Bucket = params_.s3Bucket.trimmed();
        while (params_.s3Bucket.startsWith(QLatin1Char('/'))) params_.s3Bucket.remove(0, 1);
        while (params_.s3Bucket.endsWith(QLatin1Char('/'))) params_.s3Bucket.chop(1);

        if (!params_.s3Bucket.isEmpty() && !isValidBucketName(params_.s3Bucket)) {
            return Error(QStringLiteral("Invalid S3 bucket name: %1").arg(params_.s3Bucket));
        }

        if (params_.s3AccessKey.isEmpty() || params_.s3SecretKey.isEmpty()) {
            return Error(QStringLiteral("S3 credentials are required"));
        }

        curl_ = curl_easy_init();
        if (!curl_) {
            return Error(QStringLiteral("Failed to initialize CURL"));
        }

        const long timeoutSec = params_.timeout > 0 ? static_cast<long>(params_.timeout) : 30L;
        curl_easy_setopt(curl_, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl_, CURLOPT_CONNECTTIMEOUT, timeoutSec);
        curl_easy_setopt(curl_, CURLOPT_TIMEOUT, 0L);
        curl_easy_setopt(curl_, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(curl_, CURLOPT_LOW_SPEED_TIME, timeoutSec);
        curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, discardWriteCallback);
        curl_easy_setopt(curl_, CURLOPT_WRITEDATA, nullptr);

        // Install abort-check callback so disconnect() can interrupt any in-flight operation
        curl_easy_setopt(curl_, CURLOPT_XFERINFOFUNCTION, abortCheckCallback);
        curl_easy_setopt(curl_, CURLOPT_XFERINFODATA, &disconnecting_);
        curl_easy_setopt(curl_, CURLOPT_NOPROGRESS, 0L);

        QString initialPath = params_.remotePath.isEmpty() ? QStringLiteral("/") : params_.remotePath;
        if (!initialPath.startsWith(QLatin1Char('/'))) {
            initialPath.prepend(QLatin1Char('/'));
        }
        {
            std::lock_guard metaLock(metaMutex_);
            currentPath_ = initialPath;
        }
        connected_.store(true);

        qDebug() << "[S3] Connected - region:" << params_.s3Region
                 << "bucket:" << (params_.s3Bucket.isEmpty() ? "(multi-bucket)" : params_.s3Bucket)
                 << "host:" << serviceHost();
    }

    emitConnected();
    return true;
}

void S3Handler::disconnect() {
    bool expected = false;
    if (!disconnecting_.compare_exchange_strong(expected, true)) {
        return;
    }

    bool wasConnected = false;
    {
        std::lock_guard lock(mutex_);
        wasConnected = connected_.load();
        qDebug() << "[S3] Disconnecting, cleaning up";
        cleanupLocked();
    }

    if (wasConnected) {
        emitDisconnected();
    }
}

void S3Handler::cleanupLocked() {
    if (curl_) {
        curl_easy_cleanup(curl_);
        curl_ = nullptr;
    }
    connected_.store(false);
}

bool S3Handler::isConnected() const {
    return connected_.load();
}

QString S3Handler::currentPath() const {
    std::lock_guard lock(metaMutex_);
    return currentPath_;
}

QString S3Handler::serverInfo() const {
    std::lock_guard lock(metaMutex_);
    if (params_.s3Bucket.isEmpty()) {
        return QStringLiteral("S3 (%1) - All Buckets").arg(params_.s3Region);
    }
    return QStringLiteral("S3 (%1) - %2").arg(params_.s3Region, params_.s3Bucket);
}

S3Handler::S3PathInfo S3Handler::resolveBucketAndPath(const QString& path) const {
    if (!params_.s3Bucket.isEmpty()) {
        QString objPath = path;
        if (objPath.startsWith(QLatin1Char('/'))) {
            objPath = objPath.mid(1);
        }
        return {params_.s3Bucket, objPath};
    }

    // Multi-bucket mode: extract bucket from path
    QString stripped = path;
    while (stripped.startsWith(QLatin1Char('/'))) {
        stripped.remove(0, 1);
    }
    if (stripped.isEmpty()) {
        return {{}, {}};
    }

    qsizetype slashIdx = stripped.indexOf(QLatin1Char('/'));
    if (slashIdx < 0) {
        return {stripped, {}};
    }
    return {stripped.left(slashIdx), stripped.mid(slashIdx + 1)};
}

bool S3Handler::usePathStyle() const {
    return !params_.host.trimmed().isEmpty();
}

QString S3Handler::endpointScheme() const {
    QString host = params_.host.trimmed();
    if (host.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)) {
        return QStringLiteral("http");
    }
    return QStringLiteral("https");
}

QString S3Handler::serviceHost() const {
    QString host = params_.host.trimmed();
    if (host.isEmpty()) {
        return QStringLiteral("s3.%1.amazonaws.com").arg(
            params_.s3Region.isEmpty() ? QStringLiteral("us-east-1") : params_.s3Region);
    }

    if (host.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
        host = host.mid(8);
    } else if (host.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)) {
        host = host.mid(7);
    }
    while (host.endsWith(QLatin1Char('/'))) {
        host.chop(1);
    }

    const int defaultSchemePort = (endpointScheme() == QLatin1String("http")) ? 80 : 443;
    const bool hasExplicitPort = host.startsWith(QLatin1Char('['))
        ? host.contains(QStringLiteral("]:"))
        : host.contains(QLatin1Char(':'));
    if (!hasExplicitPort && params_.port > 0 && params_.port != defaultSchemePort) {
        host += QStringLiteral(":%1").arg(params_.port);
    }
    return host;
}

QString S3Handler::bucketHost(const QString& bucket) const {
    if (usePathStyle()) {
        return serviceHost();
    }
    return QStringLiteral("%1.%2").arg(bucket, serviceHost());
}

QString S3Handler::canonicalPath(const QString& bucket, const QString& objectPath) const {
    QString normalizedObj = objectPath;
    if (!normalizedObj.startsWith(QLatin1Char('/'))) {
        normalizedObj.prepend(QLatin1Char('/'));
    }
    if (usePathStyle() && !bucket.isEmpty()) {
        return QLatin1Char('/') + sigV4Encode(bucket) + sigV4EncodePath(normalizedObj);
    }
    return sigV4EncodePath(normalizedObj);
}

QString S3Handler::buildBucketUrl(const QString& bucket, const QString& objectPath) const {
    const QString scheme = endpointScheme();
    const QString host = bucketHost(bucket);
    const QString encodedPath = canonicalPath(bucket, objectPath);
    return QStringLiteral("%1://%2%3").arg(scheme, host, encodedPath);
}

QString S3Handler::buildUrl(const QString& path) const {
    return buildBucketUrl(params_.s3Bucket, path);
}

QString S3Handler::signRequest(const QString& method, const QString& encodedCanonicalPath,
                                const QString& payloadHashHex,
                                QMap<QString, QString>& headers,
                                const QString& canonicalQueryString) const {
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QString dateStamp = now.toString(QStringLiteral("yyyyMMdd"));
    const QString amzDate = now.toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));

    const QString region = params_.s3Region.isEmpty() ? QStringLiteral("us-east-1") : params_.s3Region;
    const QString service = QStringLiteral("s3");

    headers[QStringLiteral("x-amz-date")] = amzDate;
    headers[QStringLiteral("x-amz-content-sha256")] = payloadHashHex;

    const QString canonicalRequest = createCanonicalRequest(
        method, encodedCanonicalPath, canonicalQueryString, headers, payloadHashHex);
    const QString stringToSign = createStringToSign(canonicalRequest, now);

    const QByteArray signingKey = createSignatureKey(now);

    const QByteArray signature = QMessageAuthenticationCode::hash(
        stringToSign.toUtf8(), signingKey, QCryptographicHash::Sha256).toHex();

    QStringList signedHeaderNames;
    for (auto it = headers.constBegin(); it != headers.constEnd(); ++it) {
        signedHeaderNames.append(it.key().toLower());
    }
    std::sort(signedHeaderNames.begin(), signedHeaderNames.end());

    return QStringLiteral("AWS4-HMAC-SHA256 Credential=%1/%2/%3/%4/aws4_request, "
                          "SignedHeaders=%5, Signature=%6")
        .arg(params_.s3AccessKey, dateStamp, region, service,
             signedHeaderNames.join(QLatin1Char(';')), QString::fromLatin1(signature));
}

QByteArray S3Handler::createSignatureKey(const QDateTime& timestamp) const {
    const QString dateStamp = timestamp.toString(QStringLiteral("yyyyMMdd"));
    const QString region = params_.s3Region.isEmpty() ? QStringLiteral("us-east-1") : params_.s3Region;

    QByteArray kDate = QMessageAuthenticationCode::hash(
        dateStamp.toUtf8(), (QStringLiteral("AWS4") + params_.s3SecretKey).toUtf8(),
        QCryptographicHash::Sha256);
    QByteArray kRegion = QMessageAuthenticationCode::hash(
        region.toUtf8(), kDate, QCryptographicHash::Sha256);
    QByteArray kService = QMessageAuthenticationCode::hash(
        QByteArrayLiteral("s3"), kRegion, QCryptographicHash::Sha256);
    QByteArray kSigning = QMessageAuthenticationCode::hash(
        QByteArrayLiteral("aws4_request"), kService, QCryptographicHash::Sha256);

    return kSigning;
}

QString S3Handler::createCanonicalRequest(const QString& method,
                                           const QString& encodedCanonicalPath,
                                           const QString& canonicalQueryString,
                                           const QMap<QString, QString>& headers,
                                           const QString& payloadHashHex) const {
    QMap<QString, QString> lowerHeaders;
    for (auto it = headers.constBegin(); it != headers.constEnd(); ++it) {
        lowerHeaders[it.key().toLower()] = it.value();
    }

    QStringList headerNames = lowerHeaders.keys();

    QStringList lines;
    lines << method;
    lines << encodedCanonicalPath;
    lines << canonicalQueryString;

    for (const QString& name : headerNames) {
        lines << (name + QLatin1Char(':') + lowerHeaders[name].trimmed());
    }
    lines << QString();
    lines << headerNames.join(QLatin1Char(';'));
    lines << payloadHashHex;

    return lines.join(QLatin1Char('\n'));
}

QString S3Handler::createStringToSign(const QString& canonicalRequest,
                                       const QDateTime& timestamp) const {
    const QString dateStamp = timestamp.toString(QStringLiteral("yyyyMMdd"));
    const QString amzDate = timestamp.toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
    const QString region = params_.s3Region.isEmpty() ? QStringLiteral("us-east-1") : params_.s3Region;

    const QString canonicalHash = sha256Hex(canonicalRequest.toUtf8());

    return QStringLiteral("AWS4-HMAC-SHA256\n%1\n%2/%3/s3/aws4_request\n%4")
        .arg(amzDate, dateStamp, region, canonicalHash);
}

Result<std::vector<FileItem>> S3Handler::listBucketsLocked(const ListOptions& options) {
    const QString host = serviceHost();
    const QString url = QStringLiteral("%1://%2/").arg(endpointScheme(), host);

    qDebug() << "[S3] listBuckets url:" << url;

    QMap<QString, QString> headers;
    headers[QStringLiteral("Host")] = host;

    const QString auth = signRequest(QStringLiteral("GET"), QStringLiteral("/"),
                                     sha256Hex(QByteArray()), headers);

    std::string buffer;
    S3TransferContext ctx;
    ctx.buffer = &buffer;
    ctx.disconnecting = &disconnecting_;

    S3CurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    QByteArray urlBytes = url.toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &ctx);

    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Authorization: ") + auth).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-date: ") + headers[QStringLiteral("x-amz-date")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-content-sha256: ") + headers[QStringLiteral("x-amz-content-sha256")]).toUtf8().constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, guard.headers);

    CURLcode res = curl_easy_perform(curl_);
    if (ctx.bufferOverflow) {
        return Error(QStringLiteral("Bucket listing response exceeded maximum size"));
    }
    if (res != CURLE_OK) {
        qDebug() << "[S3] listBuckets curl error:" << curl_easy_strerror(res);
        return Error(QStringLiteral("List buckets failed: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    long responseCode = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &responseCode);
    if (responseCode < 200 || responseCode >= 300) {
        QString detail = parseS3ErrorResponse(buffer, responseCode);
        return Error(QStringLiteral("List buckets failed: %1").arg(detail));
    }

    auto items = parseListAllMyBucketsResult(
        QByteArray(buffer.data(), static_cast<qsizetype>(buffer.size())), options);
    return items;
}

std::vector<FileItem> S3Handler::parseListAllMyBucketsResult(const QByteArray& xml,
                                                              const ListOptions& options) const {
    std::vector<FileItem> items;
    QXmlStreamReader reader(xml);
    const QRegularExpression filterRe = compileFilter(options.filter);

    while (!reader.atEnd() && !reader.hasError()) {
        QXmlStreamReader::TokenType token = reader.readNext();

        if (token == QXmlStreamReader::StartElement &&
            reader.name() == QStringLiteral("Bucket")) {
            QString name;
            QDateTime creationDate;

            while (!reader.atEnd() && !reader.hasError() &&
                   !(reader.tokenType() == QXmlStreamReader::EndElement &&
                     reader.name() == QStringLiteral("Bucket"))) {
                reader.readNext();
                if (reader.tokenType() == QXmlStreamReader::StartElement) {
                    if (reader.name() == QStringLiteral("Name")) {
                        name = reader.readElementText();
                    } else if (reader.name() == QStringLiteral("CreationDate")) {
                        creationDate = QDateTime::fromString(
                            reader.readElementText(), Qt::ISODate);
                    }
                }
            }

            if (name.isEmpty()) continue;
            if (!options.includeHidden && name.startsWith(QLatin1Char('.'))) continue;
            if (!options.filter.isEmpty() && !filterRe.match(name).hasMatch()) continue;

            FileItem item;
            item.setName(name);
            item.setPath(QLatin1Char('/') + name);
            item.setType(FileType::Directory);
            item.setModifiedTime(creationDate);
            items.push_back(std::move(item));
        }
    }

    std::sort(items.begin(), items.end());
    return items;
}

Result<std::vector<FileItem>> S3Handler::listDirectory(const QString& path,
                                                        const ListOptions& options) {
    auto result = listDirectoryPaged(path, options);
    if (result.isOk())
        return std::move(result.value().items);
    return result.error();
}

Result<ListResult> S3Handler::listDirectoryPaged(const QString& path,
                                                  const ListOptions& options) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    const QString effectivePath = path.isEmpty() ? currentPath() : path;
    auto resolved = resolveBucketAndPath(effectivePath);
    qDebug() << "[S3] listDirectoryPaged path:" << effectivePath
             << "-> bucket:" << resolved.bucket << "objectPath:" << resolved.objectPath;

    // Multi-bucket mode: list all buckets at root (no pagination)
    if (resolved.bucket.isEmpty()) {
        auto bucketsResult = listBucketsLocked(options);
        if (bucketsResult.isOk())
            return ListResult{std::move(bucketsResult.value()), false, {}};
        return bucketsResult.error();
    }

    if (!isValidBucketName(resolved.bucket)) {
        return Error(QStringLiteral("Invalid S3 bucket name: %1").arg(resolved.bucket));
    }

    QString prefix = resolved.objectPath;
    if (!prefix.isEmpty() && !prefix.endsWith(QLatin1Char('/'))) {
        prefix += QLatin1Char('/');
    }

    QList<QPair<QString, QString>> queryParams;
    queryParams.append({QStringLiteral("list-type"), QStringLiteral("2")});
    queryParams.append({QStringLiteral("delimiter"), QStringLiteral("/")});
    if (!prefix.isEmpty()) {
        queryParams.append({QStringLiteral("prefix"), prefix});
    }
    if (!options.continuationToken.isEmpty()) {
        queryParams.append({QStringLiteral("continuation-token"), options.continuationToken});
    }

    const QString canonicalQuery = buildCanonicalQueryString(queryParams);
    const QString url = buildBucketUrl(resolved.bucket, QStringLiteral("/")) +
                        QLatin1Char('?') + canonicalQuery;

    QMap<QString, QString> headers;
    headers[QStringLiteral("Host")] = bucketHost(resolved.bucket);

    const QString signingPath = canonicalPath(resolved.bucket, QStringLiteral("/"));
    const QString auth = signRequest(QStringLiteral("GET"), signingPath,
                                     sha256Hex(QByteArray()), headers, canonicalQuery);

    std::string buffer;
    S3TransferContext ctx;
    ctx.buffer = &buffer;
    ctx.disconnecting = &disconnecting_;

    S3CurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    QByteArray urlBytes = url.toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &ctx);

    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Authorization: ") + auth).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-date: ") + headers[QStringLiteral("x-amz-date")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-content-sha256: ") + headers[QStringLiteral("x-amz-content-sha256")]).toUtf8().constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, guard.headers);

    CURLcode res = curl_easy_perform(curl_);
    if (ctx.bufferOverflow) {
        return Error(QStringLiteral("Directory listing exceeded maximum size"));
    }
    if (res != CURLE_OK) {
        qDebug() << "[S3] listDirectoryPaged curl error:" << curl_easy_strerror(res);
        return Error(QStringLiteral("List failed: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    long responseCode = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &responseCode);
    if (responseCode < 200 || responseCode >= 300) {
        QString detail = parseS3ErrorResponse(buffer, responseCode);
        return Error(QStringLiteral("List failed: %1").arg(detail));
    }

    auto listResult = parseListBucketResult(
        QByteArray(buffer.data(), static_cast<qsizetype>(buffer.size())), prefix, options);

    // In multi-bucket mode, prefix paths with the bucket name
    if (params_.s3Bucket.isEmpty()) {
        for (auto& item : listResult.items) {
            item.setPath(QLatin1Char('/') + resolved.bucket + item.path());
        }
    }

    return listResult;
}

ListResult S3Handler::parseListBucketResult(const QByteArray& xml,
                                            const QString& prefix,
                                            const ListOptions& options) const {
    ListResult result;
    QXmlStreamReader reader(xml);
    const QRegularExpression filterRe = compileFilter(options.filter);

    while (!reader.atEnd() && !reader.hasError()) {
        QXmlStreamReader::TokenType token = reader.readNext();

        if (token == QXmlStreamReader::StartElement) {
            if (reader.name() == QStringLiteral("IsTruncated")) {
                result.hasMore = (reader.readElementText() == QStringLiteral("true"));
            } else if (reader.name() == QStringLiteral("NextContinuationToken")) {
                result.continuationToken = reader.readElementText();
            } else if (reader.name() == QStringLiteral("CommonPrefixes")) {
                QString folderPath;
                while (!reader.atEnd() && !reader.hasError() &&
                       !(reader.tokenType() == QXmlStreamReader::EndElement &&
                         reader.name() == QStringLiteral("CommonPrefixes"))) {
                    reader.readNext();
                    if (reader.tokenType() == QXmlStreamReader::StartElement &&
                        reader.name() == QStringLiteral("Prefix")) {
                        folderPath = reader.readElementText();
                    }
                }

                if (!folderPath.isEmpty()) {
                    QString cleanPath = folderPath;
                    while (cleanPath.endsWith(QLatin1Char('/'))) {
                        cleanPath.chop(1);
                    }
                    QString name = cleanPath;
                    if (name.startsWith(prefix)) {
                        name = name.mid(prefix.length());
                    }
                    if (!name.isEmpty() &&
                        (options.includeHidden || !name.startsWith(QLatin1Char('.'))) &&
                        (options.filter.isEmpty() || filterRe.match(name).hasMatch())) {
                        FileItem item;
                        item.setName(name);
                        item.setPath(QLatin1Char('/') + cleanPath);
                        item.setType(FileType::Directory);
                        result.items.push_back(std::move(item));
                    }
                }
            } else if (reader.name() == QStringLiteral("Contents")) {
                FileItem item;
                item.setType(FileType::File);

                while (!reader.atEnd() && !reader.hasError() &&
                       !(reader.tokenType() == QXmlStreamReader::EndElement &&
                         reader.name() == QStringLiteral("Contents"))) {
                    reader.readNext();
                    if (reader.tokenType() == QXmlStreamReader::StartElement) {
                        if (reader.name() == QStringLiteral("Key")) {
                            QString key = reader.readElementText();
                            QString name = key;
                            if (name.startsWith(prefix)) name = name.mid(prefix.length());
                            item.setName(name);
                            item.setPath(QLatin1Char('/') + key);
                        } else if (reader.name() == QStringLiteral("Size")) {
                            item.setSize(std::max<FileSize>(0, reader.readElementText().toLongLong()));
                        } else if (reader.name() == QStringLiteral("LastModified")) {
                            item.setModifiedTime(QDateTime::fromString(
                                reader.readElementText(), Qt::ISODate));
                        }
                    }
                }

                if (!item.name().isEmpty() && !item.name().endsWith(QLatin1Char('/')) &&
                    (options.includeHidden || !item.name().startsWith(QLatin1Char('.'))) &&
                    (options.filter.isEmpty() || filterRe.match(item.name()).hasMatch())) {
                    result.items.push_back(std::move(item));
                }
            }
        }
    }

    std::sort(result.items.begin(), result.items.end());
    return result;
}

Result<void> S3Handler::createDirectory(const QString& /*path*/) {
    return Error(QStringLiteral("S3 does not support traditional directories. Use object key prefixes instead."));
}

Result<void> S3Handler::removeDirectory(const QString& /*path*/) {
    return Error(QStringLiteral("S3 does not support traditional directories. Delete objects individually."));
}

Result<void> S3Handler::deleteFile(const QString& path) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    auto resolved = resolveBucketAndPath(path);
    if (resolved.bucket.isEmpty()) {
        return Error(QStringLiteral("Cannot delete: no bucket specified"));
    }

    const QString objPath = QLatin1Char('/') + resolved.objectPath;
    const QString url = buildBucketUrl(resolved.bucket, objPath);

    QMap<QString, QString> headers;
    headers[QStringLiteral("Host")] = bucketHost(resolved.bucket);

    const QString auth = signRequest(QStringLiteral("DELETE"),
                                     canonicalPath(resolved.bucket, objPath),
                                     sha256Hex(QByteArray()), headers);

    std::string responseBuffer;
    S3TransferContext ctx;
    ctx.buffer = &responseBuffer;
    ctx.disconnecting = &disconnecting_;

    S3CurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    QByteArray urlBytes = url.toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_CUSTOMREQUEST, "DELETE");
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &ctx);

    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Authorization: ") + auth).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-date: ") + headers[QStringLiteral("x-amz-date")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-content-sha256: ") + headers[QStringLiteral("x-amz-content-sha256")]).toUtf8().constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, guard.headers);

    CURLcode res = curl_easy_perform(curl_);
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Delete failed: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    long responseCode = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &responseCode);
    if (responseCode < 200 || responseCode >= 300) {
        QString detail = parseS3ErrorResponse(responseBuffer, responseCode);
        return Error(QStringLiteral("Delete failed: %1").arg(detail));
    }

    return Ok();
}

Result<void> S3Handler::rename(const QString& /*oldPath*/, const QString& /*newPath*/) {
    return Error(QStringLiteral("S3 does not support rename operations directly"));
}

Result<FileItem> S3Handler::stat(const QString& path) {
    std::lock_guard lock(mutex_);
    return statLocked(path, nullptr);
}

Result<FileItem> S3Handler::statLocked(const QString& path, bool* notFound) {
    if (notFound) *notFound = false;

    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    auto resolved = resolveBucketAndPath(path);
    if (resolved.bucket.isEmpty()) {
        return Error(QStringLiteral("Cannot stat: no bucket specified"));
    }

    const QString objPath = QLatin1Char('/') + resolved.objectPath;
    const QString url = buildBucketUrl(resolved.bucket, objPath);

    QMap<QString, QString> headers;
    headers[QStringLiteral("Host")] = bucketHost(resolved.bucket);

    const QString auth = signRequest(QStringLiteral("HEAD"),
                                     canonicalPath(resolved.bucket, objPath),
                                     sha256Hex(QByteArray()), headers);

    S3CurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    QByteArray urlBytes = url.toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_NOBODY, 1L);

    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Authorization: ") + auth).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-date: ") + headers[QStringLiteral("x-amz-date")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-content-sha256: ") + headers[QStringLiteral("x-amz-content-sha256")]).toUtf8().constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, guard.headers);

    CURLcode res = curl_easy_perform(curl_);
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Stat failed: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    long responseCode = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &responseCode);

    if (responseCode == 404) {
        if (notFound) *notFound = true;
        return Error(QStringLiteral("Object not found"));
    }
    if (responseCode < 200 || responseCode >= 300) {
        return Error(QStringLiteral("Stat failed: HTTP %1").arg(responseCode));
    }

    curl_off_t contentLength = 0;
    curl_easy_getinfo(curl_, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &contentLength);

    FileItem item;
    QString cleanPath = path;
    while (cleanPath.size() > 1 && cleanPath.endsWith(QLatin1Char('/'))) {
        cleanPath.chop(1);
    }
    item.setName(cleanPath.section(QLatin1Char('/'), -1));
    item.setPath(cleanPath);
    item.setType(FileType::File);
    item.setSize(contentLength > 0 ? static_cast<FileSize>(contentLength) : 0);

    return item;
}

Result<bool> S3Handler::exists(const QString& path) {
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

Result<void> S3Handler::download(const QString& remotePath,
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

    if (options.resumeOffset > 0) {
        QFileInfo existingInfo(localPath);
        if (!existingInfo.exists() || options.resumeOffset > existingInfo.size()) {
            return Error(QStringLiteral("Resume offset exceeds local file size"));
        }
    }

    auto resolved = resolveBucketAndPath(remotePath);
    if (resolved.bucket.isEmpty()) {
        return Error(QStringLiteral("Cannot download: no bucket specified"));
    }

    const QString objPath = QLatin1Char('/') + resolved.objectPath;
    const QString url = buildBucketUrl(resolved.bucket, objPath);

    QMap<QString, QString> headers;
    headers[QStringLiteral("Host")] = bucketHost(resolved.bucket);
    if (options.resumeOffset > 0) {
        headers[QStringLiteral("Range")] = QStringLiteral("bytes=%1-").arg(options.resumeOffset);
    }

    const QString auth = signRequest(QStringLiteral("GET"),
                                     canonicalPath(resolved.bucket, objPath),
                                     sha256Hex(QByteArray()), headers);

    QFile file(localPath);
    S3TransferContext ctx;
    ctx.file = &file;
    ctx.localPath = localPath;
    ctx.openForDownload = true;
    ctx.checkHttpStatus = true;
    ctx.requirePartialContent = (options.resumeOffset > 0);
    ctx.resumeOffset = options.resumeOffset;
    ctx.transferredBytes = options.resumeOffset;
    ctx.progressCallback = progress;
    ctx.cancelToken = cancel;
    ctx.disconnecting = &disconnecting_;

    S3CurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    QByteArray urlBytes = url.toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(curl_, CURLOPT_HEADERFUNCTION, headerCallback);
    curl_easy_setopt(curl_, CURLOPT_HEADERDATA, &ctx);
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &ctx);

    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Authorization: ") + auth).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-date: ") + headers[QStringLiteral("x-amz-date")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-content-sha256: ") + headers[QStringLiteral("x-amz-content-sha256")]).toUtf8().constData());
    if (options.resumeOffset > 0) {
        guard.headers = curl_slist_append(guard.headers,
            (QStringLiteral("Range: ") + headers[QStringLiteral("Range")]).toUtf8().constData());
    }
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, guard.headers);

    curl_easy_setopt(curl_, CURLOPT_XFERINFOFUNCTION, progressCallback);
    curl_easy_setopt(curl_, CURLOPT_XFERINFODATA, &ctx);
    curl_easy_setopt(curl_, CURLOPT_NOPROGRESS, 0L);

    CURLcode res = curl_easy_perform(curl_);
    if (file.isOpen()) {
        file.close();
    }

    if (res != CURLE_OK) {
        if ((cancel && cancel->load()) || disconnecting_.load()) {
            return Error(QStringLiteral("Transfer cancelled"));
        }
        if (ctx.fileOpenError) {
            return Error(QStringLiteral("Failed to open local file: %1").arg(ctx.fileErrorString));
        }
        return Error(QStringLiteral("Download failed: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    long responseCode = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &responseCode);

    if (options.resumeOffset > 0 && responseCode != 206) {
        QString detail = parseS3ErrorResponse(ctx.errorBuffer, responseCode);
        return Error(QStringLiteral("Download resume failed (server did not return 206 Partial Content): %1")
                     .arg(detail));
    }

    if (responseCode < 200 || responseCode >= 300) {
        QString detail = parseS3ErrorResponse(ctx.errorBuffer, responseCode);
        return Error(QStringLiteral("Download failed: %1").arg(detail));
    }

    // Handle valid 0-byte 200 OK objects where writeCallback was never invoked
    if (!ctx.fileOpened && options.resumeOffset == 0) {
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return Error(QStringLiteral("Failed to create local file: %1").arg(file.errorString()));
        }
        file.close();
    }

    return Ok();
}

Result<void> S3Handler::upload(const QString& localPath,
                                const QString& remotePath,
                                const TransferOptions& options,
                                ProgressCallback progress,
                                CancelToken* cancel) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    if (options.resumeOffset > 0) {
        return Error(QStringLiteral("S3 single-PUT upload does not support resume"));
    }

    auto resolved = resolveBucketAndPath(remotePath);
    if (resolved.bucket.isEmpty()) {
        return Error(QStringLiteral("Cannot upload: no bucket specified"));
    }

    QFile file(localPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return Error(QStringLiteral("Failed to open local file: %1").arg(file.errorString()));
    }

    // Stream-hash file for SigV4 x-amz-content-sha256 without loading entire file into RAM
    QCryptographicHash hasher(QCryptographicHash::Sha256);
    QByteArray chunk(65536, Qt::Uninitialized);
    while (!file.atEnd()) {
        if ((cancel && cancel->load()) || disconnecting_.load()) {
            return Error(QStringLiteral("Transfer cancelled"));
        }
        qint64 n = file.read(chunk.data(), chunk.size());
        if (n < 0) {
            return Error(QStringLiteral("Failed to read local file for hashing: %1")
                         .arg(file.errorString()));
        }
        if (n > 0) {
            hasher.addData(QByteArrayView(chunk.constData(), n));
        }
    }
    const QString payloadHashHex = QString::fromLatin1(hasher.result().toHex());
    if (!file.seek(0)) {
        return Error(QStringLiteral("Failed to rewind local file: %1").arg(file.errorString()));
    }

    const QString objPath = QLatin1Char('/') + resolved.objectPath;
    const QString url = buildBucketUrl(resolved.bucket, objPath);
    const QString contentType = mimeTypeForUpload(resolved.objectPath, localPath);

    QMap<QString, QString> headers;
    headers[QStringLiteral("Host")] = bucketHost(resolved.bucket);
    headers[QStringLiteral("Content-Length")] = QString::number(file.size());
    headers[QStringLiteral("Content-Type")] = contentType;

    const QString auth = signRequest(QStringLiteral("PUT"),
                                     canonicalPath(resolved.bucket, objPath),
                                     payloadHashHex, headers);

    std::string responseBuffer;
    S3TransferContext ctx;
    ctx.file = &file;
    ctx.buffer = &responseBuffer;
    ctx.totalBytes = file.size();
    ctx.progressCallback = progress;
    ctx.cancelToken = cancel;
    ctx.disconnecting = &disconnecting_;

    S3CurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    QByteArray urlBytes = url.toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_UPLOAD, 1L);
    curl_easy_setopt(curl_, CURLOPT_READFUNCTION, readCallback);
    curl_easy_setopt(curl_, CURLOPT_READDATA, &ctx);
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl_, CURLOPT_INFILESIZE_LARGE, static_cast<curl_off_t>(file.size()));

    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Authorization: ") + auth).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-date: ") + headers[QStringLiteral("x-amz-date")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-content-sha256: ") + headers[QStringLiteral("x-amz-content-sha256")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Content-Length: ") + headers[QStringLiteral("Content-Length")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Content-Type: ") + contentType).toUtf8().constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, guard.headers);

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

    long responseCode = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &responseCode);
    if (responseCode < 200 || responseCode >= 300) {
        QString detail = parseS3ErrorResponse(responseBuffer, responseCode);
        return Error(QStringLiteral("Upload failed: %1").arg(detail));
    }

    return Ok();
}

Result<void> S3Handler::setPermissions(const QString& /*path*/, const Permissions& /*perms*/) {
    return Error(QStringLiteral("S3 does not support Unix permissions"));
}

Result<void> S3Handler::setModifiedTime(const QString& /*path*/, const QDateTime& /*time*/) {
    return Error(QStringLiteral("S3 does not support setting modification time"));
}

Result<S3Acl> S3Handler::getAcl(const QString& path) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    auto resolved = resolveBucketAndPath(path);
    if (resolved.bucket.isEmpty()) {
        return Error(QStringLiteral("Cannot get ACL: no bucket specified"));
    }
    if (resolved.objectPath.isEmpty()) {
        return Error(QStringLiteral("Cannot get ACL for bucket root"));
    }

    const QString objectPath = QLatin1Char('/') + resolved.objectPath;
    const QString canonicalQuery = QStringLiteral("acl=");
    const QString url = buildBucketUrl(resolved.bucket, objectPath) + QStringLiteral("?acl");

    QMap<QString, QString> headers;
    headers[QStringLiteral("Host")] = bucketHost(resolved.bucket);

    const QString signingPath = canonicalPath(resolved.bucket, objectPath);
    const QString auth = signRequest(QStringLiteral("GET"), signingPath,
                                     sha256Hex(QByteArray()), headers, canonicalQuery);

    std::string buffer;
    S3TransferContext ctx;
    ctx.buffer = &buffer;
    ctx.disconnecting = &disconnecting_;

    S3CurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    QByteArray urlBytes = url.toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &ctx);

    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Authorization: ") + auth).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-date: ") + headers[QStringLiteral("x-amz-date")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-content-sha256: ") + headers[QStringLiteral("x-amz-content-sha256")]).toUtf8().constData());
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, guard.headers);

    CURLcode res = curl_easy_perform(curl_);
    if (ctx.bufferOverflow) {
        return Error(QStringLiteral("ACL response exceeded maximum size"));
    }
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Failed to get ACL: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    long responseCode = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &responseCode);
    if (responseCode < 200 || responseCode >= 300) {
        QString detail = parseS3ErrorResponse(buffer, responseCode);
        return Error(QStringLiteral("Failed to get ACL: %1").arg(detail));
    }

    QByteArray xmlData(buffer.data(), static_cast<qsizetype>(buffer.size()));
    return parseS3AclResponse(xmlData);
}

Result<void> S3Handler::setAcl(const QString& path, const S3Acl& acl) {
    std::lock_guard lock(mutex_);

    if (!connected_.load() || !curl_) {
        return Error(QStringLiteral("Not connected"));
    }

    auto resolved = resolveBucketAndPath(path);
    if (resolved.bucket.isEmpty()) {
        return Error(QStringLiteral("Cannot set ACL: no bucket specified"));
    }
    if (resolved.objectPath.isEmpty()) {
        return Error(QStringLiteral("Cannot set ACL for bucket root"));
    }

    const QByteArray body = serializeS3Acl(acl);
    const QString objectPath = QLatin1Char('/') + resolved.objectPath;
    const QString canonicalQuery = QStringLiteral("acl=");
    const QString url = buildBucketUrl(resolved.bucket, objectPath) + QStringLiteral("?acl");

    QMap<QString, QString> headers;
    headers[QStringLiteral("Host")] = bucketHost(resolved.bucket);
    headers[QStringLiteral("Content-Type")] = QStringLiteral("application/xml");

    const QString signingPath = canonicalPath(resolved.bucket, objectPath);
    const QString auth = signRequest(QStringLiteral("PUT"), signingPath,
                                     sha256Hex(body), headers, canonicalQuery);

    std::string responseBuffer;
    S3TransferContext ctx;
    ctx.buffer = &responseBuffer;
    ctx.disconnecting = &disconnecting_;

    S3CurlGuard guard(curl_, &disconnecting_, abortCheckCallback);

    QByteArray urlBytes = url.toUtf8();
    curl_easy_setopt(curl_, CURLOPT_URL, urlBytes.constData());
    curl_easy_setopt(curl_, CURLOPT_CUSTOMREQUEST, "PUT");
    curl_easy_setopt(curl_, CURLOPT_POSTFIELDS, body.constData());
    curl_easy_setopt(curl_, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &ctx);

    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("Authorization: ") + auth).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-date: ") + headers[QStringLiteral("x-amz-date")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers,
        (QStringLiteral("x-amz-content-sha256: ") + headers[QStringLiteral("x-amz-content-sha256")]).toUtf8().constData());
    guard.headers = curl_slist_append(guard.headers, "Content-Type: application/xml");
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, guard.headers);

    CURLcode res = curl_easy_perform(curl_);
    if (res != CURLE_OK) {
        return Error(QStringLiteral("Failed to set ACL: %1")
                    .arg(QString::fromUtf8(curl_easy_strerror(res))));
    }

    long responseCode = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &responseCode);
    if (responseCode < 200 || responseCode >= 300) {
        QString detail = parseS3ErrorResponse(responseBuffer, responseCode);
        return Error(QStringLiteral("Failed to set ACL: %1").arg(detail));
    }

    return Ok();
}

Result<void> S3Handler::changeDirectory(const QString& path) {
    if (!connected_.load()) {
        return Error(QStringLiteral("Not connected"));
    }

    QString normalized = path.isEmpty() ? QStringLiteral("/") : path;
    if (!normalized.startsWith(QLatin1Char('/'))) {
        normalized.prepend(QLatin1Char('/'));
    }
    while (normalized.size() > 1 && normalized.endsWith(QLatin1Char('/'))) {
        normalized.chop(1);
    }

    {
        std::lock_guard lock(metaMutex_);
        currentPath_ = normalized;
    }

    emitDirectoryChanged(normalized);
    return Ok();
}

size_t S3Handler::headerCallback(char* buffer, size_t size, size_t nitems, void* userdata) {
    const size_t total = size * nitems;
    auto* ctx = static_cast<S3TransferContext*>(userdata);
    if (!ctx || !ctx->checkHttpStatus) return total;

    QByteArray line(buffer, static_cast<qsizetype>(total));
    if (line.startsWith("HTTP/")) {
        const auto parts = line.trimmed().split(' ');
        if (parts.size() >= 2) {
            bool ok = false;
            long code = parts[1].toLong(&ok);
            if (ok) {
                ctx->httpStatus = code;
                if (code >= 100 && code < 200) {
                    // Provisional 1xx response (e.g. 100 Continue): keep waiting for final status
                    ctx->statusRejected = false;
                } else if (ctx->requirePartialContent) {
                    ctx->statusRejected = (code != 206);
                } else {
                    ctx->statusRejected = (code < 200 || code >= 300);
                }
            }
        }
    }
    return total;
}

size_t S3Handler::writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<S3TransferContext*>(userdata);
    size_t totalSize = size * nmemb;

    if (!ctx) return totalSize;
    if ((ctx->cancelToken && ctx->cancelToken->load()) ||
        (ctx->disconnecting && ctx->disconnecting->load())) {
        return 0;
    }

    // Download mode with HTTP status check: capture error XML instead of touching local file
    if (ctx->openForDownload && ctx->file) {
        if (ctx->statusRejected) {
            size_t avail = ctx->errorBuffer.size() < kMaxErrorBodyBytes
                ? kMaxErrorBodyBytes - ctx->errorBuffer.size()
                : 0;
            if (avail > 0) {
                ctx->errorBuffer.append(ptr, std::min(totalSize, avail));
            }
            return totalSize;
        }

        if (!ctx->fileOpened) {
            if (ctx->resumeOffset > 0) {
                if (!ctx->file->open(QIODevice::ReadWrite) ||
                    !ctx->file->resize(ctx->resumeOffset) ||
                    !ctx->file->seek(ctx->resumeOffset)) {
                    ctx->fileOpenError = true;
                    ctx->fileErrorString = ctx->file->errorString();
                    return 0;
                }
            } else {
                if (!ctx->file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    ctx->fileOpenError = true;
                    ctx->fileErrorString = ctx->file->errorString();
                    return 0;
                }
            }
            ctx->fileOpened = true;
        }

        qint64 written = ctx->file->write(ptr, static_cast<qint64>(totalSize));
        if (written < 0) return 0;
        ctx->transferredBytes += written;
        return static_cast<size_t>(written);
    }

    if (ctx->buffer) {
        if (ctx->buffer->size() + totalSize > kMaxXmlBytes) {
            ctx->bufferOverflow = true;
            return 0;
        }
        ctx->buffer->append(ptr, totalSize);
        return totalSize;
    }

    return totalSize;
}

size_t S3Handler::readCallback(char* buffer, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<S3TransferContext*>(userdata);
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

int S3Handler::progressCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow,
                                 curl_off_t ultotal, curl_off_t ulnow) {
    auto* ctx = static_cast<S3TransferContext*>(clientp);
    if (!ctx) return 0;

    if ((ctx->cancelToken && ctx->cancelToken->load()) ||
        (ctx->disconnecting && ctx->disconnecting->load())) {
        return 1;
    }

    if (ctx->progressCallback && !ctx->statusRejected) {
        if (dltotal > 0) {
            ctx->progressCallback(ctx->resumeOffset + static_cast<FileSize>(dlnow),
                                  ctx->resumeOffset + static_cast<FileSize>(dltotal));
        } else if (ultotal > 0) {
            ctx->progressCallback(static_cast<FileSize>(ulnow),
                                  static_cast<FileSize>(ultotal));
        }
    }

    return 0;
}

int S3Handler::abortCheckCallback(void* clientp, curl_off_t, curl_off_t,
                                   curl_off_t, curl_off_t) {
    auto* flag = static_cast<std::atomic<bool>*>(clientp);
    return (flag && flag->load()) ? 1 : 0;
}

} // namespace cove
