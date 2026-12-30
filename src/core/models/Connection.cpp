#include "Connection.hpp"

namespace cove {

Connection::Connection()
    : id_(QUuid::createUuid())
{
}

Connection::Connection(const ConnectionParams& params)
    : id_(QUuid::createUuid())
    , protocol_(params.protocol)
    , bookmarkId_(params.bookmarkId)
    , label_(params.label.trimmed())
    , host_(params.host)
    , s3Bucket_(params.s3Bucket)
    , port_(params.port)
    , username_(params.username)
    , currentPath_(params.remotePath)
{
}

QString Connection::displayName() const {
    if (!label_.isEmpty()) {
        return label_;
    }
    return endpointDisplayName();
}

QString Connection::endpointDisplayName() const {
    if (host_.isEmpty()) {
        if (!s3Bucket_.isEmpty()) {
            return s3Bucket_;
        }
        return serverBanner_;
    }

    QString result;
    if (!username_.isEmpty()) {
        result = username_ + QLatin1Char('@');
    }
    if (host_.contains(QLatin1Char(':')) && !host_.startsWith(QLatin1Char('['))) {
        result += QLatin1Char('[') + host_ + QLatin1Char(']');
    } else {
        result += host_;
    }
    if (port_ > 0 && port_ != defaultPort(protocol_)) {
        result += QLatin1Char(':') + QString::number(port_);
    }
    return result;
}

QString Connection::stateString() const {
    switch (state_) {
        case ConnectionState::Disconnected: return QStringLiteral("Disconnected");
        case ConnectionState::Connecting: return QStringLiteral("Connecting");
        case ConnectionState::Connected: return QStringLiteral("Connected");
        case ConnectionState::Disconnecting: return QStringLiteral("Disconnecting");
        case ConnectionState::Error: return QStringLiteral("Error");
    }
    return QStringLiteral("Unknown");
}

bool Connection::operator==(const Connection& other) const {
    return id_ == other.id_;
}

} // namespace cove
