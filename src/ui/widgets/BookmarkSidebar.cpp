#include "ui/widgets/BookmarkSidebar.hpp"

#include "core/config/SessionStore.hpp"
#include "core/utils/ThemeManager.hpp"
#include "managers/BookmarkManager.hpp"
#include "ui/chrome/Dialogs.hpp"
#include "ui/delegates/BookmarkDelegate.hpp"
#include "ui/models/BookmarkModel.hpp"
#include "ui/theme/IconProvider.hpp"
#include "ui/widgets/BookmarkDialog.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <functional>

namespace cove {

namespace {

class EmptyStateSidebarTree : public QTreeView {
public:
    using QTreeView::QTreeView;
    std::function<QString()> emptyTextProvider;

protected:
    void paintEvent(QPaintEvent* e) override {
        QTreeView::paintEvent(e);
        if (model() && model()->rowCount() == 0 && emptyTextProvider) {
            const QString msg = emptyTextProvider();
            if (!msg.isEmpty()) {
                QPainter p(viewport());
                p.setPen(ThemeManager::instance().tokens().textFaint);
                p.drawText(viewport()->rect().adjusted(14, 24, -14, -14),
                           Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, msg);
            }
        }
    }
};

class BookmarkFilterProxy : public QSortFilterProxyModel {
public:
    explicit BookmarkFilterProxy(QObject* parent = nullptr)
        : QSortFilterProxyModel(parent)
    {
        setRecursiveFilteringEnabled(true);
        setFilterCaseSensitivity(Qt::CaseInsensitive);
    }

    void setQuery(const QString& q) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
        beginFilterChange();
        query_ = q.trimmed();
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
        query_ = q.trimmed();
        invalidateFilter();
#endif
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override {
        if (query_.isEmpty())
            return true;
        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        if (!idx.isValid())
            return false;
        if (idx.data(BookmarkModel::IsFolderRole).toBool())
            return idx.data(Qt::DisplayRole).toString().contains(query_, Qt::CaseInsensitive);

        const QVariant v = idx.data(BookmarkModel::BookmarkRole);
        if (!v.isValid())
            return false;
        const Bookmark bm = v.value<Bookmark>();
        if (bm.isLocalFolder()) {
            return bm.displayName().contains(query_, Qt::CaseInsensitive) ||
                   bm.localPathForDisplay().contains(query_, Qt::CaseInsensitive) ||
                   bm.localPath().contains(query_, Qt::CaseInsensitive) ||
                   QStringLiteral("local").contains(query_, Qt::CaseInsensitive);
        }
        return bm.name().contains(query_, Qt::CaseInsensitive) ||
               bm.host().contains(query_, Qt::CaseInsensitive) ||
               bm.username().contains(query_, Qt::CaseInsensitive) ||
               protocolToString(bm.protocol()).contains(query_, Qt::CaseInsensitive);
    }

private:
    QString query_;
};

} // namespace

BookmarkSidebar::BookmarkSidebar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("sidebarRail"));
    setAttribute(Qt::WA_StyledBackground, true);
    setMinimumWidth(190);

    setupUi();
    setupConnections();
    refreshModel();
}

BookmarkSidebar::~BookmarkSidebar() = default;

void BookmarkSidebar::setupUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Header
    auto* header = new QWidget(this);
    header->setFixedHeight(38);
    auto* hl = new QHBoxLayout(header);
    hl->setContentsMargins(12, 4, 8, 4);
    hl->setSpacing(4);

    auto* title = new QLabel(tr("BOOKMARKS"), header);
    title->setObjectName(QStringLiteral("sectionTitle"));
    hl->addWidget(title, 1);

    auto* newBmBtn = new QToolButton(header);
    newBmBtn->setObjectName(QStringLiteral("iconBtn"));
    newBmBtn->setIcon(icons::themed(QStringLiteral("plus")));
    newBmBtn->setIconSize(QSize(15, 15));
    newBmBtn->setToolTip(tr("New Bookmark (Ctrl+B)"));
    newBmBtn->setFocusPolicy(Qt::NoFocus);
    newBmBtn->setCursor(Qt::PointingHandCursor);
    connect(newBmBtn, &QToolButton::clicked, this, &BookmarkSidebar::onNewBookmark);

    auto* newFolderBtn = new QToolButton(header);
    newFolderBtn->setObjectName(QStringLiteral("iconBtn"));
    newFolderBtn->setIcon(icons::themed(QStringLiteral("folder-new")));
    newFolderBtn->setIconSize(QSize(15, 15));
    newFolderBtn->setToolTip(tr("New Folder"));
    newFolderBtn->setFocusPolicy(Qt::NoFocus);
    newFolderBtn->setCursor(Qt::PointingHandCursor);
    connect(newFolderBtn, &QToolButton::clicked, this, &BookmarkSidebar::onNewFolder);

    hl->addWidget(newBmBtn);
    hl->addWidget(newFolderBtn);
    layout->addWidget(header);

    // Inline search box
    auto* filterWrap = new QWidget(this);
    auto* fl = new QHBoxLayout(filterWrap);
    fl->setContentsMargins(8, 0, 8, 8);
    filterEdit_ = new QLineEdit(filterWrap);
    filterEdit_->setObjectName(QStringLiteral("filterEdit"));
    filterEdit_->setPlaceholderText(tr("Filter servers…"));
    filterEdit_->setClearButtonEnabled(true);
    fl->addWidget(filterEdit_);
    layout->addWidget(filterWrap);

    // Tree view
    auto* emptyTree = new EmptyStateSidebarTree(this);
    emptyTree->emptyTextProvider = [this]() {
        return filterEdit_->text().trimmed().isEmpty()
            ? tr("No bookmarks yet.\nClick + to add a server.")
            : tr("No matching bookmarks.");
    };
    treeView_ = emptyTree;
    treeView_->setObjectName(QStringLiteral("sidebarTree"));
    treeView_->setHeaderHidden(true);
    treeView_->setIndentation(14);
    treeView_->setContextMenuPolicy(Qt::CustomContextMenu);
    treeView_->setDragEnabled(true);
    treeView_->setAcceptDrops(true);
    treeView_->setDropIndicatorShown(true);
    treeView_->setDragDropMode(QAbstractItemView::InternalMove);
    treeView_->setEditTriggers(QAbstractItemView::EditKeyPressed);
    treeView_->setMouseTracking(true);

    model_ = new BookmarkModel(this);
    auto* filterProxy = new BookmarkFilterProxy(this);
    filterProxy->setSourceModel(model_);
    proxy_ = filterProxy;

    delegate_ = new BookmarkDelegate(this);
    treeView_->setModel(proxy_);
    treeView_->setItemDelegate(delegate_);

    connect(filterEdit_, &QLineEdit::textChanged, this, [this, filterProxy](const QString& q) {
        filterProxy->setQuery(q);
        treeView_->expandAll();
        treeView_->viewport()->update();
    });

    layout->addWidget(treeView_, 1);
}

void BookmarkSidebar::setupConnections() {
    connect(treeView_, &QTreeView::activated, this, &BookmarkSidebar::onItemActivated);
    connect(treeView_, &QTreeView::customContextMenuRequested, this, &BookmarkSidebar::onContextMenu);

    connect(&BookmarkManager::instance(), &BookmarkManager::dataChanged,
            this, &BookmarkSidebar::refreshModel);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, [this](bool) { treeView_->viewport()->update(); });

    connect(model_, &BookmarkModel::bookmarkRenamed,
            this, &BookmarkSidebar::onBookmarkRenamed);
    connect(model_, &BookmarkModel::folderRenamed,
            this, &BookmarkSidebar::onFolderRenamed);
    connect(model_, &BookmarkModel::bookmarkMoved,
            this, &BookmarkSidebar::onBookmarkMoved);
    connect(model_, &BookmarkModel::folderMoved,
            this, &BookmarkSidebar::onFolderMoved);
}

void BookmarkSidebar::setActiveConnections(const std::vector<Connection>& connections) {
    QSet<QString> endpoints;
    for (const Connection& c : connections) {
        endpoints.insert(QStringLiteral("%1|%2|%3")
            .arg(static_cast<int>(c.protocol()))
            .arg(c.host().toLower())
            .arg(c.port()));
    }
    delegate_->setActiveEndpoints(endpoints);
    treeView_->viewport()->update();
}

void BookmarkSidebar::refreshModel() {
    model_->setBookmarksAndFolders(BookmarkManager::instance().bookmarks(),
                                   BookmarkManager::instance().folders());
    treeView_->expandAll();
    treeView_->viewport()->update();
}

void BookmarkSidebar::selectBookmark(const BookmarkId& id) {
    if (id.isNull())
        return;

    const QModelIndexList matches = proxy_->match(
        proxy_->index(0, 0), BookmarkModel::BookmarkIdRole, QVariant::fromValue(id), 1,
        Qt::MatchExactly | Qt::MatchRecursive);
    if (matches.isEmpty())
        return;

    treeView_->setCurrentIndex(matches.first());
    treeView_->scrollTo(matches.first());
}

QModelIndex BookmarkSidebar::currentIndex() const {
    return proxy_->mapToSource(treeView_->currentIndex());
}

std::optional<Bookmark> BookmarkSidebar::bookmarkAt(const QModelIndex& index) const {
    if (!index.isValid())
        return std::nullopt;
    const QModelIndex src = (index.model() == proxy_) ? proxy_->mapToSource(index) : index;
    return model_->bookmarkAt(src);
}

void BookmarkSidebar::onItemActivated(const QModelIndex& proxyIndex) {
    const QModelIndex src = proxy_->mapToSource(proxyIndex);
    auto bookmark = model_->bookmarkAt(src);
    if (bookmark) {
        Q_EMIT bookmarkActivated(src);
        Q_EMIT bookmarkSelected(*bookmark);
    }
}

void BookmarkSidebar::onContextMenu(const QPoint& pos) {
    const QModelIndex proxyIdx = treeView_->indexAt(pos);
    const QModelIndex srcIdx = proxyIdx.isValid() ? proxy_->mapToSource(proxyIdx) : QModelIndex();

    QMenu menu(this);

    if (srcIdx.isValid()) {
        const bool isFolder = srcIdx.data(BookmarkModel::IsFolderRole).toBool();
        if (!isFolder) {
            const auto bookmark = model_->bookmarkAt(srcIdx);
            if (bookmark && bookmark->isLocalFolder()) {
                menu.addAction(icons::themed(QStringLiteral("folder-outline")), tr("Open in Local Pane"),
                               this, [this, srcIdx]() { Q_EMIT bookmarkActivated(srcIdx); });
            } else {
                menu.addAction(icons::themed(QStringLiteral("connect")), tr("Connect"), this, [this, srcIdx]() {
                    Q_EMIT bookmarkActivated(srcIdx);
                });
            }
            menu.addSeparator();
        }
        menu.addAction(tr("Rename"), this, [this, proxyIdx]() { onRename(proxyIdx); });
        menu.addAction(tr("Edit…"), this, [this, srcIdx]() { onEdit(srcIdx); });
        menu.addAction(icons::themed(QStringLiteral("trash")), tr("Delete"), this, [this, srcIdx]() { onDelete(srcIdx); });
        menu.addSeparator();
    }

    menu.addAction(icons::themed(QStringLiteral("plus")), tr("New Bookmark…"), this, &BookmarkSidebar::onNewBookmark);
    menu.addAction(icons::themed(QStringLiteral("folder-new")), tr("New Folder…"), this, &BookmarkSidebar::onNewFolder);

    menu.exec(treeView_->viewport()->mapToGlobal(pos));
}

void BookmarkSidebar::onNewFolder() {
    bool ok = false;
    const QString name = Dialogs::getText(this, tr("New Folder"), tr("Folder name:"), {}, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;

    BookmarkFolder folder(name);
    BookmarkManager::instance().addFolder(folder);
}

void BookmarkSidebar::onNewBookmark() {
    BookmarkDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted) {
        BookmarkManager::instance().addBookmark(dialog.bookmark());
    }
}

void BookmarkSidebar::onEdit(const QModelIndex& targetSrc) {
    const QModelIndex srcIdx = targetSrc.isValid() ? targetSrc : currentIndex();
    if (!srcIdx.isValid())
        return;

    const bool isFolder = srcIdx.data(BookmarkModel::IsFolderRole).toBool();
    if (isFolder) {
        auto folder = model_->folderAt(srcIdx);
        if (folder) {
            bool ok = false;
            const QString name = Dialogs::getText(this, tr("Rename Folder"), tr("Folder name:"),
                                                  folder->name(), &ok).trimmed();
            if (ok && !name.isEmpty() && name != folder->name()) {
                BookmarkFolder updated = *folder;
                updated.setName(name);
                BookmarkManager::instance().updateFolder(updated);
            }
        }
    } else {
        auto bookmark = model_->bookmarkAt(srcIdx);
        if (bookmark) {
            BookmarkDialog dialog(this);
            dialog.setBookmark(*bookmark);
            if (dialog.exec() == QDialog::Accepted) {
                const Bookmark updated = dialog.bookmark();
                BookmarkManager::instance().updateBookmark(updated);
                if (updated.remotePath() != bookmark->remotePath()) {
                    SessionStore::instance().clearBookmarkRemotePath(updated);
                    SessionStore::instance().save();
                }
            }
        }
    }
}

void BookmarkSidebar::onDelete(const QModelIndex& targetSrc) {
    const QModelIndex srcIdx = targetSrc.isValid() ? targetSrc : currentIndex();
    if (!srcIdx.isValid())
        return;

    const bool isFolder = srcIdx.data(BookmarkModel::IsFolderRole).toBool();
    const QString message = isFolder
        ? tr("Delete this folder? Any bookmarks inside it will be moved up one level.")
        : tr("Delete this bookmark?");

    if (!Dialogs::question(this, tr("Confirm Delete"), message, tr("Delete"), tr("Cancel")))
        return;

    if (isFolder) {
        auto folder = model_->folderAt(srcIdx);
        if (folder)
            BookmarkManager::instance().removeFolder(folder->id());
    } else {
        auto bookmark = model_->bookmarkAt(srcIdx);
        if (bookmark)
            BookmarkManager::instance().removeBookmark(bookmark->id());
    }
}

void BookmarkSidebar::onRename(const QModelIndex& targetProxy) {
    const QModelIndex proxyIdx = targetProxy.isValid() ? targetProxy : treeView_->currentIndex();
    if (proxyIdx.isValid())
        treeView_->edit(proxyIdx);
}

void BookmarkSidebar::onBookmarkRenamed(const BookmarkId& id, const QString& newName) {
    auto bm = BookmarkManager::instance().findById(id);
    if (bm) {
        bm->setName(newName);
        BookmarkManager::instance().updateBookmark(*bm);
    }
}

void BookmarkSidebar::onFolderRenamed(const QUuid& id, const QString& newName) {
    auto folder = BookmarkManager::instance().findFolderById(id);
    if (folder) {
        folder->setName(newName);
        BookmarkManager::instance().updateFolder(*folder);
    }
}

void BookmarkSidebar::onBookmarkMoved(const BookmarkId& id, const QString& targetFolderId) {
    auto bm = BookmarkManager::instance().findById(id);
    if (bm) {
        bm->setFolderId(targetFolderId);
        BookmarkManager::instance().updateBookmark(*bm);
    }
}

void BookmarkSidebar::onFolderMoved(const QUuid& id, const QString& targetParentId) {
    auto folder = BookmarkManager::instance().findFolderById(id);
    if (folder) {
        folder->setParentId(targetParentId);
        BookmarkManager::instance().updateFolder(*folder);
    }
}

} // namespace cove
