#pragma once

#include "ProtocolTypes.hpp"
#include "core/Types.hpp"
#include "core/Result.hpp"
#include "core/S3Acl.hpp"
#include "core/models/FileItem.hpp"
#include "core/models/Connection.hpp"
#include <QObject>
#include <QString>
#include <vector>
#include <memory>

namespace cove {

class IProtocolHandler : public QObject {
    Q_OBJECT

public:
    explicit IProtocolHandler(QObject* parent = nullptr) : QObject(parent) {}
    ~IProtocolHandler() override;

    virtual Result<bool> connect(const ConnectionParams& params) = 0;
    virtual void disconnect() = 0;
    [[nodiscard]] virtual bool isConnected() const = 0;

    [[nodiscard]] virtual Protocol protocol() const = 0;
    [[nodiscard]] virtual QString protocolName() const = 0;

    virtual Result<std::vector<FileItem>> listDirectory(const QString& path,
                                                         const ListOptions& options = {}) = 0;

    virtual Result<ListResult> listDirectoryPaged(const QString& path,
                                                   const ListOptions& options = {}) {
        auto result = listDirectory(path, options);
        if (result.isOk())
            return ListResult{std::move(result.value()), false, {}};
        return result.error();
    }

    virtual Result<void> createDirectory(const QString& path) = 0;
    virtual Result<void> removeDirectory(const QString& path) = 0;

    virtual Result<void> deleteFile(const QString& path) = 0;
    virtual Result<void> rename(const QString& oldPath, const QString& newPath) = 0;

    virtual Result<FileItem> stat(const QString& path) = 0;
    virtual Result<bool> exists(const QString& path) = 0;

    virtual Result<void> download(const QString& remotePath,
                                   const QString& localPath,
                                   const TransferOptions& options = {},
                                   ProgressCallback progress = nullptr,
                                   CancelToken* cancel = nullptr) = 0;

    virtual Result<void> upload(const QString& localPath,
                                 const QString& remotePath,
                                 const TransferOptions& options = {},
                                 ProgressCallback progress = nullptr,
                                 CancelToken* cancel = nullptr) = 0;

    [[nodiscard]] virtual bool supportsResume() const = 0;
    [[nodiscard]] virtual bool supportsSymlinks() const = 0;
    [[nodiscard]] virtual bool supportsPermissions() const = 0;

    virtual Result<void> setPermissions(const QString& path, const Permissions& perms) = 0;
    virtual Result<void> setModifiedTime(const QString& path, const QDateTime& time) = 0;

    virtual Result<void> setOwner(const QString& path, const QString& owner, const QString& group) {
        return Error(QStringLiteral("Changing ownership not supported by this protocol"));
    }

    [[nodiscard]] virtual bool supportsAcl() const { return false; }
    virtual Result<S3Acl> getAcl(const QString& path) {
        return Error(QStringLiteral("ACL operations not supported by this protocol"));
    }
    virtual Result<void> setAcl(const QString& path, const S3Acl& acl) {
        return Error(QStringLiteral("ACL operations not supported by this protocol"));
    }

    [[nodiscard]] virtual QString currentPath() const = 0;
    virtual Result<void> changeDirectory(const QString& path) = 0;

    [[nodiscard]] virtual QString homePath() const = 0;
    [[nodiscard]] virtual QString serverInfo() const { return {}; }

    [[nodiscard]] virtual ConnectionId connectionId() const = 0;

Q_SIGNALS:
    void connected();
    void disconnected();
    void error(const QString& message);
    void progressChanged(FileSize transferred, FileSize total);
    void directoryChanged(const QString& path);

protected:
    void emitConnected() { Q_EMIT connected(); }
    void emitDisconnected() { Q_EMIT disconnected(); }
    void emitError(const QString& msg) { Q_EMIT error(msg); }
    void emitProgress(FileSize transferred, FileSize total) {
        Q_EMIT progressChanged(transferred, total);
    }
    void emitDirectoryChanged(const QString& path) {
        Q_EMIT directoryChanged(path);
    }
};

using ProtocolHandlerPtr = std::shared_ptr<IProtocolHandler>;

} // namespace cove
