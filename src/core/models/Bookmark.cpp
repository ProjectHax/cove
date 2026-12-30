#include "Bookmark.hpp"

namespace cove {

Bookmark::Bookmark()
    : id_(QUuid::createUuid())
    , createdAt_(QDateTime::currentDateTime())
{
}

Bookmark::Bookmark(const QString& name, Protocol protocol, const QString& host)
    : id_(QUuid::createUuid())
    , name_(name)
    , protocol_(protocol)
    , host_(host)
    , port_(defaultPort(protocol))
    , createdAt_(QDateTime::currentDateTime())
{
}

QString Bookmark::connectionString() const {
    QString result = protocolToString(protocol_) + QStringLiteral("://");

    if (protocol_ == Protocol::S3 && host_.isEmpty()) {
        if (!s3Bucket_.isEmpty()) {
            result += s3Bucket_;
        } else {
            result += QStringLiteral("s3.") + (s3Region_.isEmpty() ? QStringLiteral("us-east-1") : s3Region_) +
                      QStringLiteral(".amazonaws.com");
        }
    } else {
        if (!username_.isEmpty()) {
            result += username_ + QLatin1Char('@');
        }

        if (host_.contains(QLatin1Char(':')) && !host_.startsWith(QLatin1Char('['))) {
            result += QLatin1Char('[') + host_ + QLatin1Char(']');
        } else {
            result += host_;
        }

        if (port_ > 0 && port_ != defaultPort(protocol_)) {
            result += QLatin1Char(':') + QString::number(port_);
        }
    }

    if (!remotePath_.isEmpty()) {
        if (!remotePath_.startsWith(QLatin1Char('/'))) {
            result += QLatin1Char('/');
        }
        result += remotePath_;
    }

    return result;
}

QString Bookmark::displayName() const {
    if (!name_.isEmpty()) {
        return name_;
    }
    return connectionString();
}

bool Bookmark::operator==(const Bookmark& other) const {
    return id_ == other.id_;
}

} // namespace cove
