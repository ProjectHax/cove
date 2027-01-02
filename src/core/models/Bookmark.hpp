#pragma once

#include "core/Types.hpp"
#include <QString>
#include <QUuid>
#include <QDateTime>
#include <QMetaType>
#include <optional>

namespace cove {

class Bookmark {
public:
    // A bookmark either points at a remote server (the default) or at a folder
    // on this computer that opens in the local pane.
    enum class Kind {
        Remote,
        LocalFolder
    };

    Bookmark();
    explicit Bookmark(const QString& name, Protocol protocol, const QString& host);

    // Creates a local-folder bookmark. An empty name falls back to the folder's
    // own name when displayed.
    [[nodiscard]] static Bookmark localFolder(const QString& path, const QString& name = {});

    // Trims, expands a leading "~", and cleans a user-supplied local folder path.
    [[nodiscard]] static QString normalizeLocalPath(const QString& path);

    [[nodiscard]] Kind kind() const { return kind_; }
    void setKind(Kind kind) { kind_ = kind; }
    [[nodiscard]] bool isLocalFolder() const { return kind_ == Kind::LocalFolder; }

    [[nodiscard]] BookmarkId id() const { return id_; }
    void setId(const BookmarkId& id) { id_ = id; }

    [[nodiscard]] const QString& name() const { return name_; }
    void setName(const QString& name) { name_ = name; }

    [[nodiscard]] Protocol protocol() const { return protocol_; }
    void setProtocol(Protocol protocol) { protocol_ = protocol; }

    [[nodiscard]] const QString& host() const { return host_; }
    void setHost(const QString& host) { host_ = host; }

    [[nodiscard]] int port() const { return port_; }
    void setPort(int port) { port_ = port; }

    [[nodiscard]] const QString& username() const { return username_; }
    void setUsername(const QString& username) { username_ = username; }

    [[nodiscard]] const QString& password() const { return password_; }
    void setPassword(const QString& password) { password_ = password; }

    [[nodiscard]] const QString& remotePath() const { return remotePath_; }
    void setRemotePath(const QString& path) { remotePath_ = path; }

    [[nodiscard]] const QString& localPath() const { return localPath_; }
    void setLocalPath(const QString& path) { localPath_ = path; }

    [[nodiscard]] AuthMethod authMethod() const { return authMethod_; }
    void setAuthMethod(AuthMethod method) { authMethod_ = method; }

    [[nodiscard]] const QString& keyPath() const { return keyPath_; }
    void setKeyPath(const QString& path) { keyPath_ = path; }

    [[nodiscard]] const QString& folderId() const { return folderId_; }
    void setFolderId(const QString& id) { folderId_ = id; }

    [[nodiscard]] int sortOrder() const { return sortOrder_; }
    void setSortOrder(int order) { sortOrder_ = order; }

    [[nodiscard]] const QDateTime& lastUsed() const { return lastUsed_; }
    void setLastUsed(const QDateTime& time) { lastUsed_ = time; }

    [[nodiscard]] const QDateTime& createdAt() const { return createdAt_; }
    void setCreatedAt(const QDateTime& time) { createdAt_ = time; }

    [[nodiscard]] const QString& s3Bucket() const { return s3Bucket_; }
    void setS3Bucket(const QString& bucket) { s3Bucket_ = bucket; }

    [[nodiscard]] const QString& s3Region() const { return s3Region_; }
    void setS3Region(const QString& region) { s3Region_ = region; }

    [[nodiscard]] const QString& s3AccessKey() const { return s3AccessKey_; }
    void setS3AccessKey(const QString& key) { s3AccessKey_ = key; }

    [[nodiscard]] const QString& s3SecretKey() const { return s3SecretKey_; }
    void setS3SecretKey(const QString& key) { s3SecretKey_ = key; }

    [[nodiscard]] bool savePassword() const { return savePassword_; }
    void setSavePassword(bool save) { savePassword_ = save; }

    [[nodiscard]] QString connectionString() const;
    [[nodiscard]] QString displayName() const;

    // Local path in native form with the home directory abbreviated to "~".
    [[nodiscard]] QString localPathForDisplay() const;

    bool operator==(const Bookmark& other) const;

private:
    BookmarkId id_;
    Kind kind_ = Kind::Remote;
    QString name_;
    Protocol protocol_ = Protocol::SFTP;
    QString host_;
    int port_ = 22;
    QString username_;
    QString password_;
    QString remotePath_;
    QString localPath_;
    AuthMethod authMethod_ = AuthMethod::Password;
    QString keyPath_;
    QString folderId_;
    int sortOrder_ = 0;
    QDateTime lastUsed_;
    QDateTime createdAt_;
    QString s3Bucket_;
    QString s3Region_;
    QString s3AccessKey_;
    QString s3SecretKey_;
    bool savePassword_ = false;
};

class BookmarkFolder {
public:
    BookmarkFolder() : id_(QUuid::createUuid()) {}
    explicit BookmarkFolder(const QString& name) : id_(QUuid::createUuid()), name_(name) {}

    [[nodiscard]] const QUuid& id() const { return id_; }
    void setId(const QUuid& id) { id_ = id; }

    [[nodiscard]] const QString& name() const { return name_; }
    void setName(const QString& name) { name_ = name; }

    [[nodiscard]] const QString& parentId() const { return parentId_; }
    void setParentId(const QString& id) { parentId_ = id; }

    [[nodiscard]] int sortOrder() const { return sortOrder_; }
    void setSortOrder(int order) { sortOrder_ = order; }

    [[nodiscard]] bool isExpanded() const { return expanded_; }
    void setExpanded(bool expanded) { expanded_ = expanded; }

private:
    QUuid id_;
    QString name_;
    QString parentId_;
    int sortOrder_ = 0;
    bool expanded_ = true;
};

} // namespace cove

Q_DECLARE_METATYPE(cove::Bookmark)
Q_DECLARE_METATYPE(cove::BookmarkFolder)
