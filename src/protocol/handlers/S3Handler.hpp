#pragma once

#include "protocol/IProtocolHandler.hpp"
#include <curl/curl.h>
#include <QDateTime>
#include <QList>
#include <QPair>
#include <atomic>
#include <memory>
#include <mutex>

namespace cove {

class S3Handler : public IProtocolHandler {
    Q_OBJECT

public:
    explicit S3Handler(QObject* parent = nullptr);
    ~S3Handler() override;

    Result<bool> connect(const ConnectionParams& params) override;
    void disconnect() override;
    [[nodiscard]] bool isConnected() const override;

    [[nodiscard]] Protocol protocol() const override { return Protocol::S3; }
    [[nodiscard]] QString protocolName() const override { return QStringLiteral("S3"); }

    Result<std::vector<FileItem>> listDirectory(const QString& path,
                                                 const ListOptions& options = {}) override;

    Result<ListResult> listDirectoryPaged(const QString& path,
                                           const ListOptions& options = {}) override;

    Result<void> createDirectory(const QString& path) override;
    Result<void> removeDirectory(const QString& path) override;

    Result<void> deleteFile(const QString& path) override;
    Result<void> rename(const QString& oldPath, const QString& newPath) override;

    Result<FileItem> stat(const QString& path) override;
    Result<bool> exists(const QString& path) override;

    Result<void> download(const QString& remotePath,
                           const QString& localPath,
                           const TransferOptions& options = {},
                           ProgressCallback progress = nullptr,
                           CancelToken* cancel = nullptr) override;

    Result<void> upload(const QString& localPath,
                         const QString& remotePath,
                         const TransferOptions& options = {},
                         ProgressCallback progress = nullptr,
                         CancelToken* cancel = nullptr) override;

    [[nodiscard]] bool supportsResume() const override { return true; }
    [[nodiscard]] bool supportsSymlinks() const override { return false; }
    [[nodiscard]] bool supportsPermissions() const override { return false; }

    Result<void> setPermissions(const QString& path, const Permissions& perms) override;
    Result<void> setModifiedTime(const QString& path, const QDateTime& time) override;

    [[nodiscard]] bool supportsAcl() const override { return true; }
    Result<S3Acl> getAcl(const QString& path) override;
    Result<void> setAcl(const QString& path, const S3Acl& acl) override;

    [[nodiscard]] QString currentPath() const override;
    Result<void> changeDirectory(const QString& path) override;

    [[nodiscard]] QString homePath() const override { return QStringLiteral("/"); }
    [[nodiscard]] QString serverInfo() const override;

    [[nodiscard]] ConnectionId connectionId() const override { return connectionId_; }

private:
    struct S3PathInfo {
        QString bucket;
        QString objectPath;
    };

    void cleanupLocked();

    S3PathInfo resolveBucketAndPath(const QString& path) const;
    [[nodiscard]] bool usePathStyle() const;
    QString endpointScheme() const;
    QString serviceHost() const;
    QString bucketHost(const QString& bucket) const;
    QString buildBucketUrl(const QString& bucket, const QString& objectPath) const;
    QString canonicalPath(const QString& bucket, const QString& objectPath) const;
    QString buildUrl(const QString& path) const;

    QString signRequest(const QString& method, const QString& encodedCanonicalPath,
                        const QString& payloadHashHex, QMap<QString, QString>& headers,
                        const QString& canonicalQueryString = {}) const;
    QByteArray createSignatureKey(const QDateTime& timestamp) const;
    QString createCanonicalRequest(const QString& method, const QString& encodedCanonicalPath,
                                   const QString& canonicalQueryString,
                                   const QMap<QString, QString>& headers,
                                   const QString& payloadHashHex) const;
    QString createStringToSign(const QString& canonicalRequest, const QDateTime& timestamp) const;

    Result<std::vector<FileItem>> listBucketsLocked(const ListOptions& options);
    Result<FileItem> statLocked(const QString& path, bool* notFound = nullptr);
    std::vector<FileItem> parseListAllMyBucketsResult(const QByteArray& xml,
                                                      const ListOptions& options) const;
    ListResult parseListBucketResult(const QByteArray& xml,
                                     const QString& prefix,
                                     const ListOptions& options) const;

    static size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata);
    static size_t headerCallback(char* buffer, size_t size, size_t nitems, void* userdata);
    static size_t readCallback(char* buffer, size_t size, size_t nmemb, void* userdata);
    static int progressCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow,
                                curl_off_t ultotal, curl_off_t ulnow);
    static int abortCheckCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow,
                                  curl_off_t ultotal, curl_off_t ulnow);

    CURL* curl_ = nullptr;
    ConnectionParams params_;
    QString currentPath_;
    ConnectionId connectionId_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> disconnecting_{false};
    mutable std::mutex mutex_;
    mutable std::mutex metaMutex_;
};

} // namespace cove
