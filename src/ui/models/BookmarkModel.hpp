#pragma once

#include "core/models/Bookmark.hpp"
#include <QAbstractItemModel>
#include <memory>
#include <optional>
#include <vector>

namespace cove {

class BookmarkModel : public QAbstractItemModel {
    Q_OBJECT

public:
    enum Roles {
        BookmarkIdRole = Qt::UserRole + 1,
        BookmarkRole,
        FolderIdRole,
        FolderRole,
        IsFolderRole
    };

    explicit BookmarkModel(QObject* parent = nullptr);
    ~BookmarkModel() override;

    void setBookmarks(const std::vector<Bookmark>& bookmarks);
    void setFolders(const std::vector<BookmarkFolder>& folders);
    void setBookmarksAndFolders(const std::vector<Bookmark>& bookmarks,
                                const std::vector<BookmarkFolder>& folders);

    void addBookmark(const Bookmark& bookmark);
    void updateBookmark(const Bookmark& bookmark);
    void removeBookmark(const BookmarkId& id);

    void addFolder(const BookmarkFolder& folder);
    void updateFolder(const BookmarkFolder& folder);
    void removeFolder(const QUuid& id);

    [[nodiscard]] std::optional<Bookmark> bookmarkAt(const QModelIndex& index) const;
    [[nodiscard]] std::optional<BookmarkFolder> folderAt(const QModelIndex& index) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    Qt::DropActions supportedDropActions() const override;
    QStringList mimeTypes() const override;
    QMimeData* mimeData(const QModelIndexList& indexes) const override;
    bool dropMimeData(const QMimeData* data, Qt::DropAction action,
                      int row, int column, const QModelIndex& parent) override;

Q_SIGNALS:
    void bookmarkRenamed(const BookmarkId& id, const QString& newName);
    void folderRenamed(const QUuid& id, const QString& newName);
    void bookmarkMoved(const BookmarkId& id, const QString& targetFolderId);
    void folderMoved(const QUuid& id, const QString& targetParentId);

private:
    struct TreeItem {
        enum Type { Root, Folder, BookmarkItem };
        Type type = Root;
        int index = -1;
        TreeItem* parent = nullptr;
        std::vector<std::unique_ptr<TreeItem>> children;
    };

    void rebuildTree();
    bool isFolderDescendantOf(const QString& candidateId, const QString& ancestorId) const;
    TreeItem* itemFromIndex(const QModelIndex& index) const;
    QModelIndex indexFromItem(TreeItem* item) const;

    std::vector<Bookmark> bookmarks_;
    std::vector<BookmarkFolder> folders_;
    std::unique_ptr<TreeItem> root_;
};

} // namespace cove
