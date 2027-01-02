#pragma once

#include "core/models/Bookmark.hpp"
#include "core/models/Connection.hpp"

#include <QModelIndex>
#include <QWidget>
#include <optional>
#include <vector>

class QLineEdit;
class QSortFilterProxyModel;
class QTreeView;

namespace cove {

class BookmarkDelegate;
class BookmarkModel;

class BookmarkSidebar : public QWidget {
    Q_OBJECT

public:
    explicit BookmarkSidebar(QWidget* parent = nullptr);
    ~BookmarkSidebar() override;

    [[nodiscard]] QModelIndex currentIndex() const;
    [[nodiscard]] std::optional<Bookmark> bookmarkAt(const QModelIndex& index) const;

    void setActiveConnections(const std::vector<Connection>& connections);

    // Selects and scrolls to the given bookmark, if it is currently listed.
    void selectBookmark(const BookmarkId& id);

Q_SIGNALS:
    void bookmarkActivated(const QModelIndex& index);
    void bookmarkSelected(const Bookmark& bookmark);

private Q_SLOTS:
    void onItemActivated(const QModelIndex& proxyIndex);
    void onContextMenu(const QPoint& pos);
    void onNewFolder();
    void onNewBookmark();
    void onEdit(const QModelIndex& targetSrc = {});
    void onRename(const QModelIndex& targetProxy = {});
    void onDelete(const QModelIndex& targetSrc = {});
    void onBookmarkRenamed(const BookmarkId& id, const QString& newName);
    void onFolderRenamed(const QUuid& id, const QString& newName);
    void onBookmarkMoved(const BookmarkId& id, const QString& targetFolderId);
    void onFolderMoved(const QUuid& id, const QString& targetParentId);
    void refreshModel();

private:
    void setupUi();
    void setupConnections();

    QLineEdit* filterEdit_ = nullptr;
    QTreeView* treeView_ = nullptr;
    BookmarkModel* model_ = nullptr;
    QSortFilterProxyModel* proxy_ = nullptr;
    BookmarkDelegate* delegate_ = nullptr;
};

} // namespace cove
