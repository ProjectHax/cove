#pragma once

#include "core/Types.hpp"
#include "core/models/Bookmark.hpp"
#include "core/models/Connection.hpp"

#include <QList>
#include <QMap>
#include <QString>

namespace cove {

struct SavedTab {
    BookmarkId bookmarkId;
    QString remotePath;
};

// Persists last-visited local/remote directories and open bookmark tabs across
// sessions in Config::sessionFile() (session.json). Never stores credentials.
class SessionStore {
public:
    static SessionStore& instance();

    SessionStore() = default;

    void load();
    bool save() const;

    bool loadFromFile(const QString& filePath);
    bool saveToFile(const QString& filePath) const;

    [[nodiscard]] const QString& localPath() const { return localPath_; }
    void setLocalPath(const QString& path);

    [[nodiscard]] QString lastRemotePath(const BookmarkId& bookmarkId,
                                         const QString& endpointKey) const;
    void rememberRemotePath(const BookmarkId& bookmarkId,
                            const QString& endpointKey,
                            const QString& remotePath);
    void clearBookmarkRemotePath(const Bookmark& bookmark);

    [[nodiscard]] const QList<SavedTab>& openTabs() const { return openTabs_; }
    [[nodiscard]] int activeTabIndex() const { return activeTabIndex_; }
    void setOpenTabs(const QList<SavedTab>& tabs, int activeTabIndex);

    [[nodiscard]] static QString bookmarkKey(const BookmarkId& bookmarkId);
    [[nodiscard]] static QString endpointKey(Protocol protocol,
                                             const QString& host,
                                             int port,
                                             const QString& username,
                                             const QString& s3Bucket);
    [[nodiscard]] static QString endpointKey(const Connection& conn);
    [[nodiscard]] static QString endpointKey(const ConnectionParams& params);
    [[nodiscard]] static QString endpointKey(const Bookmark& bm);

private:
    QString localPath_;
    QMap<QString, QString> remotePaths_;
    QList<SavedTab> openTabs_;
    int activeTabIndex_ = -1;
};

} // namespace cove
