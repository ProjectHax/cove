#include "Bookmark.hpp"

#include <QDir>
#include <QFileInfo>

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

Bookmark Bookmark::localFolder(const QString& path, const QString& name) {
    Bookmark bookmark;
    bookmark.setKind(Kind::LocalFolder);
    bookmark.setName(name.trimmed());
    bookmark.setLocalPath(normalizeLocalPath(path));
    return bookmark;
}

QString Bookmark::normalizeLocalPath(const QString& path) {
    QString p = QDir::fromNativeSeparators(path.trimmed());
    if (p.isEmpty()) {
        return {};
    }
    if (p == QLatin1String("~")) {
        p = QDir::homePath();
    } else if (p.startsWith(QLatin1String("~/"))) {
        p = QDir::homePath() + p.mid(1);
    }
    return QDir::cleanPath(p);
}

QString Bookmark::localPathForDisplay() const {
    if (localPath_.isEmpty()) {
        return {};
    }
    const QString path = QDir::cleanPath(localPath_);
    const QString home = QDir::cleanPath(QDir::homePath());
    if (home.size() > 1) {
        if (path == home) {
            return QStringLiteral("~");
        }
        if (path.startsWith(home + QLatin1Char('/'))) {
            return QDir::toNativeSeparators(QLatin1Char('~') + path.mid(home.size()));
        }
    }
    return QDir::toNativeSeparators(path);
}

QString Bookmark::connectionString() const {
    if (isLocalFolder()) {
        return QDir::toNativeSeparators(localPath_);
    }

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
    if (isLocalFolder()) {
        // Unnamed local bookmarks read as the folder's own name ("/" and drive
        // roots have none, so those fall through to the full path).
        const QString folderName = QFileInfo(QDir::cleanPath(localPath_)).fileName();
        if (!folderName.isEmpty()) {
            return folderName;
        }
    }
    return connectionString();
}

bool Bookmark::operator==(const Bookmark& other) const {
    return id_ == other.id_;
}

} // namespace cove
