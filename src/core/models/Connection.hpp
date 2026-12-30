#pragma once

#include "core/Types.hpp"
#include <QString>
#include <QUuid>
#include <QDateTime>
#include <QMetaType>

namespace cove {

struct ConnectionStats {
    FileSize bytesUploaded = 0;
    FileSize bytesDownloaded = 0;
    int filesTransferred = 0;
    int directoriesListed = 0;
    QDateTime connectedAt;
};

struct ConnectionParams {
    Protocol protocol = Protocol::SFTP;
    BookmarkId bookmarkId;
    QString label;
    QString host;
    int port = 22;
    QString username;
    QString password;
    AuthMethod authMethod = AuthMethod::Password;
    QString keyPath;
    QString keyPassphrase;
    QString remotePath;
    QString s3Bucket;
    QString s3Region;
    QString s3AccessKey;
    QString s3SecretKey;
    int timeout = 0;
    bool passiveMode = true;
    bool verifyHostKey = true;
};

class Connection {
public:
    Connection();
    explicit Connection(const ConnectionParams& params);

    [[nodiscard]] ConnectionId id() const { return id_; }
    void setId(const ConnectionId& id) { id_ = id; }

    [[nodiscard]] Protocol protocol() const { return protocol_; }
    void setProtocol(Protocol protocol) { protocol_ = protocol; }

    [[nodiscard]] ConnectionState state() const { return state_; }
    void setState(ConnectionState state) { state_ = state; }

    [[nodiscard]] const BookmarkId& bookmarkId() const { return bookmarkId_; }
    void setBookmarkId(const BookmarkId& id) { bookmarkId_ = id; }

    [[nodiscard]] const QString& label() const { return label_; }
    void setLabel(const QString& label) { label_ = label.trimmed(); }

    [[nodiscard]] const QString& host() const { return host_; }
    void setHost(const QString& host) { host_ = host; }

    [[nodiscard]] const QString& s3Bucket() const { return s3Bucket_; }
    void setS3Bucket(const QString& bucket) { s3Bucket_ = bucket; }

    [[nodiscard]] int port() const { return port_; }
    void setPort(int port) { port_ = port; }

    [[nodiscard]] const QString& username() const { return username_; }
    void setUsername(const QString& username) { username_ = username; }

    [[nodiscard]] const QString& currentPath() const { return currentPath_; }
    void setCurrentPath(const QString& path) { currentPath_ = path; }

    [[nodiscard]] const QString& homePath() const { return homePath_; }
    void setHomePath(const QString& path) { homePath_ = path; }

    [[nodiscard]] const ConnectionStats& stats() const { return stats_; }
    ConnectionStats& stats() { return stats_; }

    [[nodiscard]] const QString& errorMessage() const { return errorMessage_; }
    void setErrorMessage(const QString& msg) { errorMessage_ = msg; }

    [[nodiscard]] const QString& serverBanner() const { return serverBanner_; }
    void setServerBanner(const QString& banner) { serverBanner_ = banner; }

    [[nodiscard]] bool isConnected() const { return state_ == ConnectionState::Connected; }
    [[nodiscard]] bool isConnecting() const { return state_ == ConnectionState::Connecting; }
    [[nodiscard]] bool hasError() const { return state_ == ConnectionState::Error; }

    [[nodiscard]] QString displayName() const;
    [[nodiscard]] QString endpointDisplayName() const;
    [[nodiscard]] QString stateString() const;

    bool operator==(const Connection& other) const;

private:
    ConnectionId id_;
    Protocol protocol_ = Protocol::SFTP;
    ConnectionState state_ = ConnectionState::Disconnected;
    BookmarkId bookmarkId_;
    QString label_;
    QString host_;
    QString s3Bucket_;
    int port_ = 22;
    QString username_;
    QString currentPath_;
    QString homePath_;
    ConnectionStats stats_;
    QString errorMessage_;
    QString serverBanner_;
};

} // namespace cove

Q_DECLARE_METATYPE(cove::Connection)
Q_DECLARE_METATYPE(cove::ConnectionParams)
