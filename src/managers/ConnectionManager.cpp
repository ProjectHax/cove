#include "ConnectionManager.hpp"
#include "CredentialManager.hpp"
#include "TransferManager.hpp"
#include "core/config/Config.hpp"
#include "protocol/ProtocolFactory.hpp"
#include <QDebug>

namespace cove {

ConnectionManager& ConnectionManager::instance() {
    static ConnectionManager instance;
    return instance;
}

ConnectionManager::ConnectionManager(QObject* parent)
    : QObject(parent)
{
}

ConnectionManager::~ConnectionManager() {
    blockSignals(true);
    disconnectAll();
}

Result<ConnectionId> ConnectionManager::connect(const ConnectionParams& params,
                                                const QString& preferredRemotePath) {
    auto handler = ProtocolFactory::create(params.protocol);
    if (!handler) {
        return Error(QStringLiteral("Protocol not supported or failed to create handler"));
    }

    ConnectionParams effectiveParams = params;
    if (effectiveParams.timeout <= 0) {
        effectiveParams.timeout = Config::instance().connectionTimeout();
    }

    auto connectResult = handler->connect(effectiveParams);
    if (!connectResult) {
        return connectResult.error();
    }

    const QString trimmedPreferred = preferredRemotePath.trimmed();
    if (!trimmedPreferred.isEmpty() && trimmedPreferred != handler->currentPath()) {
        // Best-effort jump to remembered remote path; fall back silently to the
        // bookmark/server default if that folder no longer exists on the server.
        auto cdRes = handler->changeDirectory(trimmedPreferred);
        if (!cdRes) {
            qDebug() << "Remembered remote path unavailable, staying at"
                     << handler->currentPath() << ":" << cdRes.error().message;
        }
    }

    ConnectionId id = handler->connectionId();

    Connection conn(effectiveParams);
    conn.setId(id);
    conn.setState(ConnectionState::Connected);
    conn.setCurrentPath(handler->currentPath());
    conn.setHomePath(handler->homePath());
    conn.setServerBanner(handler->serverInfo());

    ConnectionEntry entry{conn, handler};
    connections_.insert(id, entry);

    QObject::connect(handler.get(), &IProtocolHandler::error, this,
        [this, id](const QString& msg) {
            Q_EMIT connectionError(id, msg);
        });

    QObject::connect(handler.get(), &IProtocolHandler::directoryChanged, this,
        [this, id](const QString& newPath) {
            auto it = connections_.find(id);
            if (it != connections_.end()) {
                it->connection.setCurrentPath(newPath);
            }
        });

    QObject::connect(handler.get(), &IProtocolHandler::disconnected, this,
        [this, id]() {
            if (!connections_.contains(id)) {
                return;
            }
            connections_.remove(id);
            TransferManager::instance().cancelTransfersForConnection(id);
            Q_EMIT connectionClosed(id);
            Q_EMIT connectionStateChanged(id, ConnectionState::Disconnected);
        });

    Q_EMIT connectionEstablished(id);
    Q_EMIT connectionStateChanged(id, ConnectionState::Connected);

    return id;
}

Result<ConnectionId> ConnectionManager::connectBookmark(const Bookmark& bookmark,
                                                         const QString& password,
                                                         const QString& preferredRemotePath,
                                                         int timeoutOverride) {
    if (bookmark.isLocalFolder()) {
        return Error(QStringLiteral("\"%1\" is a local folder bookmark and has no server to connect to")
                     .arg(bookmark.displayName()));
    }

    ConnectionParams params;
    params.protocol = bookmark.protocol();
    params.bookmarkId = bookmark.id();
    params.label = bookmark.name().trimmed();
    params.host = bookmark.host();
    params.port = bookmark.port();
    params.username = bookmark.username();
    params.authMethod = bookmark.authMethod();
    params.keyPath = bookmark.keyPath();
    params.remotePath = bookmark.remotePath();
    params.s3Bucket = bookmark.s3Bucket();
    params.s3Region = bookmark.s3Region();
    params.s3AccessKey = bookmark.s3AccessKey();
    params.s3SecretKey = bookmark.s3SecretKey();
    const auto& cfg = Config::instance();
    params.timeout = timeoutOverride > 0 ? timeoutOverride : cfg.connectionTimeout();
    params.passiveMode = cfg.ftpPassiveMode();
    params.verifyHostKey = cfg.verifyHostKeys();

    if (bookmark.protocol() == Protocol::S3) {
        if (!password.isEmpty()) {
            params.s3SecretKey = password;
        } else if (params.s3SecretKey.isEmpty() && bookmark.savePassword()) {
            auto credResult = CredentialManager::instance().getS3Secret(bookmark.id());
            if (credResult) {
                params.s3SecretKey = credResult.value();
            } else if (credResult.error().code != 0) {
                qWarning() << "Failed to retrieve S3 secret from keyring:"
                           << credResult.error().message;
            }
        }
    } else {
        if (!password.isEmpty()) {
            params.password = password;
        } else if (!bookmark.password().isEmpty()) {
            params.password = bookmark.password();
        } else if (bookmark.savePassword()) {
            auto credResult = CredentialManager::instance().getCredential(bookmark.id());
            if (credResult) {
                params.password = credResult.value();
            } else if (credResult.error().code != 0) {
                qWarning() << "Failed to retrieve password from keyring:"
                           << credResult.error().message;
            }
        }
    }

    return connect(params, preferredRemotePath);
}

Result<void> ConnectionManager::disconnect(const ConnectionId& id) {
    auto it = connections_.find(id);
    if (it == connections_.end()) {
        return Error(QStringLiteral("Connection not found"));
    }

    // Extract handler and remove map entry BEFORE calling disconnect() to avoid
    // iterator invalidation / re-entrant callback issues
    ProtocolHandlerPtr handler = std::move(it->handler);
    connections_.erase(it);

    if (handler) {
        QObject::disconnect(handler.get(), nullptr, this, nullptr);
    }

    TransferManager::instance().cancelTransfersForConnection(id);

    if (handler) {
        handler->disconnect();
    }

    Q_EMIT connectionClosed(id);
    Q_EMIT connectionStateChanged(id, ConnectionState::Disconnected);

    return Ok();
}

void ConnectionManager::disconnectAll() {
    const QList<ConnectionId> ids = connections_.keys();
    for (const ConnectionId& id : ids) {
        disconnect(id);
    }
}

bool ConnectionManager::isConnected(const ConnectionId& id) const {
    auto it = connections_.find(id);
    if (it != connections_.end() && it->handler) {
        return it->handler->isConnected();
    }
    return false;
}

std::optional<Connection> ConnectionManager::getConnection(const ConnectionId& id) const {
    auto it = connections_.find(id);
    if (it != connections_.end()) {
        return it->connection;
    }
    return std::nullopt;
}

ProtocolHandlerPtr ConnectionManager::getHandler(const ConnectionId& id) const {
    auto it = connections_.find(id);
    if (it != connections_.end()) {
        return it->handler;
    }
    return nullptr;
}

std::vector<Connection> ConnectionManager::activeConnections() const {
    std::vector<Connection> result;
    result.reserve(static_cast<size_t>(connections_.size()));
    for (auto it = connections_.begin(); it != connections_.end(); ++it) {
        result.push_back(it->connection);
    }
    return result;
}

} // namespace cove
