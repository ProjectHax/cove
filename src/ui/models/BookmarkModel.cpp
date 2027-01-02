#include "BookmarkModel.hpp"
#include <QDataStream>
#include <QHash>
#include <QIcon>
#include <QIODevice>
#include <QMimeData>
#include <QSet>
#include <algorithm>

namespace cove {

BookmarkModel::BookmarkModel(QObject* parent)
    : QAbstractItemModel(parent)
    , root_(std::make_unique<TreeItem>())
{
}

BookmarkModel::~BookmarkModel() = default;

void BookmarkModel::setBookmarks(const std::vector<Bookmark>& bookmarks) {
    beginResetModel();
    bookmarks_ = bookmarks;
    rebuildTree();
    endResetModel();
}

void BookmarkModel::setFolders(const std::vector<BookmarkFolder>& folders) {
    beginResetModel();
    folders_ = folders;
    rebuildTree();
    endResetModel();
}

void BookmarkModel::setBookmarksAndFolders(const std::vector<Bookmark>& bookmarks,
                                            const std::vector<BookmarkFolder>& folders) {
    beginResetModel();
    bookmarks_ = bookmarks;
    folders_ = folders;
    rebuildTree();
    endResetModel();
}

void BookmarkModel::addBookmark(const Bookmark& bookmark) {
    beginResetModel();
    bookmarks_.push_back(bookmark);
    rebuildTree();
    endResetModel();
}

void BookmarkModel::updateBookmark(const Bookmark& bookmark) {
    auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(),
        [&bookmark](const Bookmark& b) { return b.id() == bookmark.id(); });
    if (it != bookmarks_.end()) {
        beginResetModel();
        *it = bookmark;
        rebuildTree();
        endResetModel();
    }
}

void BookmarkModel::removeBookmark(const BookmarkId& id) {
    auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(),
        [&id](const Bookmark& b) { return b.id() == id; });
    if (it != bookmarks_.end()) {
        beginResetModel();
        bookmarks_.erase(it);
        rebuildTree();
        endResetModel();
    }
}

void BookmarkModel::addFolder(const BookmarkFolder& folder) {
    beginResetModel();
    folders_.push_back(folder);
    rebuildTree();
    endResetModel();
}

void BookmarkModel::updateFolder(const BookmarkFolder& folder) {
    auto it = std::find_if(folders_.begin(), folders_.end(),
        [&folder](const BookmarkFolder& f) { return f.id() == folder.id(); });
    if (it != folders_.end()) {
        beginResetModel();
        *it = folder;
        rebuildTree();
        endResetModel();
    }
}

void BookmarkModel::removeFolder(const QUuid& id) {
    auto it = std::find_if(folders_.begin(), folders_.end(),
        [&id](const BookmarkFolder& f) { return f.id() == id; });
    if (it != folders_.end()) {
        beginResetModel();
        folders_.erase(it);
        rebuildTree();
        endResetModel();
    }
}

void BookmarkModel::rebuildTree() {
    root_->children.clear();

    std::sort(folders_.begin(), folders_.end(),
        [](const BookmarkFolder& a, const BookmarkFolder& b) {
            return a.sortOrder() < b.sortOrder();
        });

    // Build all folder TreeItems first so arbitrary nesting depth works regardless of order
    std::vector<std::unique_ptr<TreeItem>> folderNodes;
    folderNodes.reserve(folders_.size());
    QHash<QString, TreeItem*> folderById;
    QHash<QString, int> folderIndexById;

    for (size_t i = 0; i < folders_.size(); ++i) {
        auto node = std::make_unique<TreeItem>();
        node->type = TreeItem::Folder;
        node->index = static_cast<int>(i);
        const QString idStr = folders_[i].id().toString();
        folderById.insert(idStr, node.get());
        folderIndexById.insert(idStr, static_cast<int>(i));
        folderNodes.push_back(std::move(node));
    }

    // Attach each folder to its parent folder (falling back to root if missing or cyclic)
    for (size_t i = 0; i < folders_.size(); ++i) {
        TreeItem* parent = root_.get();
        const QString idStr = folders_[i].id().toString();
        const QString parentId = folders_[i].parentId();

        if (!parentId.isEmpty() && parentId != idStr && folderById.contains(parentId)) {
            // Walk ancestor chain to guard against cycles
            bool cyclic = false;
            QSet<QString> visited{idStr};
            QString cur = parentId;
            while (!cur.isEmpty()) {
                if (visited.contains(cur)) {
                    cyclic = true;
                    break;
                }
                visited.insert(cur);
                auto idxIt = folderIndexById.constFind(cur);
                if (idxIt == folderIndexById.constEnd()) {
                    break;
                }
                cur = folders_[static_cast<size_t>(*idxIt)].parentId();
            }
            if (!cyclic) {
                parent = folderById.value(parentId, root_.get());
            }
        }

        folderNodes[i]->parent = parent;
        parent->children.push_back(std::move(folderNodes[i]));
    }

    std::sort(bookmarks_.begin(), bookmarks_.end(),
        [](const Bookmark& a, const Bookmark& b) {
            return a.sortOrder() < b.sortOrder();
        });

    for (size_t i = 0; i < bookmarks_.size(); ++i) {
        const Bookmark& bookmark = bookmarks_[i];
        TreeItem* parent = root_.get();

        if (!bookmark.folderId().isEmpty()) {
            parent = folderById.value(bookmark.folderId(), root_.get());
        }

        auto item = std::make_unique<TreeItem>();
        item->type = TreeItem::BookmarkItem;
        item->index = static_cast<int>(i);
        item->parent = parent;
        parent->children.push_back(std::move(item));
    }
}

bool BookmarkModel::isFolderDescendantOf(const QString& candidateId,
                                         const QString& ancestorId) const {
    if (candidateId.isEmpty() || ancestorId.isEmpty()) {
        return false;
    }
    if (candidateId == ancestorId) {
        return true;
    }

    QSet<QString> visited;
    QString cur = candidateId;
    while (!cur.isEmpty() && !visited.contains(cur)) {
        visited.insert(cur);
        auto it = std::find_if(folders_.begin(), folders_.end(),
            [&cur](const BookmarkFolder& f) { return f.id().toString() == cur; });
        if (it == folders_.end()) {
            return false;
        }
        if (it->parentId() == ancestorId) {
            return true;
        }
        cur = it->parentId();
    }
    return false;
}

std::optional<Bookmark> BookmarkModel::bookmarkAt(const QModelIndex& index) const {
    TreeItem* item = itemFromIndex(index);
    if (item && item->type == TreeItem::BookmarkItem &&
        item->index >= 0 && static_cast<size_t>(item->index) < bookmarks_.size()) {
        return bookmarks_[static_cast<size_t>(item->index)];
    }
    return std::nullopt;
}

std::optional<BookmarkFolder> BookmarkModel::folderAt(const QModelIndex& index) const {
    TreeItem* item = itemFromIndex(index);
    if (item && item->type == TreeItem::Folder &&
        item->index >= 0 && static_cast<size_t>(item->index) < folders_.size()) {
        return folders_[static_cast<size_t>(item->index)];
    }
    return std::nullopt;
}

BookmarkModel::TreeItem* BookmarkModel::itemFromIndex(const QModelIndex& index) const {
    if (!index.isValid()) {
        return root_.get();
    }
    return static_cast<TreeItem*>(index.internalPointer());
}

QModelIndex BookmarkModel::indexFromItem(TreeItem* item) const {
    if (!item || item == root_.get()) {
        return {};
    }

    TreeItem* parent = item->parent;
    if (!parent) return {};

    for (size_t i = 0; i < parent->children.size(); ++i) {
        if (parent->children[i].get() == item) {
            return createIndex(static_cast<int>(i), 0, item);
        }
    }

    return {};
}

QModelIndex BookmarkModel::index(int row, int column, const QModelIndex& parent) const {
    if (column != 0) return {};
    if (parent.isValid() && parent.column() != 0) return {};

    TreeItem* parentItem = itemFromIndex(parent);
    if (!parentItem || row < 0 || row >= static_cast<int>(parentItem->children.size())) {
        return {};
    }

    return createIndex(row, column, parentItem->children[static_cast<size_t>(row)].get());
}

QModelIndex BookmarkModel::parent(const QModelIndex& child) const {
    TreeItem* item = itemFromIndex(child);
    if (!item || !item->parent || item->parent == root_.get()) {
        return {};
    }
    return indexFromItem(item->parent);
}

int BookmarkModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid() && parent.column() > 0) {
        return 0;
    }
    TreeItem* item = itemFromIndex(parent);
    return item ? static_cast<int>(item->children.size()) : 0;
}

int BookmarkModel::columnCount(const QModelIndex&) const {
    return 1;
}

QVariant BookmarkModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid()) return {};

    TreeItem* item = itemFromIndex(index);
    if (!item || item->index < 0) return {};

    if (item->type == TreeItem::Folder) {
        if (static_cast<size_t>(item->index) >= folders_.size()) return {};
        const BookmarkFolder& folder = folders_[static_cast<size_t>(item->index)];

        if (role == Qt::DisplayRole || role == Qt::EditRole) {
            return folder.name();
        } else if (role == Qt::DecorationRole) {
            return QIcon(QStringLiteral(":/icons/folder.svg"));
        } else if (role == FolderIdRole) {
            return folder.id();
        } else if (role == FolderRole) {
            return QVariant::fromValue(folder);
        } else if (role == IsFolderRole) {
            return true;
        }
    } else if (item->type == TreeItem::BookmarkItem) {
        if (static_cast<size_t>(item->index) >= bookmarks_.size()) return {};
        const Bookmark& bookmark = bookmarks_[static_cast<size_t>(item->index)];

        if (role == Qt::DisplayRole) {
            return bookmark.displayName();
        } else if (role == Qt::EditRole) {
            return bookmark.name();
        } else if (role == Qt::DecorationRole) {
            return QIcon(bookmark.isLocalFolder() ? QStringLiteral(":/icons/folder-outline.svg")
                                                  : QStringLiteral(":/icons/server.svg"));
        } else if (role == BookmarkIdRole) {
            return bookmark.id();
        } else if (role == BookmarkRole) {
            return QVariant::fromValue(bookmark);
        } else if (role == IsFolderRole) {
            return false;
        }
    }

    return {};
}

bool BookmarkModel::setData(const QModelIndex& index, const QVariant& value, int role) {
    if (!index.isValid() || role != Qt::EditRole) {
        return false;
    }

    TreeItem* item = itemFromIndex(index);
    if (!item || item->index < 0) {
        return false;
    }

    QString newName = value.toString().trimmed();
    if (newName.isEmpty()) {
        return false;
    }

    if (item->type == TreeItem::Folder && static_cast<size_t>(item->index) < folders_.size()) {
        BookmarkFolder& folder = folders_[static_cast<size_t>(item->index)];
        if (folder.name() == newName) {
            return false;
        }
        folder.setName(newName);
        Q_EMIT dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});
        Q_EMIT folderRenamed(folder.id(), newName);
        return true;
    } else if (item->type == TreeItem::BookmarkItem && static_cast<size_t>(item->index) < bookmarks_.size()) {
        Bookmark& bookmark = bookmarks_[static_cast<size_t>(item->index)];
        if (bookmark.name() == newName) {
            return false;
        }
        bookmark.setName(newName);
        Q_EMIT dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});
        Q_EMIT bookmarkRenamed(bookmark.id(), newName);
        return true;
    }

    return false;
}

Qt::ItemFlags BookmarkModel::flags(const QModelIndex& index) const {
    Qt::ItemFlags flags = QAbstractItemModel::flags(index);

    if (index.isValid()) {
        flags |= Qt::ItemIsDragEnabled | Qt::ItemIsEditable;
        TreeItem* item = itemFromIndex(index);
        if (item && item->type == TreeItem::Folder) {
            flags |= Qt::ItemIsDropEnabled;
        }
    } else {
        flags |= Qt::ItemIsDropEnabled;
    }

    return flags;
}

Qt::DropActions BookmarkModel::supportedDropActions() const {
    return Qt::MoveAction;
}

QStringList BookmarkModel::mimeTypes() const {
    return {QStringLiteral("application/x-cove-bookmark")};
}

QMimeData* BookmarkModel::mimeData(const QModelIndexList& indexes) const {
    if (indexes.isEmpty()) return nullptr;

    QByteArray encoded;
    QDataStream stream(&encoded, QIODevice::WriteOnly);
    bool wroteAny = false;

    for (const QModelIndex& index : indexes) {
        if (!index.isValid() || index.column() != 0) continue;
        TreeItem* item = itemFromIndex(index);
        if (!item || item->index < 0 || item->type == TreeItem::Root) continue;

        if (item->type == TreeItem::Folder && static_cast<size_t>(item->index) < folders_.size()) {
            stream << true << folders_[static_cast<size_t>(item->index)].id();
            wroteAny = true;
        } else if (item->type == TreeItem::BookmarkItem && static_cast<size_t>(item->index) < bookmarks_.size()) {
            stream << false << bookmarks_[static_cast<size_t>(item->index)].id();
            wroteAny = true;
        }
    }

    if (!wroteAny) return nullptr;

    auto* mime = new QMimeData();
    mime->setData(QStringLiteral("application/x-cove-bookmark"), encoded);
    return mime;
}

bool BookmarkModel::dropMimeData(const QMimeData* data, Qt::DropAction action,
                                  int row, int column, const QModelIndex& parent) {
    Q_UNUSED(row)
    Q_UNUSED(column)

    if (action == Qt::IgnoreAction) return true;
    if (!data || !data->hasFormat(QStringLiteral("application/x-cove-bookmark"))) return false;

    QString targetFolderId;
    if (parent.isValid()) {
        TreeItem* parentItem = itemFromIndex(parent);
        if (parentItem && parentItem->type == TreeItem::Folder &&
            parentItem->index >= 0 && static_cast<size_t>(parentItem->index) < folders_.size()) {
            targetFolderId = folders_[static_cast<size_t>(parentItem->index)].id().toString();
        } else {
            return false;
        }
    }

    QByteArray encoded = data->data(QStringLiteral("application/x-cove-bookmark"));
    QDataStream stream(&encoded, QIODevice::ReadOnly);

    std::vector<BookmarkId> movedBookmarks;
    std::vector<QUuid> movedFolders;

    while (!stream.atEnd()) {
        bool isFolder = false;
        QUuid id;
        stream >> isFolder >> id;
        if (stream.status() != QDataStream::Ok || id.isNull()) {
            return false;
        }

        if (isFolder) {
            const QString idStr = id.toString();
            // Reject dropping a folder onto itself or one of its descendants
            if (!targetFolderId.isEmpty() && isFolderDescendantOf(targetFolderId, idStr)) {
                continue;
            }
            movedFolders.push_back(id);
        } else {
            movedBookmarks.push_back(id);
        }
    }

    if (movedBookmarks.empty() && movedFolders.empty()) {
        return false;
    }

    bool changed = false;
    beginResetModel();

    for (const QUuid& fid : movedFolders) {
        auto it = std::find_if(folders_.begin(), folders_.end(),
            [&fid](const BookmarkFolder& f) { return f.id() == fid; });
        if (it != folders_.end() && it->parentId() != targetFolderId) {
            it->setParentId(targetFolderId);
            changed = true;
        }
    }

    for (const BookmarkId& bid : movedBookmarks) {
        auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(),
            [&bid](const Bookmark& b) { return b.id() == bid; });
        if (it != bookmarks_.end() && it->folderId() != targetFolderId) {
            it->setFolderId(targetFolderId);
            changed = true;
        }
    }

    rebuildTree();
    endResetModel();

    if (changed) {
        for (const QUuid& fid : movedFolders) {
            Q_EMIT folderMoved(fid, targetFolderId);
        }
        for (const BookmarkId& bid : movedBookmarks) {
            Q_EMIT bookmarkMoved(bid, targetFolderId);
        }
    }

    return changed;
}

} // namespace cove
