#pragma once

#include "protocol/IProtocolHandler.hpp"
#include <curl/curl.h>
#include <atomic>
#include <memory>
#include <mutex>

namespace cove {

class FtpHandler : public IProtocolHandler {
    Q_OBJECT

public:
    explicit FtpHandler(QObject* parent = nullptr);
    ~FtpHandler() override;

    Result<bool> connect(const ConnectionParams& params) override;
    void disconnect() override;
    [[nodiscard]] bool isConnected() const override;

    [[nodiscard]] Protocol protocol() const override { return Protocol::FTP; }
    [[nodiscard]] QString protocolName() const override { return QStringLiteral("FTP"); }

    Result<std::vector<FileItem>> listDirectory(const QString& path,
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
    [[nodiscard]] bool supportsPermissions() const override { return true; }

    Result<void> setPermissions(const QString& path, const Permissions& perms) override;
    Result<void> setModifiedTime(const QString& path, const QDateTime& time) override;

    [[nodiscard]] QString currentPath() const override;
    Result<void> changeDirectory(const QString& path) override;

    [[nodiscard]] QString homePath() const override;
    [[nodiscard]] QString serverInfo() const override;

    [[nodiscard]] ConnectionId connectionId() const override { return connectionId_; }

protected:
    virtual bool useTls() const { return false; }
    void cleanupLocked();
    QString buildUrl(const QString& path) const;
    void setupCurl(CURL* curl);
    Result<std::vector<FileItem>> listDirectoryLocked(const QString& path,
                                                      const ListOptions& options);
    Result<FileItem> statLocked(const QString& path, bool* notFound = nullptr);
    std::vector<FileItem> parseDirectoryListing(const QString& listing,
                                                const QString& path,
                                                const ListOptions& options) const;

    static size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata);
    static size_t readCallback(char* buffer, size_t size, size_t nmemb, void* userdata);
    static int progressCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow,
                                curl_off_t ultotal, curl_off_t ulnow);
    static int abortCheckCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow,
                                  curl_off_t ultotal, curl_off_t ulnow);

    CURL* curl_ = nullptr;
    ConnectionParams params_;
    QString currentPath_;
    QString homePath_;
    QString serverInfo_;
    ConnectionId connectionId_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> disconnecting_{false};
    mutable std::mutex mutex_;
    mutable std::mutex metaMutex_;
};

} // namespace cove
