#pragma once

#include "protocol/IProtocolHandler.hpp"
#include "protocol/ssh/SshSession.hpp"
#include <libssh2.h>
#include <memory>
#include <mutex>
#include <atomic>

namespace cove {

class ScpHandler : public IProtocolHandler {
    Q_OBJECT

public:
    explicit ScpHandler(QObject* parent = nullptr);
    ~ScpHandler() override;

    Result<bool> connect(const ConnectionParams& params) override;
    void disconnect() override;
    [[nodiscard]] bool isConnected() const override;

    [[nodiscard]] Protocol protocol() const override { return Protocol::SCP; }
    [[nodiscard]] QString protocolName() const override { return QStringLiteral("SCP"); }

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

    [[nodiscard]] bool supportsResume() const override { return false; }
    [[nodiscard]] bool supportsSymlinks() const override { return false; }
    [[nodiscard]] bool supportsPermissions() const override { return true; }

    Result<void> setPermissions(const QString& path, const Permissions& perms) override;
    Result<void> setModifiedTime(const QString& path, const QDateTime& time) override;
    Result<void> setOwner(const QString& path, const QString& owner, const QString& group) override;

    [[nodiscard]] QString currentPath() const override;
    Result<void> changeDirectory(const QString& path) override;

    [[nodiscard]] QString homePath() const override;
    [[nodiscard]] QString serverInfo() const override;

    [[nodiscard]] ConnectionId connectionId() const override { return connectionId_; }

    void setHostKeyVerifyCallback(HostKeyVerifyCallback callback);

private:
    Result<bool> authenticate(const ConnectionParams& params);
    Result<QString> executeCommandLocked(const QString& command);
    std::vector<FileItem> parseLsOutput(const QString& output, const QString& path,
                                        bool includeHidden, const QString& filter);

    SshSessionPtr session_;
    ConnectionParams params_;
    QString currentPath_;
    QString homePath_;
    ConnectionId connectionId_;
    HostKeyVerifyCallback hostKeyCallback_;
    mutable std::mutex mutex_;
    mutable std::mutex metaMutex_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> disconnecting_{false};
};

} // namespace cove
