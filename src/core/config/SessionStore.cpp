#include "core/config/SessionStore.hpp"

#include "core/config/Config.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <nlohmann/json.hpp>

#include <algorithm>

namespace cove {

namespace {
constexpr int kMaxRememberedRemotePaths = 200;
} // namespace

SessionStore& SessionStore::instance() {
    static SessionStore instance;
    return instance;
}

void SessionStore::load() {
    loadFromFile(Config::instance().sessionFile());
}

bool SessionStore::save() const {
    return saveToFile(Config::instance().sessionFile());
}

bool SessionStore::loadFromFile(const QString& filePath) {
    localPath_.clear();
    remotePaths_.clear();
    openTabs_.clear();
    activeTabIndex_ = -1;

    QFile file(filePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return false;
    }

    const QByteArray raw = file.readAll();
    file.close();
    if (raw.isEmpty()) {
        return false;
    }

    try {
        const auto root = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size());
        if (!root.is_object()) {
            return false;
        }

        if (root.contains("localPath") && root["localPath"].is_string()) {
            localPath_ = QString::fromStdString(root["localPath"].get<std::string>());
        }

        if (root.contains("remotePaths") && root["remotePaths"].is_object()) {
            for (auto it = root["remotePaths"].begin(); it != root["remotePaths"].end(); ++it) {
                if (it.value().is_string()) {
                    const QString key = QString::fromStdString(it.key());
                    const QString val = QString::fromStdString(it.value().get<std::string>());
                    if (!key.isEmpty() && !val.isEmpty()) {
                        remotePaths_.insert(key, val);
                    }
                }
            }
        }

        if (root.contains("openTabs") && root["openTabs"].is_array()) {
            for (const auto& entry : root["openTabs"]) {
                if (!entry.is_object()) {
                    continue;
                }
                if (!entry.contains("bookmarkId") || !entry["bookmarkId"].is_string()) {
                    continue;
                }
                const BookmarkId id = BookmarkId::fromString(
                    QString::fromStdString(entry["bookmarkId"].get<std::string>()));
                if (id.isNull()) {
                    continue;
                }
                SavedTab tab;
                tab.bookmarkId = id;
                if (entry.contains("remotePath") && entry["remotePath"].is_string()) {
                    tab.remotePath = QString::fromStdString(entry["remotePath"].get<std::string>());
                }
                openTabs_.append(tab);
            }
        }

        if (root.contains("activeTab") && root["activeTab"].is_number_integer()) {
            activeTabIndex_ = root["activeTab"].get<int>();
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool SessionStore::saveToFile(const QString& filePath) const {
    const QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());

    nlohmann::json root;
    root["version"] = 1;
    root["localPath"] = localPath_.toStdString();

    nlohmann::json pathsObj = nlohmann::json::object();
    int count = 0;
    for (auto it = remotePaths_.constBegin();
         it != remotePaths_.constEnd() && count < kMaxRememberedRemotePaths;
         ++it, ++count) {
        if (!it.key().isEmpty() && !it.value().isEmpty()) {
            pathsObj[it.key().toStdString()] = it.value().toStdString();
        }
    }
    root["remotePaths"] = std::move(pathsObj);

    nlohmann::json tabsArr = nlohmann::json::array();
    for (const SavedTab& tab : openTabs_) {
        if (tab.bookmarkId.isNull()) {
            continue;
        }
        nlohmann::json entry;
        entry["bookmarkId"] = tab.bookmarkId.toString(QUuid::WithoutBraces).toStdString();
        entry["remotePath"] = tab.remotePath.toStdString();
        tabsArr.push_back(std::move(entry));
    }
    root["openTabs"] = std::move(tabsArr);
    root["activeTab"] = activeTabIndex_;

    const std::string dumped = root.dump(2);

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (file.write(dumped.data(), static_cast<qint64>(dumped.size())) !=
        static_cast<qint64>(dumped.size())) {
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        return false;
    }
    QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

void SessionStore::setLocalPath(const QString& path) {
    const QString trimmed = path.trimmed();
    if (!trimmed.isEmpty()) {
        localPath_ = trimmed;
    }
}

QString SessionStore::lastRemotePath(const BookmarkId& bookmarkId,
                                     const QString& endpointKey) const {
    if (!bookmarkId.isNull()) {
        const auto it = remotePaths_.constFind(bookmarkKey(bookmarkId));
        if (it != remotePaths_.constEnd() && !it.value().isEmpty()) {
            return it.value();
        }
    }
    if (!endpointKey.isEmpty()) {
        const auto it = remotePaths_.constFind(endpointKey);
        if (it != remotePaths_.constEnd() && !it.value().isEmpty()) {
            return it.value();
        }
    }
    return {};
}

void SessionStore::rememberRemotePath(const BookmarkId& bookmarkId,
                                      const QString& endpointKey,
                                      const QString& remotePath) {
    const QString cleaned = remotePath.trimmed();
    if (cleaned.isEmpty()) {
        return;
    }
    if (!bookmarkId.isNull()) {
        remotePaths_.insert(bookmarkKey(bookmarkId), cleaned);
    }
    if (!endpointKey.isEmpty()) {
        remotePaths_.insert(endpointKey, cleaned);
    }
}

void SessionStore::clearBookmarkRemotePath(const Bookmark& bookmark) {
    if (!bookmark.id().isNull()) {
        remotePaths_.remove(bookmarkKey(bookmark.id()));
    }
    const QString ep = endpointKey(bookmark);
    if (!ep.isEmpty()) {
        remotePaths_.remove(ep);
    }
}

void SessionStore::setOpenTabs(const QList<SavedTab>& tabs, int activeTabIndex) {
    openTabs_ = tabs;
    if (openTabs_.isEmpty()) {
        activeTabIndex_ = -1;
    } else {
        activeTabIndex_ = std::clamp(activeTabIndex, 0, static_cast<int>(openTabs_.size()) - 1);
    }
}

QString SessionStore::bookmarkKey(const BookmarkId& bookmarkId) {
    return QStringLiteral("bookmark:") + bookmarkId.toString(QUuid::WithoutBraces);
}

QString SessionStore::endpointKey(Protocol protocol,
                                  const QString& host,
                                  int port,
                                  const QString& username,
                                  const QString& s3Bucket) {
    const QString cleanHost = host.trimmed().toLower();
    const QString cleanBucket = s3Bucket.trimmed();
    if (cleanHost.isEmpty() && cleanBucket.isEmpty()) {
        return {};
    }
    const int effectivePort = port > 0 ? port : defaultPort(protocol);
    QString key = protocolToString(protocol) + QStringLiteral("://");
    if (!username.isEmpty()) {
        key += username + QLatin1Char('@');
    }
    key += cleanHost + QLatin1Char(':') + QString::number(effectivePort);
    if (protocol == Protocol::S3 && !cleanBucket.isEmpty()) {
        key += QLatin1Char('/') + cleanBucket;
    }
    return key;
}

QString SessionStore::endpointKey(const Connection& conn) {
    return endpointKey(conn.protocol(), conn.host(), conn.port(), conn.username(), conn.s3Bucket());
}

QString SessionStore::endpointKey(const ConnectionParams& params) {
    return endpointKey(params.protocol, params.host, params.port, params.username, params.s3Bucket);
}

QString SessionStore::endpointKey(const Bookmark& bm) {
    return endpointKey(bm.protocol(), bm.host(), bm.port(), bm.username(), bm.s3Bucket());
}

} // namespace cove
