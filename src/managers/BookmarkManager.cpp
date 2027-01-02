#include "BookmarkManager.hpp"
#include "CredentialManager.hpp"
#include "core/config/Config.hpp"
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QXmlStreamReader>
#include <algorithm>

namespace cove {

namespace {

bool readNonNegativeInt(const QString& s, qsizetype& pos, int& out) {
    if (pos >= s.size() || !s[pos].isDigit()) {
        return false;
    }
    long long val = 0;
    while (pos < s.size() && s[pos].isDigit()) {
        val = val * 10 + (s[pos].unicode() - '0');
        if (val > 1000000) {
            return false;
        }
        ++pos;
    }
    out = static_cast<int>(val);
    return true;
}

} // namespace

QString BookmarkManager::decodeFileZillaRemoteDir(const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1Char('/'))) {
        return trimmed;
    }

    // FileZilla format: "<serverType> <prefixLen> [<prefix>] (<segLen> <seg>)*"
    qsizetype pos = 0;
    int serverType = 0;
    if (!readNonNegativeInt(trimmed, pos, serverType)) {
        return trimmed;
    }
    if (pos >= trimmed.size() || trimmed[pos] != QLatin1Char(' ')) {
        return trimmed;
    }
    ++pos;

    int prefixLen = 0;
    if (!readNonNegativeInt(trimmed, pos, prefixLen)) {
        return trimmed;
    }

    QString prefix;
    if (prefixLen > 0) {
        if (pos >= trimmed.size() || trimmed[pos] != QLatin1Char(' ')) {
            return trimmed;
        }
        ++pos;
        if (pos + prefixLen > trimmed.size()) {
            return trimmed;
        }
        prefix = trimmed.mid(pos, prefixLen);
        pos += prefixLen;
    }

    QStringList segments;
    while (pos < trimmed.size()) {
        if (trimmed[pos] != QLatin1Char(' ')) {
            return trimmed;
        }
        ++pos;
        if (pos >= trimmed.size()) {
            break;
        }

        int segLen = 0;
        if (!readNonNegativeInt(trimmed, pos, segLen)) {
            return trimmed;
        }
        if (segLen == 0) {
            continue;
        }
        if (pos >= trimmed.size() || trimmed[pos] != QLatin1Char(' ')) {
            return trimmed;
        }
        ++pos;
        if (pos + segLen > trimmed.size()) {
            return trimmed;
        }
        segments.append(trimmed.mid(pos, segLen));
        pos += segLen;
    }

    QString decoded;
    if (!prefix.isEmpty()) {
        decoded = prefix;
        if (!decoded.endsWith(QLatin1Char('/'))) {
            decoded += QLatin1Char('/');
        }
        decoded += segments.join(QLatin1Char('/'));
    } else {
        decoded = QLatin1Char('/') + segments.join(QLatin1Char('/'));
    }
    return decoded;
}

BookmarkManager& BookmarkManager::instance() {
    static BookmarkManager instance;
    return instance;
}

BookmarkManager::BookmarkManager(QObject* parent)
    : QObject(parent)
    , filePath_(Config::instance().bookmarksFile())
{
    load();
}

BookmarkManager::~BookmarkManager() {
    if (loadedSuccessfully_ && dirty_) {
        save();
    }
}

void BookmarkManager::syncSecretsToKeyring(Bookmark& bookmark) {
    if (bookmark.savePassword()) {
        if (!bookmark.password().isEmpty()) {
            auto res = CredentialManager::instance().setCredential(bookmark.id(), bookmark.password());
            if (res.isOk()) {
                bookmark.setPassword({});
            } else {
                qWarning() << "Could not store bookmark password in keyring:" << res.error().message;
            }
        }
        if (!bookmark.s3SecretKey().isEmpty()) {
            auto res = CredentialManager::instance().setS3Secret(bookmark.id(), bookmark.s3SecretKey());
            if (res.isOk()) {
                bookmark.setS3SecretKey({});
            } else {
                qWarning() << "Could not store S3 secret key in keyring:" << res.error().message;
            }
        }
    } else {
        bookmark.setPassword({});
        bookmark.setS3SecretKey({});
        deleteSecretsFromKeyring(bookmark.id());
    }
}

void BookmarkManager::prepareSecretsForStorage(Bookmark& bookmark, bool mayHaveStoredSecrets) {
    if (!bookmark.isLocalFolder()) {
        syncSecretsToKeyring(bookmark);
        return;
    }

    // Local folders have no credentials; only touch the keyring when the
    // bookmark used to be a remote one that may have left secrets behind.
    bookmark.setPassword({});
    bookmark.setS3SecretKey({});
    bookmark.setSavePassword(false);
    if (mayHaveStoredSecrets) {
        deleteSecretsFromKeyring(bookmark.id());
    }
}

void BookmarkManager::deleteSecretsFromKeyring(const BookmarkId& id) {
    CredentialManager::instance().deleteCredential(id);
    CredentialManager::instance().deleteS3Secret(id);
}

Result<void> BookmarkManager::load() {
    QFile file(filePath_);
    if (!file.exists()) {
        loadedSuccessfully_ = true;
        dirty_ = false;
        return Ok();
    }

    if (!file.open(QIODevice::ReadOnly)) {
        loadedSuccessfully_ = false;
        return Error(QStringLiteral("Failed to open bookmarks file: %1").arg(file.errorString()));
    }

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();

    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        loadedSuccessfully_ = false;
        return Error(QStringLiteral("Failed to parse bookmarks: %1")
                     .arg(parseError.error != QJsonParseError::NoError
                              ? parseError.errorString()
                              : QStringLiteral("Root JSON value is not an object")));
    }

    QJsonObject root = doc.object();

    bool migratedLegacySecrets = false;
    bookmarks_.clear();
    QJsonArray bookmarksArray = root[QStringLiteral("bookmarks")].toArray();
    for (const QJsonValue& value : bookmarksArray) {
        if (!value.isObject()) continue;
        bool hadSecrets = false;
        Bookmark bm = bookmarkFromJson(value.toObject(), &hadSecrets);
        if (hadSecrets) {
            migratedLegacySecrets = true;
            syncSecretsToKeyring(bm);
        }
        bookmarks_.push_back(std::move(bm));
    }

    folders_.clear();
    QJsonArray foldersArray = root[QStringLiteral("folders")].toArray();
    for (const QJsonValue& value : foldersArray) {
        if (!value.isObject()) continue;
        folders_.push_back(folderFromJson(value.toObject()));
    }

    loadedSuccessfully_ = true;
    dirty_ = false;

    if (migratedLegacySecrets) {
        // Re-save scrubbed JSON so plaintext passwords are removed from disk immediately
        save();
    }

    Q_EMIT dataChanged();
    return Ok();
}

Result<void> BookmarkManager::save() {
    QJsonObject root;

    QJsonArray bookmarksArray;
    for (const Bookmark& bookmark : bookmarks_) {
        bookmarksArray.append(bookmarkToJson(bookmark));
    }
    root[QStringLiteral("bookmarks")] = bookmarksArray;

    QJsonArray foldersArray;
    for (const BookmarkFolder& folder : folders_) {
        foldersArray.append(folderToJson(folder));
    }
    root[QStringLiteral("folders")] = foldersArray;
    root[QStringLiteral("version")] = 1;

    QSaveFile file(filePath_);
    if (!file.open(QIODevice::WriteOnly)) {
        return Error(QStringLiteral("Failed to open bookmarks file: %1").arg(file.errorString()));
    }

    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        return Error(QStringLiteral("Failed to write bookmarks file: %1").arg(file.errorString()));
    }

    if (!file.commit()) {
        return Error(QStringLiteral("Failed to commit bookmarks file: %1").arg(file.errorString()));
    }

    QFile::setPermissions(filePath_, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    loadedSuccessfully_ = true;
    dirty_ = false;
    return Ok();
}

std::optional<Bookmark> BookmarkManager::findById(const BookmarkId& id) const {
    auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(),
        [&id](const Bookmark& b) { return b.id() == id; });
    if (it != bookmarks_.end()) {
        return *it;
    }
    return std::nullopt;
}

std::optional<Bookmark> BookmarkManager::findByName(const QString& name) const {
    auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(),
        [&name](const Bookmark& b) { return b.name() == name; });
    if (it != bookmarks_.end()) {
        return *it;
    }
    return std::nullopt;
}

std::vector<Bookmark> BookmarkManager::findByFolder(const QString& folderId) const {
    std::vector<Bookmark> result;
    std::copy_if(bookmarks_.begin(), bookmarks_.end(), std::back_inserter(result),
        [&folderId](const Bookmark& b) { return b.folderId() == folderId; });
    return result;
}

std::vector<Bookmark> BookmarkManager::findByProtocol(Protocol protocol) const {
    std::vector<Bookmark> result;
    std::copy_if(bookmarks_.begin(), bookmarks_.end(), std::back_inserter(result),
        [protocol](const Bookmark& b) { return !b.isLocalFolder() && b.protocol() == protocol; });
    return result;
}

std::optional<Bookmark> BookmarkManager::findLocalFolder(const QString& path) const {
    const QString target = Bookmark::normalizeLocalPath(path);
    if (target.isEmpty()) {
        return std::nullopt;
    }
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(),
        [&target, cs](const Bookmark& b) {
            return b.isLocalFolder() &&
                   Bookmark::normalizeLocalPath(b.localPath()).compare(target, cs) == 0;
        });
    if (it != bookmarks_.end()) {
        return *it;
    }
    return std::nullopt;
}

Result<void> BookmarkManager::addBookmark(const Bookmark& bookmark) {
    if (findById(bookmark.id()).has_value()) {
        return Error(QStringLiteral("Bookmark already exists"));
    }

    Bookmark stored = bookmark;
    if (stored.id().isNull()) {
        stored.setId(QUuid::createUuid());
    }
    prepareSecretsForStorage(stored, false);

    bookmarks_.push_back(stored);
    dirty_ = true;
    Q_EMIT bookmarkAdded(stored);
    Q_EMIT dataChanged();
    return save();
}

Result<void> BookmarkManager::updateBookmark(const Bookmark& bookmark) {
    auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(),
        [&bookmark](const Bookmark& b) { return b.id() == bookmark.id(); });

    if (it == bookmarks_.end()) {
        return Error(QStringLiteral("Bookmark not found"));
    }

    Bookmark stored = bookmark;
    prepareSecretsForStorage(stored, !it->isLocalFolder());

    *it = stored;
    dirty_ = true;
    Q_EMIT bookmarkUpdated(stored);
    Q_EMIT dataChanged();
    return save();
}

Result<void> BookmarkManager::removeBookmark(const BookmarkId& id) {
    auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(),
        [&id](const Bookmark& b) { return b.id() == id; });

    if (it == bookmarks_.end()) {
        return Error(QStringLiteral("Bookmark not found"));
    }

    bookmarks_.erase(it);
    deleteSecretsFromKeyring(id);
    dirty_ = true;
    Q_EMIT bookmarkRemoved(id);
    Q_EMIT dataChanged();
    return save();
}

Result<void> BookmarkManager::addFolder(const BookmarkFolder& folder) {
    if (findFolderById(folder.id()).has_value()) {
        return Error(QStringLiteral("Folder already exists"));
    }

    BookmarkFolder stored = folder;
    if (stored.id().isNull()) {
        stored.setId(QUuid::createUuid());
    }

    folders_.push_back(stored);
    dirty_ = true;
    Q_EMIT folderAdded(stored);
    Q_EMIT dataChanged();
    return save();
}

Result<void> BookmarkManager::updateFolder(const BookmarkFolder& folder) {
    auto it = std::find_if(folders_.begin(), folders_.end(),
        [&folder](const BookmarkFolder& f) { return f.id() == folder.id(); });

    if (it == folders_.end()) {
        return Error(QStringLiteral("Folder not found"));
    }

    *it = folder;
    dirty_ = true;
    Q_EMIT folderUpdated(folder);
    Q_EMIT dataChanged();
    return save();
}

Result<void> BookmarkManager::removeFolder(const QUuid& id) {
    auto it = std::find_if(folders_.begin(), folders_.end(),
        [&id](const BookmarkFolder& f) { return f.id() == id; });

    if (it == folders_.end()) {
        return Error(QStringLiteral("Folder not found"));
    }

    const QString removedIdStr = id.toString();
    const QString parentIdStr = it->parentId();
    folders_.erase(it);

    // Reparent child folders and bookmarks to the removed folder's parent (or root)
    for (auto& folder : folders_) {
        if (folder.parentId() == removedIdStr) {
            folder.setParentId(parentIdStr);
        }
    }
    for (auto& bm : bookmarks_) {
        if (bm.folderId() == removedIdStr) {
            bm.setFolderId(parentIdStr);
        }
    }

    dirty_ = true;
    Q_EMIT folderRemoved(id);
    Q_EMIT dataChanged();
    return save();
}

std::optional<BookmarkFolder> BookmarkManager::findFolderById(const QUuid& id) const {
    auto it = std::find_if(folders_.begin(), folders_.end(),
        [&id](const BookmarkFolder& f) { return f.id() == id; });
    if (it != folders_.end()) {
        return *it;
    }
    return std::nullopt;
}

void BookmarkManager::updateLastUsed(const BookmarkId& id) {
    auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(),
        [&id](const Bookmark& b) { return b.id() == id; });

    if (it != bookmarks_.end()) {
        it->setLastUsed(QDateTime::currentDateTime());
        dirty_ = true;
        save();
        Q_EMIT bookmarkUpdated(*it);
    }
}

Result<void> BookmarkManager::importFromJson(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return Error(QStringLiteral("Failed to open file: %1").arg(file.errorString()));
    }

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();

    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return Error(QStringLiteral("Failed to parse JSON: %1")
                     .arg(parseError.error != QJsonParseError::NoError
                              ? parseError.errorString()
                              : QStringLiteral("Root JSON value is not an object")));
    }

    QJsonObject root = doc.object();

    // Import folders first and build an oldId -> newId map so hierarchy & bookmark links survive
    QHash<QString, QString> folderIdMap;
    std::vector<BookmarkFolder> importedFolders;
    const QJsonArray foldersArray = root[QStringLiteral("folders")].toArray();
    for (const QJsonValue& value : foldersArray) {
        if (!value.isObject()) continue;
        BookmarkFolder folder = folderFromJson(value.toObject());
        const QString oldId = value.toObject()[QStringLiteral("id")].toString();
        const QUuid newId = QUuid::createUuid();
        folder.setId(newId);
        if (!oldId.isEmpty()) {
            folderIdMap.insert(oldId, newId.toString());
        }
        importedFolders.push_back(std::move(folder));
    }
    for (auto& folder : importedFolders) {
        if (!folder.parentId().isEmpty()) {
            folder.setParentId(folderIdMap.value(folder.parentId()));
        }
        folders_.push_back(folder);
        Q_EMIT folderAdded(folder);
    }

    const QJsonArray bookmarksArray = root[QStringLiteral("bookmarks")].toArray();
    for (const QJsonValue& value : bookmarksArray) {
        if (!value.isObject()) continue;
        Bookmark bookmark = bookmarkFromJson(value.toObject());
        bookmark.setId(QUuid::createUuid());
        if (!bookmark.folderId().isEmpty()) {
            bookmark.setFolderId(folderIdMap.value(bookmark.folderId()));
        }
        prepareSecretsForStorage(bookmark, false);
        bookmarks_.push_back(bookmark);
        Q_EMIT bookmarkAdded(bookmark);
    }

    dirty_ = true;
    Q_EMIT dataChanged();
    return save();
}

Result<void> BookmarkManager::exportToJson(const QString& filePath) {
    QJsonObject root;

    QJsonArray bookmarksArray;
    for (const Bookmark& bookmark : bookmarks_) {
        bookmarksArray.append(bookmarkToJson(bookmark));
    }
    root[QStringLiteral("bookmarks")] = bookmarksArray;

    QJsonArray foldersArray;
    for (const BookmarkFolder& folder : folders_) {
        foldersArray.append(folderToJson(folder));
    }
    root[QStringLiteral("folders")] = foldersArray;
    root[QStringLiteral("version")] = 1;

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return Error(QStringLiteral("Failed to open file: %1").arg(file.errorString()));
    }

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        return Error(QStringLiteral("Failed to write file: %1").arg(file.errorString()));
    }

    if (!file.commit()) {
        return Error(QStringLiteral("Failed to save file: %1").arg(file.errorString()));
    }

    return Ok();
}

Result<void> BookmarkManager::importFromFileZilla(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return Error(QStringLiteral("Failed to open file: %1").arg(file.errorString()));
    }

    QXmlStreamReader xml(&file);
    std::vector<Bookmark> imported;

    while (!xml.atEnd() && !xml.hasError()) {
        QXmlStreamReader::TokenType token = xml.readNext();

        if (token == QXmlStreamReader::StartElement && xml.name() == QStringLiteral("Server")) {
            Bookmark bookmark;
            int parsedPort = 0;

            while (!xml.atEnd() && !xml.hasError() &&
                   !(xml.tokenType() == QXmlStreamReader::EndElement &&
                     xml.name() == QStringLiteral("Server"))) {
                xml.readNext();

                if (xml.tokenType() == QXmlStreamReader::StartElement) {
                    const QString elementName = xml.name().toString();
                    const QString passEncoding = xml.attributes().value(QStringLiteral("encoding")).toString();
                    const QString text = xml.readElementText(QXmlStreamReader::SkipChildElements);

                    if (elementName == QLatin1String("Host")) {
                        bookmark.setHost(text.trimmed());
                    } else if (elementName == QLatin1String("Port")) {
                        bool ok = false;
                        int p = text.toInt(&ok);
                        if (ok && p >= 1 && p <= 65535) {
                            parsedPort = p;
                        }
                    } else if (elementName == QLatin1String("Protocol")) {
                        int proto = text.toInt();
                        switch (proto) {
                            case 0: bookmark.setProtocol(Protocol::FTP); break;
                            case 1: bookmark.setProtocol(Protocol::SFTP); break;
                            case 3: // Implicit FTPS
                            case 4: // Explicit FTPS
                            case 6: // FTP over TLS
                                bookmark.setProtocol(Protocol::FTPS);
                                break;
                            case 5: bookmark.setProtocol(Protocol::S3); break;
                            case 7: bookmark.setProtocol(Protocol::WebDAV); break;
                            case 8: bookmark.setProtocol(Protocol::WebDAVS); break;
                            default: bookmark.setProtocol(Protocol::FTP); break;
                        }
                    } else if (elementName == QLatin1String("Logontype")) {
                        int lt = text.toInt();
                        if (lt == 5) {
                            bookmark.setAuthMethod(AuthMethod::PublicKey);
                        } else if (lt == 2 || lt == 3) {
                            bookmark.setSavePassword(false);
                        }
                    } else if (elementName == QLatin1String("Keyfile")) {
                        if (!text.isEmpty()) {
                            bookmark.setKeyPath(text);
                            bookmark.setAuthMethod(AuthMethod::PublicKey);
                        }
                    } else if (elementName == QLatin1String("User")) {
                        bookmark.setUsername(text);
                    } else if (elementName == QLatin1String("Pass")) {
                        if (!text.isEmpty()) {
                            QString decoded = (passEncoding == QLatin1String("base64"))
                                ? QString::fromUtf8(QByteArray::fromBase64(text.toUtf8()))
                                : text;
                            bookmark.setPassword(decoded);
                            bookmark.setSavePassword(true);
                        }
                    } else if (elementName == QLatin1String("Name")) {
                        bookmark.setName(text.trimmed());
                    } else if (elementName == QLatin1String("RemoteDir")) {
                        bookmark.setRemotePath(decodeFileZillaRemoteDir(text));
                    } else if (elementName == QLatin1String("LocalDir")) {
                        bookmark.setLocalPath(text);
                    }
                }
            }

            if (!bookmark.host().isEmpty()) {
                bookmark.setPort(parsedPort > 0 ? parsedPort : defaultPort(bookmark.protocol()));
                if (bookmark.name().isEmpty()) {
                    bookmark.setName(bookmark.host());
                }
                imported.push_back(std::move(bookmark));
            }
        }
    }

    file.close();

    if (xml.hasError()) {
        return Error(QStringLiteral("XML parse error: %1").arg(xml.errorString()));
    }

    if (!imported.empty()) {
        for (auto& bm : imported) {
            syncSecretsToKeyring(bm);
            bookmarks_.push_back(bm);
            Q_EMIT bookmarkAdded(bm);
        }
        dirty_ = true;
        Q_EMIT dataChanged();
        return save();
    }

    return Ok();
}

QJsonObject BookmarkManager::bookmarkToJson(const Bookmark& bookmark) const {
    // Never serialize plaintext password or S3 secret key to disk; secrets live in CredentialManager.
    QJsonObject obj;
    obj[QStringLiteral("id")] = bookmark.id().toString();
    obj[QStringLiteral("name")] = bookmark.name();

    if (bookmark.isLocalFolder()) {
        // Local folders carry no server, credential, or S3 fields.
        obj[QStringLiteral("kind")] = QStringLiteral("local");
        obj[QStringLiteral("localPath")] = bookmark.localPath();
        obj[QStringLiteral("folderId")] = bookmark.folderId();
        obj[QStringLiteral("sortOrder")] = bookmark.sortOrder();
        if (bookmark.lastUsed().isValid()) {
            obj[QStringLiteral("lastUsed")] = bookmark.lastUsed().toString(Qt::ISODate);
        }
        if (bookmark.createdAt().isValid()) {
            obj[QStringLiteral("createdAt")] = bookmark.createdAt().toString(Qt::ISODate);
        }
        return obj;
    }

    obj[QStringLiteral("protocol")] = protocolToString(bookmark.protocol());
    obj[QStringLiteral("host")] = bookmark.host();
    obj[QStringLiteral("port")] = bookmark.port();
    obj[QStringLiteral("username")] = bookmark.username();
    obj[QStringLiteral("remotePath")] = bookmark.remotePath();
    obj[QStringLiteral("localPath")] = bookmark.localPath();
    obj[QStringLiteral("authMethod")] = static_cast<int>(bookmark.authMethod());
    obj[QStringLiteral("keyPath")] = bookmark.keyPath();
    obj[QStringLiteral("folderId")] = bookmark.folderId();
    obj[QStringLiteral("sortOrder")] = bookmark.sortOrder();
    obj[QStringLiteral("savePassword")] = bookmark.savePassword();
    obj[QStringLiteral("s3Bucket")] = bookmark.s3Bucket();
    obj[QStringLiteral("s3Region")] = bookmark.s3Region();
    obj[QStringLiteral("s3AccessKey")] = bookmark.s3AccessKey();

    if (bookmark.lastUsed().isValid()) {
        obj[QStringLiteral("lastUsed")] = bookmark.lastUsed().toString(Qt::ISODate);
    }
    if (bookmark.createdAt().isValid()) {
        obj[QStringLiteral("createdAt")] = bookmark.createdAt().toString(Qt::ISODate);
    }

    return obj;
}

Bookmark BookmarkManager::bookmarkFromJson(const QJsonObject& json, bool* hadLegacySecrets) const {
    if (hadLegacySecrets) {
        *hadLegacySecrets = false;
    }

    Bookmark bookmark;
    QUuid parsedId = QUuid::fromString(json[QStringLiteral("id")].toString());
    if (!parsedId.isNull()) {
        bookmark.setId(parsedId);
    }
    bookmark.setName(json[QStringLiteral("name")].toString());

    if (json[QStringLiteral("kind")].toString().compare(QLatin1String("local"), Qt::CaseInsensitive) == 0) {
        // Local-folder bookmark: ignore any server or credential fields entirely.
        bookmark.setKind(Bookmark::Kind::LocalFolder);
        bookmark.setLocalPath(Bookmark::normalizeLocalPath(json[QStringLiteral("localPath")].toString()));
        bookmark.setFolderId(json[QStringLiteral("folderId")].toString());
        bookmark.setSortOrder(json[QStringLiteral("sortOrder")].toInt());
        if (json.contains(QStringLiteral("lastUsed"))) {
            bookmark.setLastUsed(QDateTime::fromString(
                json[QStringLiteral("lastUsed")].toString(), Qt::ISODate));
        }
        if (json.contains(QStringLiteral("createdAt"))) {
            bookmark.setCreatedAt(QDateTime::fromString(
                json[QStringLiteral("createdAt")].toString(), Qt::ISODate));
        }
        return bookmark;
    }

    const Protocol proto = protocolFromString(json[QStringLiteral("protocol")].toString());
    bookmark.setProtocol(proto);
    bookmark.setHost(json[QStringLiteral("host")].toString());

    const int rawPort = json[QStringLiteral("port")].toInt(defaultPort(proto));
    bookmark.setPort((rawPort >= 1 && rawPort <= 65535) ? rawPort : defaultPort(proto));

    bookmark.setUsername(json[QStringLiteral("username")].toString());
    bookmark.setRemotePath(json[QStringLiteral("remotePath")].toString());
    bookmark.setLocalPath(json[QStringLiteral("localPath")].toString());

    const int rawAuth = json[QStringLiteral("authMethod")].toInt(0);
    if (rawAuth >= static_cast<int>(AuthMethod::Password) &&
        rawAuth <= static_cast<int>(AuthMethod::Agent)) {
        bookmark.setAuthMethod(static_cast<AuthMethod>(rawAuth));
    }

    bookmark.setKeyPath(json[QStringLiteral("keyPath")].toString());
    bookmark.setFolderId(json[QStringLiteral("folderId")].toString());
    bookmark.setSortOrder(json[QStringLiteral("sortOrder")].toInt());
    bookmark.setSavePassword(json[QStringLiteral("savePassword")].toBool());
    bookmark.setS3Bucket(json[QStringLiteral("s3Bucket")].toString());
    bookmark.setS3Region(json[QStringLiteral("s3Region")].toString());
    bookmark.setS3AccessKey(json[QStringLiteral("s3AccessKey")].toString());

    // Read any legacy plaintext secrets only to migrate and scrub them on load
    const QString legacyPass = json[QStringLiteral("password")].toString();
    const QString legacyS3Secret = json[QStringLiteral("s3SecretKey")].toString();
    if (!legacyPass.isEmpty() || !legacyS3Secret.isEmpty() ||
        json.contains(QStringLiteral("password")) ||
        json.contains(QStringLiteral("s3SecretKey"))) {
        if (hadLegacySecrets) {
            *hadLegacySecrets = true;
        }
        if (!legacyPass.isEmpty()) {
            bookmark.setPassword(legacyPass);
        }
        if (!legacyS3Secret.isEmpty()) {
            bookmark.setS3SecretKey(legacyS3Secret);
        }
    }

    if (json.contains(QStringLiteral("lastUsed"))) {
        bookmark.setLastUsed(QDateTime::fromString(
            json[QStringLiteral("lastUsed")].toString(), Qt::ISODate));
    }
    if (json.contains(QStringLiteral("createdAt"))) {
        bookmark.setCreatedAt(QDateTime::fromString(
            json[QStringLiteral("createdAt")].toString(), Qt::ISODate));
    }

    return bookmark;
}

QJsonObject BookmarkManager::folderToJson(const BookmarkFolder& folder) const {
    QJsonObject obj;
    obj[QStringLiteral("id")] = folder.id().toString();
    obj[QStringLiteral("name")] = folder.name();
    obj[QStringLiteral("parentId")] = folder.parentId();
    obj[QStringLiteral("sortOrder")] = folder.sortOrder();
    obj[QStringLiteral("expanded")] = folder.isExpanded();
    return obj;
}

BookmarkFolder BookmarkManager::folderFromJson(const QJsonObject& json) const {
    BookmarkFolder folder;
    QUuid parsedId = QUuid::fromString(json[QStringLiteral("id")].toString());
    if (!parsedId.isNull()) {
        folder.setId(parsedId);
    }
    folder.setName(json[QStringLiteral("name")].toString());
    folder.setParentId(json[QStringLiteral("parentId")].toString());
    folder.setSortOrder(json[QStringLiteral("sortOrder")].toInt());
    folder.setExpanded(json[QStringLiteral("expanded")].toBool(true));
    return folder;
}

} // namespace cove
