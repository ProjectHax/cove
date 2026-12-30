#include "ui/widgets/FileBrowserPane.hpp"

#include "core/config/Config.hpp"
#include "core/utils/SafePath.hpp"
#include "core/utils/ThemeManager.hpp"
#include "managers/TransferManager.hpp"
#include "ui/chrome/Dialogs.hpp"
#include "ui/delegates/FileItemDelegate.hpp"
#include "ui/models/FileSortFilterProxyModel.hpp"
#include "ui/models/FileSystemModel.hpp"
#include "ui/models/RemoteFileModel.hpp"
#include "ui/theme/IconProvider.hpp"
#include "ui/widgets/BreadcrumbBar.hpp"
#include "ui/widgets/FilePropertiesDialog.hpp"

#include <QAction>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace cove {

namespace {

class EmptyStateTreeView : public QTreeView {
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
                p.drawText(viewport()->rect().adjusted(16, 28, -16, -16),
                           Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, msg);
            }
        }
    }
};

QToolButton* makeIconButton(const QIcon& icon, const QString& tooltip, QWidget* parent) {
    auto* btn = new QToolButton(parent);
    btn->setObjectName(QStringLiteral("iconBtn"));
    btn->setIcon(icon);
    btn->setIconSize(QSize(15, 15));
    btn->setToolTip(tooltip);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
}

QString remoteParentPath(const QString& path) {
    QString p = path;
    while (p.size() > 1 && p.endsWith(QLatin1Char('/')))
        p.chop(1);
    const int slash = p.lastIndexOf(QLatin1Char('/'));
    if (slash <= 0)
        return QStringLiteral("/");
    return p.left(slash);
}

} // namespace

QString FileBrowserPane::safeLocalJoin(const QString& localDestDir, const QString& entryName) {
    return cove::safeLocalJoin(localDestDir, entryName);
}

FileBrowserPane::FileBrowserPane(Mode mode, QWidget* parent)
    : QWidget(parent)
    , mode_(mode)
{
    setObjectName(QStringLiteral("paneCard"));
    setAttribute(Qt::WA_StyledBackground, true);

    setupUi();
    setupConnections();

    if (mode_ == Local) {
        setCurrentPath(QDir::homePath());
    }
    updateBadgeStyle();
    updateHistoryButtons();
    updateFooter();
}

FileBrowserPane::~FileBrowserPane() = default;

void FileBrowserPane::setupUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);

    // Row 1: Identity header + navigation controls
    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("paneHeader"));
    header->setAttribute(Qt::WA_StyledBackground, true);
    header->setFixedHeight(38);
    auto* hl = new QHBoxLayout(header);
    hl->setContentsMargins(10, 4, 8, 4);
    hl->setSpacing(6);

    badgeLabel_ = new QLabel(mode_ == Local ? tr("LOCAL") : tr("REMOTE"), header);
    badgeLabel_->setAlignment(Qt::AlignCenter);

    titleLabel_ = new QLabel(mode_ == Local ? tr("This Computer") : tr("Not Connected"), header);
    titleLabel_->setObjectName(QStringLiteral("paneTitle"));
    titleLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    hl->addWidget(badgeLabel_);
    hl->addWidget(titleLabel_, 1);

    backBtn_ = makeIconButton(icons::themed(QStringLiteral("arrow-left")), tr("Back (Alt+Left)"), header);
    forwardBtn_ = makeIconButton(icons::themed(QStringLiteral("arrow-right")), tr("Forward (Alt+Right)"), header);
    upBtn_ = makeIconButton(icons::themed(QStringLiteral("arrow-up")), tr("Parent folder (Alt+Up)"), header);
    homeBtn_ = makeIconButton(icons::themed(QStringLiteral("home")), tr("Home directory"), header);
    refreshBtn_ = makeIconButton(icons::themed(QStringLiteral("refresh")), tr("Refresh (F5)"), header);
    newFolderBtn_ = makeIconButton(icons::themed(QStringLiteral("folder-new")), tr("New folder (Ctrl+Shift+N)"), header);

    hl->addWidget(backBtn_);
    hl->addWidget(forwardBtn_);
    hl->addWidget(upBtn_);
    hl->addWidget(homeBtn_);
    hl->addWidget(refreshBtn_);
    hl->addWidget(newFolderBtn_);

    if (mode_ == Remote) {
        disconnectBtn_ = makeIconButton(icons::themed(QStringLiteral("disconnect"), true), tr("Disconnect session"), header);
        hl->addWidget(disconnectBtn_);
    }

    layout->addWidget(header);

    // Row 2: Breadcrumb path bar + inline filter
    auto* subHeader = new QWidget(this);
    subHeader->setObjectName(QStringLiteral("paneSubHeader"));
    subHeader->setAttribute(Qt::WA_StyledBackground, true);
    subHeader->setFixedHeight(34);
    auto* sl = new QHBoxLayout(subHeader);
    sl->setContentsMargins(8, 3, 8, 3);
    sl->setSpacing(6);

    breadcrumbBar_ = new BreadcrumbBar(mode_ == Local, subHeader);
    breadcrumbBar_->setPlaceholderText(mode_ == Local ? tr("Local path") : tr("Remote path"));

    filterEdit_ = new QLineEdit(subHeader);
    filterEdit_->setObjectName(QStringLiteral("filterEdit"));
    filterEdit_->setPlaceholderText(tr("Filter…"));
    filterEdit_->setClearButtonEnabled(true);
    filterEdit_->setMaximumWidth(170);
    filterEdit_->setMinimumWidth(110);

    sl->addWidget(breadcrumbBar_, 1);
    sl->addWidget(filterEdit_);
    layout->addWidget(subHeader);

    // Main file list
    auto* emptyTree = new EmptyStateTreeView(this);
    emptyTree->emptyTextProvider = [this]() {
        const QString f = filterEdit_->text().trimmed();
        return f.isEmpty() ? tr("This folder is empty") : tr("No items match \"%1\"").arg(f);
    };
    treeView_ = emptyTree;
    treeView_->setObjectName(QStringLiteral("paneTree"));
    treeView_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    treeView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    treeView_->setDragEnabled(true);
    treeView_->setAcceptDrops(true);
    treeView_->setDropIndicatorShown(true);
    treeView_->setDragDropMode(QAbstractItemView::DragDrop);
    treeView_->setDefaultDropAction(Qt::CopyAction);
    treeView_->setContextMenuPolicy(Qt::CustomContextMenu);
    treeView_->setRootIsDecorated(false);
    treeView_->setUniformRowHeights(true);
    treeView_->setAlternatingRowColors(true);
    treeView_->setSortingEnabled(true);
    treeView_->setMouseTracking(true);
    treeView_->setItemDelegate(new FileItemDelegate(this));

    proxyModel_ = new FileSortFilterProxyModel(this);
    if (mode_ == Local) {
        localModel_ = new FileSystemModel(this);
        proxyModel_->setSourceModel(localModel_);
    } else {
        remoteModel_ = new RemoteFileModel(this);
        proxyModel_->setSourceModel(remoteModel_);
    }
    treeView_->setModel(proxyModel_);
    treeView_->sortByColumn(0, Qt::AscendingOrder);

    auto* hdr = treeView_->header();
    hdr->setStretchLastSection(true);
    hdr->setSectionResizeMode(QHeaderView::Interactive);
    hdr->setHighlightSections(false);
    hdr->setMinimumSectionSize(56);
    hdr->resizeSection(0, 168);  // Name
    hdr->resizeSection(1, 66);   // Size
    hdr->resizeSection(2, 96);   // Permissions

    treeView_->viewport()->installEventFilter(this);
    layout->addWidget(treeView_, 1);

    // Non-blocking remote pagination banner
    loadMoreBanner_ = new QWidget(this);
    loadMoreBanner_->setObjectName(QStringLiteral("loadMoreBanner"));
    loadMoreBanner_->setAttribute(Qt::WA_StyledBackground, true);
    auto* lml = new QHBoxLayout(loadMoreBanner_);
    lml->setContentsMargins(10, 4, 10, 4);
    lml->setSpacing(8);
    loadMoreLabel_ = new QLabel(loadMoreBanner_);
    loadMoreLabel_->setObjectName(QStringLiteral("dimLabel"));
    auto* loadMoreBtn = new QPushButton(tr("Load More"), loadMoreBanner_);
    loadMoreBtn->setCursor(Qt::PointingHandCursor);
    connect(loadMoreBtn, &QPushButton::clicked, this, &FileBrowserPane::onLoadMoreClicked);
    lml->addWidget(loadMoreLabel_, 1);
    lml->addWidget(loadMoreBtn);
    loadMoreBanner_->hide();
    layout->addWidget(loadMoreBanner_);

    // Row 3: Contextual footer
    auto* footer = new QWidget(this);
    footer->setObjectName(QStringLiteral("paneFooter"));
    footer->setAttribute(Qt::WA_StyledBackground, true);
    footer->setFixedHeight(32);
    auto* fl = new QHBoxLayout(footer);
    fl->setContentsMargins(10, 3, 8, 3);
    fl->setSpacing(6);

    footerInfo_ = new QLabel(footer);
    footerInfo_->setObjectName(QStringLiteral("dimLabel"));

    propsBtn_ = new QPushButton(tr("Properties"), footer);
    propsBtn_->setObjectName(QStringLiteral("ghost"));
    propsBtn_->setFocusPolicy(Qt::NoFocus);
    propsBtn_->setCursor(Qt::PointingHandCursor);
    propsBtn_->setEnabled(false);

    transferBtn_ = new QPushButton(
        mode_ == Local ? icons::themed(QStringLiteral("upload")) : icons::themed(QStringLiteral("download")),
        mode_ == Local ? tr("Upload") : tr("Download"),
        footer);
    transferBtn_->setObjectName(QStringLiteral("ghost"));
    transferBtn_->setIconSize(QSize(13, 13));
    transferBtn_->setFocusPolicy(Qt::NoFocus);
    transferBtn_->setCursor(Qt::PointingHandCursor);
    transferBtn_->setEnabled(false);

    fl->addWidget(footerInfo_, 1);
    fl->addWidget(propsBtn_);
    fl->addWidget(transferBtn_);
    layout->addWidget(footer);
}

void FileBrowserPane::setupConnections() {
    connect(backBtn_, &QToolButton::clicked, this, &FileBrowserPane::onGoBack);
    connect(forwardBtn_, &QToolButton::clicked, this, &FileBrowserPane::onGoForward);
    connect(upBtn_, &QToolButton::clicked, this, &FileBrowserPane::onGoUp);
    connect(homeBtn_, &QToolButton::clicked, this, &FileBrowserPane::onGoHome);
    connect(refreshBtn_, &QToolButton::clicked, this, &FileBrowserPane::onRefresh);
    connect(newFolderBtn_, &QToolButton::clicked, this, &FileBrowserPane::onNewFolder);
    if (disconnectBtn_) {
        connect(disconnectBtn_, &QToolButton::clicked, this, &FileBrowserPane::disconnectRequested);
    }

    connect(breadcrumbBar_, &BreadcrumbBar::pathActivated, this, [this](const QString& path) {
        navigateTo(path);
    });
    connect(filterEdit_, &QLineEdit::textChanged, this, [this](const QString& text) {
        proxyModel_->setFilterText(text);
        updateFooter();
        treeView_->viewport()->update();
    });

    connect(propsBtn_, &QPushButton::clicked, this, &FileBrowserPane::onProperties);
    connect(transferBtn_, &QPushButton::clicked, this, &FileBrowserPane::onPrimaryTransferClicked);

    connect(treeView_, &QTreeView::activated, this, &FileBrowserPane::onItemActivated);
    connect(treeView_->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &FileBrowserPane::onSelectionChanged);

    connect(proxyModel_, &QAbstractItemModel::modelReset, this, [this]() {
        updateFooter();
        updateLoadMoreBanner();
        treeView_->viewport()->update();
    });
    connect(proxyModel_, &QAbstractItemModel::rowsInserted, this, [this]() {
        updateFooter();
        updateLoadMoreBanner();
    });
    connect(proxyModel_, &QAbstractItemModel::rowsRemoved, this, [this]() {
        updateFooter();
        updateLoadMoreBanner();
    });

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this](bool) {
        updateBadgeStyle();
        treeView_->viewport()->update();
    });

    connect(treeView_, &QTreeView::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu(this);

        const QList<FileItem> selected = selectedItems();
        const bool hasSelection = !selected.isEmpty();

        menu.addAction(icons::themed(QStringLiteral("refresh")), tr("Refresh"), this, &FileBrowserPane::onRefresh);
        menu.addSeparator();

        QAction* openAction = menu.addAction(tr("Open"));
        bool canOpen = hasSelection;
        if (mode_ == Remote && canOpen) {
            canOpen = std::all_of(selected.begin(), selected.end(),
                                  [](const FileItem& item) { return item.isDirectory(); });
        }
        openAction->setEnabled(canOpen);
        connect(openAction, &QAction::triggered, this, [this]() {
            onItemActivated(treeView_->currentIndex());
        });

        if (mode_ == Local && remoteConnected_ && hasSelection) {
            menu.addSeparator();
            menu.addAction(icons::themed(QStringLiteral("upload")), tr("Upload to Active Server"),
                           this, &FileBrowserPane::onPrimaryTransferClicked);
        }

        if (mode_ == Remote && handler_) {
            menu.addSeparator();

            QAction* downloadQuick = menu.addAction(icons::themed(QStringLiteral("download")),
                                                    tr("Download to Local Pane"));
            downloadQuick->setEnabled(hasSelection);
            connect(downloadQuick, &QAction::triggered, this, &FileBrowserPane::onPrimaryTransferClicked);

            QAction* downloadToAction = menu.addAction(tr("Download to…"));
            downloadToAction->setEnabled(hasSelection);
            connect(downloadToAction, &QAction::triggered, this, [this, selected]() {
                const QString destDir = QFileDialog::getExistingDirectory(
                    this, tr("Select Download Location"), QDir::homePath(),
                    QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
                if (!destDir.isEmpty())
                    downloadItemsTo(selected, destDir);
            });

            QAction* downloadDirAction = menu.addAction(tr("Download Current Directory…"));
            connect(downloadDirAction, &QAction::triggered, this, [this]() {
                const QString destDir = QFileDialog::getExistingDirectory(
                    this, tr("Select Download Location"), QDir::homePath(),
                    QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
                if (!destDir.isEmpty())
                    downloadCurrentDirectory(destDir);
            });
        }

        menu.addSeparator();
        menu.addAction(icons::themed(QStringLiteral("folder-new")), tr("New Folder…"),
                       this, &FileBrowserPane::onNewFolder);

        QAction* renameAction = menu.addAction(tr("Rename…"));
        renameAction->setEnabled(hasSelection);
        connect(renameAction, &QAction::triggered, this, &FileBrowserPane::onRename);

        QAction* deleteAction = menu.addAction(icons::themed(QStringLiteral("trash")), tr("Delete"));
        deleteAction->setEnabled(hasSelection);
        connect(deleteAction, &QAction::triggered, this, &FileBrowserPane::onDelete);

        menu.addSeparator();
        QAction* propertiesAction = menu.addAction(tr("Properties…"));
        propertiesAction->setEnabled(hasSelection);
        connect(propertiesAction, &QAction::triggered, this, &FileBrowserPane::onProperties);

        menu.exec(treeView_->viewport()->mapToGlobal(pos));
    });

    if (localModel_) {
        connect(localModel_, &FileSystemModel::downloadRequested,
                this, &FileBrowserPane::downloadRequested);
        connect(localModel_, &FileSystemModel::downloadItemsRequested,
                this, [this](const std::vector<FileItem>& items, const QString& localDir) {
                    QList<FileItem> list;
                    list.reserve(static_cast<qsizetype>(items.size()));
                    for (const auto& item : items) {
                        list.append(item);
                    }
                    Q_EMIT downloadItemsRequested(list, localDir);
                });
    }
    if (remoteModel_) {
        connect(remoteModel_, &RemoteFileModel::uploadRequested,
                this, &FileBrowserPane::uploadRequested);
        connect(remoteModel_, &RemoteFileModel::errorOccurred,
                this, [this](const QString& err) {
                    Q_EMIT statusMessage(tr("Remote error: %1").arg(err));
                });
        connect(remoteModel_, &RemoteFileModel::loadingFinished,
                this, [this]() {
                    updateLoadMoreBanner();
                    updateFooter();
                });
    }
}

void FileBrowserPane::setConnectionInfo(const Connection& connection) {
    connectionProtocol_ = connection.protocol();
    hasConnectionInfo_ = true;
    badgeLabel_->setText(protocolToString(connection.protocol()).toUpper());
    titleLabel_->setText(connection.displayName());
    titleLabel_->setToolTip(QStringLiteral("%1 — %2").arg(
        protocolToString(connection.protocol()).toUpper(), connection.displayName()));
    updateBadgeStyle();
}

void FileBrowserPane::setRemoteConnected(bool connected) {
    remoteConnected_ = connected;
    updateFooter();
}

void FileBrowserPane::updateBadgeStyle() {
    const ThemeTokens& t = ThemeManager::instance().tokens();
    QColor fg = t.textDim;
    QColor bg = t.hover;
    if (mode_ == Remote && hasConnectionInfo_) {
        fg = ThemeManager::protocolColor(connectionProtocol_, t.dark);
        bg = fg;
        bg.setAlpha(t.dark ? 45 : 26);
    }
    badgeLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; background: rgba(%2,%3,%4,%5); border-radius: 4px; "
        "padding: 2px 7px; font-weight: 700; font-size: 10px; }")
        .arg(fg.name())
        .arg(bg.red()).arg(bg.green()).arg(bg.blue()).arg(bg.alphaF(), 0, 'f', 3));
}

void FileBrowserPane::setCurrentPath(const QString& path) {
    navigateTo(path);
}

QString FileBrowserPane::currentPath() const {
    if (mode_ == Local && localModel_)
        return localModel_->rootPath();
    if (mode_ == Remote && remoteModel_)
        return remoteModel_->currentPath();
    return {};
}

void FileBrowserPane::setShowHidden(bool show) {
    showHidden_ = show;
    if (mode_ == Local && localModel_)
        localModel_->setShowHidden(show);
    else if (mode_ == Remote && remoteModel_)
        remoteModel_->setShowHidden(show);
}

void FileBrowserPane::setHandler(ProtocolHandlerPtr handler) {
    handler_ = std::move(handler);
    if (mode_ == Remote && remoteModel_)
        remoteModel_->setHandler(handler_);

    backHistory_.clear();
    forwardHistory_.clear();
    filterEdit_->clear();
    updateHistoryButtons();

    if (handler_ && handler_->isConnected()) {
        breadcrumbBar_->setPath(handler_->currentPath());
    } else {
        breadcrumbBar_->setPath({});
    }
    updateLoadMoreBanner();
    updateFooter();
}

void FileBrowserPane::focusPathBar() {
    breadcrumbBar_->startEditing();
}

void FileBrowserPane::focusFilter() {
    filterEdit_->setFocus();
    filterEdit_->selectAll();
}

void FileBrowserPane::refresh() {
    if (mode_ == Local && localModel_)
        localModel_->refresh();
    else if (mode_ == Remote && remoteModel_)
        remoteModel_->refresh();
    updateLoadMoreBanner();
    updateFooter();
}

void FileBrowserPane::navigateTo(const QString& path, bool recordHistory) {
    if (path.isEmpty())
        return;

    QString targetPath = path;
    if (mode_ == Local) {
        QDir dir(targetPath);
        if (!dir.exists()) {
            Dialogs::warning(this, tr("Folder Not Found"),
                             tr("The directory \"%1\" does not exist.").arg(targetPath));
            breadcrumbBar_->setPath(currentPath());
            return;
        }
        targetPath = dir.absolutePath();
    }

    if (recordHistory) {
        const QString current = currentPath();
        if (!current.isEmpty() && current != targetPath) {
            backHistory_.append(current);
            forwardHistory_.clear();
        }
    }

    if (mode_ == Local) {
        if (localModel_)
            localModel_->setRootPath(targetPath);
    } else {
        if (remoteModel_ && handler_)
            remoteModel_->setCurrentPath(targetPath);
    }

    filterEdit_->clear();
    breadcrumbBar_->setPath(targetPath);
    updateHistoryButtons();
    updateLoadMoreBanner();
    updateFooter();
    Q_EMIT pathChanged(targetPath);
}

void FileBrowserPane::updateHistoryButtons() {
    backBtn_->setEnabled(!backHistory_.isEmpty());
    forwardBtn_->setEnabled(!forwardHistory_.isEmpty());
}

void FileBrowserPane::updateLoadMoreBanner() {
    const bool show = (mode_ == Remote && remoteModel_ && remoteModel_->hasMore());
    if (show) {
        loadMoreLabel_->setText(tr("%1 items loaded from server").arg(remoteModel_->rowCount()));
    }
    loadMoreBanner_->setVisible(show);
}

void FileBrowserPane::updateFooter() {
    const QList<FileItem> sel = selectedItems();
    const int visibleRows = proxyModel_->rowCount();

    if (!sel.isEmpty()) {
        FileSize totalBytes = 0;
        int files = 0;
        for (const FileItem& item : sel) {
            if (item.isFile()) {
                totalBytes += item.size();
                ++files;
            }
        }
        if (files > 0) {
            FileItem ref;
            ref.setType(FileType::File);
            ref.setSize(totalBytes);
            footerInfo_->setText(tr("%1 selected · %2").arg(sel.size()).arg(ref.sizeString()));
        } else {
            footerInfo_->setText(tr("%1 selected").arg(sel.size()));
        }
    } else if (!filterEdit_->text().trimmed().isEmpty()) {
        footerInfo_->setText(tr("%1 matching items").arg(visibleRows));
    } else {
        footerInfo_->setText(tr("%1 items").arg(visibleRows));
    }

    const bool hasSel = !sel.isEmpty();
    propsBtn_->setEnabled(hasSel);
    if (mode_ == Local) {
        transferBtn_->setEnabled(hasSel && remoteConnected_);
    } else {
        transferBtn_->setEnabled(hasSel && handler_ && handler_->isConnected());
    }
}

FileItem FileBrowserPane::fileItemForProxyIndex(const QModelIndex& proxyIndex) const {
    if (!proxyIndex.isValid())
        return {};
    const QModelIndex src = proxyModel_->mapToSource(proxyIndex);
    if (mode_ == Local && localModel_)
        return localModel_->fileItem(src);
    if (mode_ == Remote && remoteModel_)
        return remoteModel_->fileItem(src);
    return {};
}

void FileBrowserPane::onItemActivated(const QModelIndex& proxyIndex) {
    const FileItem item = fileItemForProxyIndex(proxyIndex);
    if (item.name().isEmpty())
        return;

    if (item.isDirectory()) {
        navigateTo(item.path());
    } else if (mode_ == Remote && item.isSymlink() && handler_) {
        auto st = handler_->stat(item.path());
        if (st.isOk() && st.value().isDirectory()) {
            navigateTo(item.path());
        } else {
            Q_EMIT fileActivated(item);
        }
    } else {
        if (mode_ == Local)
            QDesktopServices::openUrl(QUrl::fromLocalFile(item.path()));
        Q_EMIT fileActivated(item);
    }
}

void FileBrowserPane::onSelectionChanged() {
    updateFooter();
    Q_EMIT selectionChanged(selectedItems());
}

void FileBrowserPane::onGoBack() {
    if (backHistory_.isEmpty())
        return;
    const QString current = currentPath();
    if (!current.isEmpty())
        forwardHistory_.append(current);
    navigateTo(backHistory_.takeLast(), false);
}

void FileBrowserPane::onGoForward() {
    if (forwardHistory_.isEmpty())
        return;
    const QString current = currentPath();
    if (!current.isEmpty())
        backHistory_.append(current);
    navigateTo(forwardHistory_.takeLast(), false);
}

void FileBrowserPane::onGoUp() {
    const QString path = currentPath();
    if (path.isEmpty())
        return;

    if (mode_ == Local) {
        QDir dir(path);
        if (dir.cdUp())
            navigateTo(dir.absolutePath());
    } else {
        const QString parent = remoteParentPath(path);
        if (parent != path)
            navigateTo(parent);
    }
}

void FileBrowserPane::onGoHome() {
    if (mode_ == Local) {
        navigateTo(QDir::homePath());
    } else if (handler_) {
        navigateTo(handler_->homePath());
    }
}

void FileBrowserPane::onRefresh() {
    refresh();
}

void FileBrowserPane::onNewFolder() {
    bool ok = false;
    const QString name = Dialogs::getText(this, tr("New Folder"), tr("Folder name:"), {}, &ok).trimmed();
    if (!ok || name.isEmpty())
        return;

    if (!isValidEntryName(name)) {
        Dialogs::warning(this, tr("Invalid Name"),
                         tr("Folder name cannot be \".\", \"..\", or contain path separators."));
        return;
    }

    QString path = currentPath();
    if (!path.endsWith(QLatin1Char('/')))
        path += QLatin1Char('/');
    path += name;

    if (mode_ == Local) {
        QDir dir;
        if (!dir.mkpath(path)) {
            Dialogs::warning(this, tr("Error"), tr("Failed to create folder \"%1\".").arg(name));
        }
    } else if (handler_) {
        auto result = handler_->createDirectory(path);
        if (!result) {
            Dialogs::warning(this, tr("Error"), result.error().message);
        }
    }

    refresh();
}

void FileBrowserPane::onDelete() {
    const QList<FileItem> items = selectedItems();
    if (items.isEmpty())
        return;

    if (Config::instance().confirmDelete()) {
        const QString message = items.size() == 1
            ? tr("Delete \"%1\"? This cannot be undone.").arg(items[0].name())
            : tr("Delete %1 selected items? This cannot be undone.").arg(items.size());

        if (!Dialogs::question(this, tr("Confirm Delete"), message, tr("Delete"), tr("Cancel")))
            return;
    }

    QStringList failures;
    for (const FileItem& item : items) {
        if (mode_ == Local) {
            const bool removed = item.isDirectory()
                ? QDir(item.path()).removeRecursively()
                : QFile::remove(item.path());
            if (!removed) {
                failures.append(item.name());
            }
        } else if (handler_) {
            auto res = item.isDirectory()
                ? handler_->removeDirectory(item.path())
                : handler_->deleteFile(item.path());
            if (!res) {
                failures.append(QStringLiteral("%1: %2").arg(item.name(), res.error().message));
            }
        }
    }

    if (!failures.isEmpty()) {
        Dialogs::warning(this, tr("Delete Failed"),
                         tr("Could not delete:\n%1").arg(failures.join(QLatin1Char('\n'))));
    }

    refresh();
}

void FileBrowserPane::onRename() {
    const QModelIndex idx = treeView_->currentIndex();
    if (!idx.isValid())
        return;

    const FileItem item = fileItemForProxyIndex(idx);
    if (item.name().isEmpty())
        return;

    bool ok = false;
    const QString newName = Dialogs::getText(this, tr("Rename"), tr("New name:"), item.name(), &ok).trimmed();
    if (!ok || newName.isEmpty() || newName == item.name())
        return;

    if (!isValidEntryName(newName)) {
        Dialogs::warning(this, tr("Invalid Name"),
                         tr("Name cannot be \".\", \"..\", or contain path separators."));
        return;
    }

    if (mode_ == Local) {
        const QString newPath = QDir(QFileInfo(item.path()).absolutePath()).filePath(newName);
        if (!QFile::rename(item.path(), newPath)) {
            Dialogs::warning(this, tr("Error"), tr("Failed to rename \"%1\".").arg(item.name()));
        }
    } else if (handler_) {
        QString cleanedPath = item.path();
        while (cleanedPath.size() > 1 && cleanedPath.endsWith(QLatin1Char('/'))) {
            cleanedPath.chop(1);
        }
        const QString parent = cleanedPath.section(QLatin1Char('/'), 0, -2);
        const QString newPath = (parent.isEmpty() ? QString() : parent) + QLatin1Char('/') + newName;
        auto result = handler_->rename(cleanedPath, newPath);
        if (!result) {
            Dialogs::warning(this, tr("Error"), result.error().message);
        }
    }

    refresh();
}

void FileBrowserPane::onProperties() {
    const QList<FileItem> selected = selectedItems();
    if (selected.isEmpty())
        return;

    const auto dialogMode = (mode_ == Local) ? FilePropertiesDialog::Local
                                             : FilePropertiesDialog::Remote;
    FilePropertiesDialog dialog(selected, dialogMode, handler_, this);
    if (dialog.exec() == QDialog::Accepted)
        refresh();
}

void FileBrowserPane::onPrimaryTransferClicked() {
    const QList<FileItem> selected = selectedItems();
    if (selected.isEmpty())
        return;

    if (mode_ == Local) {
        QStringList paths;
        paths.reserve(selected.size());
        for (const FileItem& item : selected)
            paths.append(item.path());
        Q_EMIT uploadSelectedRequested(paths);
    } else {
        Q_EMIT downloadSelectedRequested(selected);
    }
}

void FileBrowserPane::onLoadMoreClicked() {
    if (mode_ == Remote && remoteModel_ && remoteModel_->hasMore()) {
        remoteModel_->loadNextPage();
        updateLoadMoreBanner();
        updateFooter();
    }
}

QList<FileItem> FileBrowserPane::selectedItems() const {
    QList<FileItem> items;
    if (!treeView_->selectionModel())
        return items;

    const QModelIndexList indexes = treeView_->selectionModel()->selectedRows();
    items.reserve(indexes.size());
    for (const QModelIndex& proxyIdx : indexes) {
        const FileItem item = fileItemForProxyIndex(proxyIdx);
        if (!item.name().isEmpty())
            items.append(item);
    }
    return items;
}

void FileBrowserPane::downloadItemsTo(const QList<FileItem>& items, const QString& localDestDir) {
    if (!handler_ || localDestDir.isEmpty())
        return;

    if (Config::instance().confirmOverwrite()) {
        QStringList existing;
        for (const FileItem& item : items) {
            if (item.isDirectory()) continue;
            const QString localPath = safeLocalJoin(localDestDir, item.name());
            if (!localPath.isEmpty() && QFileInfo::exists(localPath)) {
                existing.append(item.name());
            }
        }
        if (!existing.isEmpty()) {
            const QString msg = existing.size() == 1
                ? tr("Local file \"%1\" already exists. Overwrite it?").arg(existing.first())
                : tr("%1 destination files already exist. Overwrite them?").arg(existing.size());
            if (!Dialogs::question(this, tr("Confirm Overwrite"), msg, tr("Overwrite"), tr("Cancel"))) {
                return;
            }
        }
    }

    QStringList skippedUnsafe;
    for (const FileItem& item : items) {
        const QString localPath = safeLocalJoin(localDestDir, item.name());
        if (localPath.isEmpty()) {
            skippedUnsafe.append(item.name());
            continue;
        }
        if (item.isDirectory()) {
            downloadDirectoryRecursive(item.path(), localPath);
        } else {
            TransferManager::instance().queueDownload(handler_, item.path(), localPath);
        }
    }

    if (!skippedUnsafe.isEmpty()) {
        Dialogs::warning(this, tr("Skipped Unsafe Filenames"),
                         tr("Skipped items with unsafe paths:\n%1").arg(skippedUnsafe.join(QLatin1Char('\n'))));
    }
}

void FileBrowserPane::downloadDirectoryRecursive(const QString& remotePath, const QString& localPath) {
    if (!handler_)
        return;

    if (!QDir().mkpath(localPath)) {
        Dialogs::warning(this, tr("Download Error"),
                         tr("Failed to create local directory: %1").arg(localPath));
        return;
    }

    ListOptions options;
    options.includeHidden = showHidden_;
    options.followSymlinks = Config::instance().followSymlinks();
    int queuedCount = 0;

    do {
        auto result = handler_->listDirectoryPaged(remotePath, options);
        if (!result) {
            Dialogs::warning(this, tr("Download Error"),
                             tr("Failed to list directory: %1").arg(result.error().message));
            return;
        }

        auto& listResult = result.value();

        for (const FileItem& item : listResult.items) {
            const QString itemLocalPath = safeLocalJoin(localPath, item.name());
            if (itemLocalPath.isEmpty())
                continue;
            ++queuedCount;
            if (item.isDirectory())
                downloadDirectoryRecursive(item.path(), itemLocalPath);
            else
                TransferManager::instance().queueDownload(handler_, item.path(), itemLocalPath);
        }

        if (!listResult.hasMore)
            break;

        if (!Dialogs::question(this, tr("Continue Download"),
                               tr("Queued %1 entries so far from \"%2\". Load next batch?")
                                   .arg(queuedCount).arg(remotePath),
                               tr("Continue"), tr("Stop"))) {
            return;
        }

        options.continuationToken = listResult.continuationToken;
    } while (true);
}

void FileBrowserPane::downloadCurrentDirectory(const QString& localDestDir) {
    if (!handler_)
        return;

    const QString remotePath = currentPath();
    ListOptions options;
    options.includeHidden = showHidden_;
    options.followSymlinks = Config::instance().followSymlinks();
    int queuedCount = 0;

    do {
        auto result = handler_->listDirectoryPaged(remotePath, options);
        if (!result) {
            Dialogs::warning(this, tr("Download Error"),
                             tr("Failed to list directory: %1").arg(result.error().message));
            return;
        }

        auto& listResult = result.value();

        for (const FileItem& item : listResult.items) {
            const QString itemLocalPath = safeLocalJoin(localDestDir, item.name());
            if (itemLocalPath.isEmpty())
                continue;
            ++queuedCount;
            if (item.isDirectory())
                downloadDirectoryRecursive(item.path(), itemLocalPath);
            else
                TransferManager::instance().queueDownload(handler_, item.path(), itemLocalPath);
        }

        if (!listResult.hasMore)
            break;

        if (!Dialogs::question(this, tr("Continue Download"),
                               tr("Queued %1 entries so far. Load next batch?").arg(queuedCount),
                               tr("Continue"), tr("Stop"))) {
            return;
        }

        options.continuationToken = listResult.continuationToken;
    } while (true);
}

void FileBrowserPane::uploadDirectoryRecursive(const QString& localPath, const QString& remotePath) {
    if (!handler_)
        return;

    // S3 uses virtual key prefixes rather than real directories
    if (handler_->protocol() != Protocol::S3) {
        auto mkdirResult = handler_->createDirectory(remotePath);
        if (!mkdirResult) {
            auto st = handler_->stat(remotePath);
            if (!st.isOk() || !st.value().isDirectory()) {
                Dialogs::warning(this, tr("Upload Error"),
                                 tr("Failed to create remote directory: %1").arg(mkdirResult.error().message));
                return;
            }
        }
    }

    QDirIterator it(localPath,
                    QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::NoSymLinks);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        const QString itemRemotePath = remotePath.endsWith(QLatin1Char('/'))
            ? (remotePath + info.fileName())
            : (remotePath + QLatin1Char('/') + info.fileName());

        if (info.isDir())
            uploadDirectoryRecursive(info.absoluteFilePath(), itemRemotePath);
        else
            TransferManager::instance().queueUpload(handler_, info.absoluteFilePath(), itemRemotePath);
    }
}

bool FileBrowserPane::eventFilter(QObject* obj, QEvent* event) {
    if (obj == treeView_->viewport() && event->type() == QEvent::MouseButtonPress) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::BackButton) {
            onGoBack();
            return true;
        }
        if (mouseEvent->button() == Qt::ForwardButton) {
            onGoForward();
            return true;
        }
    }
    return QWidget::eventFilter(obj, event);
}

void FileBrowserPane::keyPressEvent(QKeyEvent* event) {
    const auto mods = event->modifiers();
    if (event->key() == Qt::Key_F5 || (mods == Qt::ControlModifier && event->key() == Qt::Key_R)) {
        refresh();
        return;
    }
    if (mods == Qt::ControlModifier && event->key() == Qt::Key_L) {
        focusPathBar();
        return;
    }
    if (mods == Qt::ControlModifier && event->key() == Qt::Key_F) {
        focusFilter();
        return;
    }
    if (mods == Qt::AltModifier && event->key() == Qt::Key_Left) {
        onGoBack();
        return;
    }
    if (mods == Qt::AltModifier && event->key() == Qt::Key_Right) {
        onGoForward();
        return;
    }
    if ((mods == Qt::AltModifier && event->key() == Qt::Key_Up) ||
        (mods == Qt::NoModifier && event->key() == Qt::Key_Backspace && !filterEdit_->hasFocus())) {
        onGoUp();
        return;
    }
    if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && event->key() == Qt::Key_N) {
        onNewFolder();
        return;
    }
    if (event->key() == Qt::Key_F2 && treeView_->hasFocus()) {
        onRename();
        return;
    }
    if (event->key() == Qt::Key_Delete && treeView_->hasFocus()) {
        onDelete();
        return;
    }
    QWidget::keyPressEvent(event);
}

} // namespace cove
