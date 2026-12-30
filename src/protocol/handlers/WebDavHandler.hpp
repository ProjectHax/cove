#pragma once

#include "protocol/IProtocolHandler.hpp"
#include <neon/ne_session.h>
#include <neon/ne_request.h>
#include <neon/ne_props.h>
#include <atomic>
#include <memory>
#include <mutex>

namespace cove {

class WebDavHandler : public IProtocolHandler {
    Q_OBJECT

public:
    explicit WebDavHandler(bool useHttps = false, QObject* parent = nullptr);
    ~WebDavHandler() override;

    Result<bool> connect(const ConnectionParams& params) override;
    void disconnect() override;
    [[nodiscard]] bool isConnected() const override;

    [[nodiscard]] Protocol protocol() const override {
        return useHttps_ ? Protocol::WebDAVS : Protocol::WebDAV;
    }
    [[nodiscard]] QString protocolName() const override {
        return useHttps_ ? QStringLiteral("WebDAVS") : QStringLiteral("WebDAV");
    }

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
    [[nodiscard]] bool supportsPermissions() const override { return false; }

    Result<void> setPermissions(const QString& path, const Permissions& perms) override;
    Result<void> setModifiedTime(const QString& path, const QDateTime& time) override;

    [[nodiscard]] QString currentPath() const override;
    Result<void> changeDirectory(const QString& path) override;

    [[nodiscard]] QString homePath() const override { return QStringLiteral("/"); }
    [[nodiscard]] QString serverInfo() const override;

    [[nodiscard]] ConnectionId connectionId() const override { return connectionId_; }

private:
    void cleanupLocked();
    QString buildPathLocked(const QString& path) const;
    Result<FileItem> statLocked(const QString& path, bool* notFound = nullptr);
    QString neonErrorString() const;

    static int authCallback(void* userdata, const char* realm, int attempt,
                            char* username, char* password);
    static void propfindCallback(void* userdata, const ne_uri* uri,
                                 const ne_prop_result_set* results);

    ne_session* session_ = nullptr;
    ConnectionParams params_;
    QString currentPath_;
    QString serverInfo_;
    ConnectionId connectionId_;
    bool useHttps_ = false;
    std::atomic<bool> connected_{false};
    std::atomic<bool> disconnecting_{false};
    mutable std::mutex mutex_;
    mutable std::mutex metaMutex_;
};

} // namespace cove
