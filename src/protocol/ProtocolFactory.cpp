#include "ProtocolFactory.hpp"
#include "handlers/FtpHandler.hpp"
#include "handlers/FtpsHandler.hpp"
#include "handlers/SftpHandler.hpp"
#include "handlers/ScpHandler.hpp"
#include "handlers/S3Handler.hpp"
#ifdef COVE_HAVE_WEBDAV
#include "handlers/WebDavHandler.hpp"
#endif

namespace cove {

ProtocolHandlerPtr ProtocolFactory::create(Protocol protocol) {
    switch (protocol) {
        case Protocol::FTP:
            return std::make_shared<FtpHandler>(nullptr);
        case Protocol::FTPS:
            return std::make_shared<FtpsHandler>(nullptr);
        case Protocol::SFTP:
            return std::make_shared<SftpHandler>(nullptr);
        case Protocol::SCP:
            return std::make_shared<ScpHandler>(nullptr);
        case Protocol::S3:
            return std::make_shared<S3Handler>(nullptr);
#ifdef COVE_HAVE_WEBDAV
        case Protocol::WebDAV:
            return std::make_shared<WebDavHandler>(false, nullptr);
        case Protocol::WebDAVS:
            return std::make_shared<WebDavHandler>(true, nullptr);
#else
        case Protocol::WebDAV:
        case Protocol::WebDAVS:
            return nullptr;
#endif
    }
    return nullptr;
}

bool ProtocolFactory::isSupported(Protocol protocol) {
    switch (protocol) {
        case Protocol::FTP:
        case Protocol::FTPS:
        case Protocol::SFTP:
        case Protocol::SCP:
        case Protocol::S3:
            return true;
        case Protocol::WebDAV:
        case Protocol::WebDAVS:
#ifdef COVE_HAVE_WEBDAV
            return true;
#else
            return false;
#endif
    }
    return false;
}

QStringList ProtocolFactory::supportedProtocols() {
    QStringList list = {
        QStringLiteral("sftp"),
        QStringLiteral("scp"),
        QStringLiteral("ftp"),
        QStringLiteral("ftps"),
        QStringLiteral("s3")
    };
#ifdef COVE_HAVE_WEBDAV
    list << QStringLiteral("webdav") << QStringLiteral("webdavs");
#endif
    return list;
}

QString ProtocolFactory::protocolDisplayName(Protocol protocol) {
    switch (protocol) {
        case Protocol::FTP: return QStringLiteral("FTP");
        case Protocol::FTPS: return QStringLiteral("FTPS (FTP over TLS)");
        case Protocol::SFTP: return QStringLiteral("SFTP (SSH File Transfer)");
        case Protocol::SCP: return QStringLiteral("SCP (Secure Copy)");
        case Protocol::S3: return QStringLiteral("Amazon S3");
        case Protocol::WebDAV: return QStringLiteral("WebDAV");
        case Protocol::WebDAVS: return QStringLiteral("WebDAV over HTTPS");
    }
    return QStringLiteral("Unknown");
}

QString ProtocolFactory::protocolDescription(Protocol protocol) {
    switch (protocol) {
        case Protocol::FTP:
            return QStringLiteral("Standard FTP protocol (unencrypted)");
        case Protocol::FTPS:
            return QStringLiteral("FTP with TLS/SSL encryption");
        case Protocol::SFTP:
            return QStringLiteral("Secure file transfer over SSH");
        case Protocol::SCP:
            return QStringLiteral("Secure copy over SSH (legacy)");
        case Protocol::S3:
            return QStringLiteral("Amazon S3 or compatible object storage");
        case Protocol::WebDAV:
            return QStringLiteral("Web Distributed Authoring and Versioning");
        case Protocol::WebDAVS:
            return QStringLiteral("WebDAV with HTTPS encryption");
    }
    return {};
}

} // namespace cove
