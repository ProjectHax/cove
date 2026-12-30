#pragma once

#include "core/Result.hpp"
#include "core/models/Bookmark.hpp"
#include "core/models/Connection.hpp"
#include "protocol/IProtocolHandler.hpp"
#include <QMap>
#include <QObject>
#include <QString>
#include <memory>

namespace cove {

class ConnectionManager : public QObject {
    Q_OBJECT

public:
    static ConnectionManager& instance();

    ConnectionManager(const ConnectionManager&) = delete;
    ConnectionManager& operator=(const ConnectionManager&) = delete;

    Result<ConnectionId> connect(const ConnectionParams& params,
                                 const QString& preferredRemotePath = {});
    Result<ConnectionId> connectBookmark(const Bookmark& bookmark,
                                         const QString& password = {},
                                         const QString& preferredRemotePath = {},
                                         int timeoutOverride = 0);
    Result<void> disconnect(const ConnectionId& id);
    void disconnectAll();

    [[nodiscard]] bool isConnected(const ConnectionId& id) const;
    [[nodiscard]] std::optional<Connection> getConnection(const ConnectionId& id) const;
    [[nodiscard]] ProtocolHandlerPtr getHandler(const ConnectionId& id) const;
    [[nodiscard]] std::vector<Connection> activeConnections() const;

    [[nodiscard]] int connectionCount() const { return connections_.size(); }

Q_SIGNALS:
    void connectionEstablished(const ConnectionId& id);
    void connectionClosed(const ConnectionId& id);
    void connectionError(const ConnectionId& id, const QString& error);
    void connectionStateChanged(const ConnectionId& id, ConnectionState state);

private:
    ConnectionManager(QObject* parent = nullptr);
    ~ConnectionManager() override;

    struct ConnectionEntry {
        Connection connection;
        ProtocolHandlerPtr handler;
    };

    QMap<ConnectionId, ConnectionEntry> connections_;
};

} // namespace cove
