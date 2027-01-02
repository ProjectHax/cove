#pragma once

#include "core/Result.hpp"
#include "core/models/Bookmark.hpp"
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <optional>
#include <vector>

namespace cove {

class BookmarkManager : public QObject {
    Q_OBJECT

public:
    static BookmarkManager& instance();

    BookmarkManager(const BookmarkManager&) = delete;
    BookmarkManager& operator=(const BookmarkManager&) = delete;

    Result<void> load();
    Result<void> save();

    [[nodiscard]] const std::vector<Bookmark>& bookmarks() const { return bookmarks_; }
    [[nodiscard]] const std::vector<BookmarkFolder>& folders() const { return folders_; }

    [[nodiscard]] std::optional<Bookmark> findById(const BookmarkId& id) const;
    [[nodiscard]] std::optional<Bookmark> findByName(const QString& name) const;
    [[nodiscard]] std::vector<Bookmark> findByFolder(const QString& folderId) const;
    [[nodiscard]] std::vector<Bookmark> findByProtocol(Protocol protocol) const;
    // Finds the local-folder bookmark pointing at the given folder, if any.
    [[nodiscard]] std::optional<Bookmark> findLocalFolder(const QString& path) const;

    Result<void> addBookmark(const Bookmark& bookmark);
    Result<void> updateBookmark(const Bookmark& bookmark);
    Result<void> removeBookmark(const BookmarkId& id);

    Result<void> addFolder(const BookmarkFolder& folder);
    Result<void> updateFolder(const BookmarkFolder& folder);
    Result<void> removeFolder(const QUuid& id);

    [[nodiscard]] std::optional<BookmarkFolder> findFolderById(const QUuid& id) const;

    void updateLastUsed(const BookmarkId& id);

    Result<void> importFromJson(const QString& filePath);
    Result<void> exportToJson(const QString& filePath);

    Result<void> importFromFileZilla(const QString& filePath);

    // Exposed for unit testing FileZilla path decoding
    static QString decodeFileZillaRemoteDir(const QString& raw);

Q_SIGNALS:
    void bookmarkAdded(const Bookmark& bookmark);
    void bookmarkUpdated(const Bookmark& bookmark);
    void bookmarkRemoved(const BookmarkId& id);
    void folderAdded(const BookmarkFolder& folder);
    void folderUpdated(const BookmarkFolder& folder);
    void folderRemoved(const QUuid& id);
    void dataChanged();

private:
    BookmarkManager(QObject* parent = nullptr);
    ~BookmarkManager() override;

    void syncSecretsToKeyring(Bookmark& bookmark);
    void prepareSecretsForStorage(Bookmark& bookmark, bool mayHaveStoredSecrets);
    void deleteSecretsFromKeyring(const BookmarkId& id);

    QJsonObject bookmarkToJson(const Bookmark& bookmark) const;
    Bookmark bookmarkFromJson(const QJsonObject& json, bool* hadLegacySecrets = nullptr) const;
    QJsonObject folderToJson(const BookmarkFolder& folder) const;
    BookmarkFolder folderFromJson(const QJsonObject& json) const;

    std::vector<Bookmark> bookmarks_;
    std::vector<BookmarkFolder> folders_;
    QString filePath_;
    bool loadedSuccessfully_ = false;
    bool dirty_ = false;
};

} // namespace cove
