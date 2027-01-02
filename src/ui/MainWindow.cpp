#include "ui/MainWindow.hpp"

#include "core/config/Config.hpp"
#include "core/config/SessionStore.hpp"
#include "core/utils/ThemeManager.hpp"
#include "managers/BookmarkManager.hpp"
#include "managers/ConnectionManager.hpp"
#include "managers/TransferManager.hpp"
#include "ui/chrome/Dialogs.hpp"
#include "ui/chrome/TitleBar.hpp"
#include "ui/chrome/WindowChrome.hpp"
#include "ui/theme/IconProvider.hpp"
#include "ui/widgets/AboutDialog.hpp"
#include "ui/widgets/BookmarkDialog.hpp"
#include "ui/widgets/BookmarkSidebar.hpp"
#include "ui/widgets/ConnectionDialog.hpp"
#include "ui/widgets/FileBrowserPane.hpp"
#include "ui/widgets/QuickConnectHub.hpp"
#include "ui/widgets/RemoteSessionTabs.hpp"
#include "ui/widgets/SettingsDialog.hpp"
#include "ui/widgets/StatusTransferBar.hpp"
#include "ui/widgets/TransferQueueWidget.hpp"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMimeData>
#include <QPointer>
#include <QSplitter>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <cstdio>

namespace cove {

namespace {

// Password-authenticated bookmarks that neither store nor carry a password
// can only connect after asking the user for it.
bool needsPasswordPrompt(const Bookmark& bookmark) {
    return bookmark.protocol() != Protocol::S3 &&
           bookmark.authMethod() == AuthMethod::Password &&
           !bookmark.savePassword() &&
           bookmark.password().isEmpty();
}

} // namespace

MainWindow::MainWindow(std::optional<TitleBarMode> titleBarOverride, QWidget* parent)
    : QMainWindow(parent)
    , titleBarOverride_(titleBarOverride)
{
    setWindowTitle(QStringLiteral("Cove"));
    setMinimumSize(960, 660);
    resize(1340, 840);
    setAcceptDrops(true);

    sessionSaveTimer_ = new QTimer(this);
    sessionSaveTimer_->setSingleShot(true);
    sessionSaveTimer_->setInterval(500);
    connect(sessionSaveTimer_, &QTimer::timeout, this, &MainWindow::saveSessionState);

    setupActions();
    setupUi();
    setupConnections();

    chrome_ = new WindowChrome(this);
    applyChrome();

    loadSettings();
    updateConnectionUi();
}

MainWindow::~MainWindow() {
    saveSettings();
}

void MainWindow::setupActions() {
    toggleSidebarAct_ = new QAction(icons::themed(QStringLiteral("sidebar")), tr("Bookmarks"), this);
    toggleSidebarAct_->setCheckable(true);
    toggleSidebarAct_->setChecked(true);
    toggleSidebarAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B));
    toggleSidebarAct_->setToolTip(tr("Toggle Bookmarks sidebar (Ctrl+Shift+B)"));
    connect(toggleSidebarAct_, &QAction::toggled, this, &MainWindow::onToggleSidebar);

    connectAct_ = new QAction(icons::themed(QStringLiteral("connect")), tr("Connect…"), this);
    connectAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_O));
    connectAct_->setToolTip(tr("Connect to a server (Ctrl+O)"));
    connect(connectAct_, &QAction::triggered, this, &MainWindow::onConnect);

    connectPrimaryAct_ = new QAction(icons::tinted(QStringLiteral("plus"), Qt::white), tr("Connect"), this);
    connectPrimaryAct_->setToolTip(tr("Connect to a server (Ctrl+O)"));
    connect(connectPrimaryAct_, &QAction::triggered, this, &MainWindow::onConnect);

    newTabAct_ = new QAction(icons::themed(QStringLiteral("plus")), tr("New Connection Tab"), this);
    newTabAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_T));
    connect(newTabAct_, &QAction::triggered, this, [this]() {
        if (remoteTabs_)
            remoteTabs_->openNewConnectTab();
    });

    closeTabAct_ = new QAction(icons::themed(QStringLiteral("close")), tr("Close Active Tab"), this);
    closeTabAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    connect(closeTabAct_, &QAction::triggered, this, [this]() {
        if (remoteTabs_)
            remoteTabs_->closeCurrentTab();
    });

    disconnectAct_ = new QAction(icons::themed(QStringLiteral("disconnect")), tr("Disconnect Active Server"), this);
    disconnectAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_D));
    disconnectAct_->setEnabled(false);
    connect(disconnectAct_, &QAction::triggered, this, &MainWindow::onDisconnectActive);

    toggleLocalPaneAct_ = new QAction(icons::themed(QStringLiteral("split-pane")), tr("Local Pane"), this);
    toggleLocalPaneAct_->setCheckable(true);
    toggleLocalPaneAct_->setChecked(true);
    toggleLocalPaneAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    toggleLocalPaneAct_->setToolTip(tr("Show or hide local computer pane (Ctrl+Shift+L)"));
    connect(toggleLocalPaneAct_, &QAction::toggled, this, &MainWindow::onToggleLocalPane);

    toggleTransfersAct_ = new QAction(icons::themed(QStringLiteral("download")), tr("Transfer Queue"), this);
    toggleTransfersAct_->setCheckable(true);
    toggleTransfersAct_->setChecked(false);
    toggleTransfersAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_J));
    toggleTransfersAct_->setToolTip(tr("Show or hide transfer drawer (Ctrl+J)"));
    connect(toggleTransfersAct_, &QAction::toggled, this, &MainWindow::onToggleTransferDrawer);

    refreshAct_ = new QAction(icons::themed(QStringLiteral("refresh")), tr("Refresh"), this);
    refreshAct_->setShortcut(Qt::Key_F5);
    refreshAct_->setToolTip(tr("Refresh active panes (F5)"));
    connect(refreshAct_, &QAction::triggered, this, [this]() {
        if (localPane_ && localPane_->isVisible())
            localPane_->refresh();
        if (remoteTabs_)
            remoteTabs_->refreshActive();
    });

    newBookmarkAct_ = new QAction(icons::themed(QStringLiteral("bookmark")), tr("New Bookmark…"), this);
    newBookmarkAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    connect(newBookmarkAct_, &QAction::triggered, this, &MainWindow::onNewBookmark);

    bookmarkLocalFolderAct_ = new QAction(icons::themed(QStringLiteral("folder-outline")),
                                          tr("Bookmark Current Local Folder"), this);
    bookmarkLocalFolderAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D));
    connect(bookmarkLocalFolderAct_, &QAction::triggered, this, [this]() {
        if (localPane_)
            onBookmarkLocalFolder(localPane_->currentPath());
    });

    showHiddenAct_ = new QAction(tr("Show Hidden Files"), this);
    showHiddenAct_->setCheckable(true);
    showHiddenAct_->setChecked(Config::instance().showHiddenFiles());
    showHiddenAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
    connect(showHiddenAct_, &QAction::toggled, this, [this](bool checked) {
        Config::instance().setShowHiddenFiles(checked);
        if (localPane_)
            localPane_->setShowHidden(checked);
        if (remoteTabs_)
            remoteTabs_->setShowHidden(checked);
    });

    settingsAct_ = new QAction(icons::themed(QStringLiteral("settings")), tr("Settings…"), this);
    settingsAct_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    settingsAct_->setToolTip(tr("Appearance, browsing, and transfer settings (Ctrl+,)"));
    connect(settingsAct_, &QAction::triggered, this, &MainWindow::onShowPreferences);

    aboutAct_ = new QAction(tr("About Cove"), this);
    connect(aboutAct_, &QAction::triggered, this, &MainWindow::onAbout);

    quitAct_ = new QAction(tr("Quit"), this);
    quitAct_->setShortcut(QKeySequence::Quit);
    connect(quitAct_, &QAction::triggered, this, &MainWindow::close);

    // Keep all actions attached to the window so shortcuts always fire.
    addActions({
        toggleSidebarAct_, connectAct_, newTabAct_, closeTabAct_, disconnectAct_,
        toggleLocalPaneAct_, toggleTransfersAct_, refreshAct_, newBookmarkAct_,
        bookmarkLocalFolderAct_,
        showHiddenAct_, settingsAct_, aboutAct_, quitAct_
    });

    // Shared compact overflow App Menu
    appMenu_ = new QMenu(this);
    appMenu_->addAction(connectAct_);
    appMenu_->addAction(newTabAct_);
    appMenu_->addAction(disconnectAct_);
    appMenu_->addSeparator();
    appMenu_->addAction(newBookmarkAct_);
    appMenu_->addAction(bookmarkLocalFolderAct_);
    appMenu_->addAction(icons::themed(QStringLiteral("edit")),
                        tr("Edit Selected Bookmark…"), this, &MainWindow::onEditBookmark);
    appMenu_->addAction(icons::themed(QStringLiteral("download")),
                        tr("Import Bookmarks…"), this, &MainWindow::onImportBookmarks);
    appMenu_->addAction(icons::themed(QStringLiteral("upload")),
                        tr("Export Bookmarks…"), this, &MainWindow::onExportBookmarks);
    appMenu_->addSeparator();
    appMenu_->addAction(showHiddenAct_);
    appMenu_->addAction(toggleSidebarAct_);
    appMenu_->addAction(toggleLocalPaneAct_);
    appMenu_->addAction(toggleTransfersAct_);
    appMenu_->addSeparator();

    QMenu* themeMenu = appMenu_->addMenu(tr("Theme"));
    themeActionGroup_ = new QActionGroup(this);
    themeActionGroup_->setExclusive(true);

    themeSystemAct_ = themeMenu->addAction(tr("Automatic (System)"));
    themeSystemAct_->setCheckable(true);
    themeActionGroup_->addAction(themeSystemAct_);

    themeLightAct_ = themeMenu->addAction(tr("Light"));
    themeLightAct_->setCheckable(true);
    themeActionGroup_->addAction(themeLightAct_);

    themeDarkAct_ = themeMenu->addAction(tr("Dark"));
    themeDarkAct_->setCheckable(true);
    themeActionGroup_->addAction(themeDarkAct_);

    connect(themeSystemAct_, &QAction::triggered, this, []() {
        ThemeManager::instance().setThemeMode(ThemeMode::System);
        Config::instance().setValue(ConfigKeys::ThemeMode, static_cast<int>(ThemeMode::System));
    });
    connect(themeLightAct_, &QAction::triggered, this, []() {
        ThemeManager::instance().setThemeMode(ThemeMode::Light);
        Config::instance().setValue(ConfigKeys::ThemeMode, static_cast<int>(ThemeMode::Light));
    });
    connect(themeDarkAct_, &QAction::triggered, this, []() {
        ThemeManager::instance().setThemeMode(ThemeMode::Dark);
        Config::instance().setValue(ConfigKeys::ThemeMode, static_cast<int>(ThemeMode::Dark));
    });
    syncThemeMenuChecks();

    appMenu_->addAction(settingsAct_);
    appMenu_->addSeparator();
    appMenu_->addAction(aboutAct_);
    appMenu_->addAction(quitAct_);
}

QToolButton* MainWindow::createAppMenuButton(QWidget* parent) {
    auto* btn = new QToolButton(parent);
    btn->setObjectName(QStringLiteral("iconBtn"));
    btn->setIcon(icons::themed(QStringLiteral("menu")));
    btn->setIconSize(QSize(16, 16));
    btn->setToolTip(tr("Menu"));
    btn->setMenu(appMenu_);
    btn->setPopupMode(QToolButton::InstantPopup);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
}

void MainWindow::setupUi() {
    // Fallback toolbar shown only when System title bar mode is active.
    fallbackToolbar_ = addToolBar(tr("Header"));
    fallbackToolbar_->setObjectName(QStringLiteral("HeaderToolBar"));
    fallbackToolbar_->setMovable(false);
    fallbackToolbar_->setFloatable(false);
    fallbackToolbar_->setIconSize(QSize(15, 15));

    auto addTbBtn = [this](QAction* act, Qt::ToolButtonStyle style, const QString& objName = {}) {
        auto* b = new QToolButton(fallbackToolbar_);
        b->setDefaultAction(act);
        b->setToolButtonStyle(style);
        b->setIconSize(QSize(15, 15));
        b->setFocusPolicy(Qt::NoFocus);
        if (!objName.isEmpty())
            b->setObjectName(objName);
        fallbackToolbar_->addWidget(b);
    };

    addTbBtn(toggleSidebarAct_, Qt::ToolButtonIconOnly, QStringLiteral("iconBtn"));
    fallbackToolbar_->addSeparator();
    addTbBtn(connectPrimaryAct_, Qt::ToolButtonTextBesideIcon, QStringLiteral("primaryToolBtn"));
    addTbBtn(toggleLocalPaneAct_, Qt::ToolButtonTextBesideIcon);
    addTbBtn(refreshAct_, Qt::ToolButtonIconOnly, QStringLiteral("iconBtn"));

    auto* spacer = new QWidget(fallbackToolbar_);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    fallbackToolbar_->addWidget(spacer);

    addTbBtn(settingsAct_, Qt::ToolButtonIconOnly, QStringLiteral("iconBtn"));
    fallbackToolbar_->addWidget(createAppMenuButton(fallbackToolbar_));

    // Central workspace
    auto* root = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    workspaceSplitter_ = new QSplitter(Qt::Horizontal, root);
    workspaceSplitter_->setChildrenCollapsible(false);

    bookmarkSidebar_ = new BookmarkSidebar(workspaceSplitter_);
    workspaceSplitter_->addWidget(bookmarkSidebar_);

    contentSplitter_ = new QSplitter(Qt::Vertical, workspaceSplitter_);
    contentSplitter_->setChildrenCollapsible(false);

    // Dual/single browser area with breathing room around the card surfaces
    auto* browserContainer = new QWidget(contentSplitter_);
    auto* browserContainerLayout = new QVBoxLayout(browserContainer);
    browserContainerLayout->setContentsMargins(8, 6, 8, 6);
    browserContainerLayout->setSpacing(0);

    browserSplitter_ = new QSplitter(Qt::Horizontal, browserContainer);
    browserSplitter_->setChildrenCollapsible(false);

    localPane_ = new FileBrowserPane(FileBrowserPane::Local, browserSplitter_);
    remoteTabs_ = new RemoteSessionTabs(browserSplitter_);

    browserSplitter_->addWidget(localPane_);
    browserSplitter_->addWidget(remoteTabs_);
    browserSplitter_->setStretchFactor(0, 1);
    browserSplitter_->setStretchFactor(1, 1);
    browserSplitter_->setSizes({520, 560});
    browserContainerLayout->addWidget(browserSplitter_);

    transferQueue_ = new TransferQueueWidget(contentSplitter_);
    transferQueue_->setMinimumHeight(140);
    transferQueue_->hide();

    contentSplitter_->addWidget(browserContainer);
    contentSplitter_->addWidget(transferQueue_);
    contentSplitter_->setStretchFactor(0, 4);
    contentSplitter_->setStretchFactor(1, 1);

    workspaceSplitter_->addWidget(contentSplitter_);
    workspaceSplitter_->setStretchFactor(0, 0);
    workspaceSplitter_->setStretchFactor(1, 1);
    workspaceSplitter_->setSizes({savedSidebarWidth_, 1080});

    statusBar_ = new StatusTransferBar(root);

    rootLayout->addWidget(workspaceSplitter_, 1);
    rootLayout->addWidget(statusBar_);

    setCentralWidget(root);
}

void MainWindow::applyChrome() {
    const TitleBarMode mode = titleBarOverride_.value_or(Config::instance().titleBarMode());
    const TitleBarDecision d = decideTitleBar(mode);
    WindowChrome::setIntegratedTitleBars(d.integrated);

    if (qEnvironmentVariableIsSet("COVE_DEBUG_THEME"))
        std::fprintf(stderr, "cove: title bar: %s\n", qPrintable(d.reason));

    const bool wasVisible = isVisible();
    const bool maximized = isMaximized();
    const bool frameless = windowFlags() & Qt::FramelessWindowHint;

    if (d.integrated) {
        if (!titleBar_) {
            titleBar_ = new TitleBar(this);
            titleBar_->addAction(toggleSidebarAct_, Qt::ToolButtonIconOnly, QStringLiteral("iconBtn"));
            titleBar_->addSeparator();
            titleBar_->addAction(connectPrimaryAct_, Qt::ToolButtonTextBesideIcon, QStringLiteral("primaryToolBtn"));
            titleBar_->addAction(toggleLocalPaneAct_, Qt::ToolButtonTextBesideIcon);
            titleBar_->addAction(refreshAct_, Qt::ToolButtonIconOnly, QStringLiteral("iconBtn"));

            titleBar_->addRightAction(settingsAct_, Qt::ToolButtonIconOnly, QStringLiteral("iconBtn"));
            titleBar_->addRightWidget(createAppMenuButton(titleBar_));
            setMenuWidget(titleBar_);
        }
        fallbackToolbar_->hide();
    } else {
        if (titleBar_) {
            setMenuWidget(nullptr);
            titleBar_ = nullptr;
        }
        fallbackToolbar_->show();
    }

    chrome_->setActive(d.integrated);
    setContentsMargins(d.integrated && !maximized ? QMargins(1, 1, 1, 1) : QMargins());

    if (frameless != d.integrated) {
        setWindowFlag(Qt::FramelessWindowHint, d.integrated);
        if (wasVisible)
            maximized ? showMaximized() : show();
    }
}

void MainWindow::paintEvent(QPaintEvent* event) {
    QMainWindow::paintEvent(event);
    if (chrome_ && chrome_->isActive())
        WindowChrome::paintOutline(this);
}

void MainWindow::changeEvent(QEvent* event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && chrome_ && chrome_->isActive()) {
        const bool full = windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen);
        setContentsMargins(full ? QMargins() : QMargins(1, 1, 1, 1));
    }
}

void MainWindow::setupConnections() {
    // Bookmarks
    connect(bookmarkSidebar_, &BookmarkSidebar::bookmarkActivated,
            this, &MainWindow::onBookmarkActivated);

    // Local pane events
    connect(localPane_, &FileBrowserPane::pathChanged, this, [this](const QString& path) {
        statusBar_->showMessage(tr("Local: %1").arg(path), 3000);
        scheduleSessionSave();
    });
    connect(localPane_, &FileBrowserPane::bookmarkFolderRequested,
            this, &MainWindow::onBookmarkLocalFolder);

    connect(localPane_, &FileBrowserPane::downloadItemsRequested,
            this, [this](const QList<FileItem>& items, const QString& localDir) {
                FileBrowserPane* remote = remoteTabs_->activeRemotePane();
                if (!remote || !remote->handler()) {
                    Dialogs::warning(this, tr("Transfer Error"), tr("No active server connection."));
                    return;
                }
                remote->downloadItemsTo(items, localDir);
            });

    connect(localPane_, &FileBrowserPane::uploadSelectedRequested,
            this, [this](const QStringList& localPaths) {
                FileBrowserPane* remote = remoteTabs_->activeRemotePane();
                auto handler = remote ? remote->handler() : nullptr;
                if (!handler) {
                    Dialogs::warning(this, tr("Upload Error"), tr("Connect to a server first."));
                    return;
                }
                QString remoteDir = remote->currentPath();
                if (remoteDir.isEmpty())
                    remoteDir = QStringLiteral("/");
                for (const QString& localPath : localPaths) {
                    const QString fileName = QFileInfo(localPath).fileName();
                    const QString remotePath = remoteDir.endsWith(QLatin1Char('/'))
                        ? (remoteDir + fileName)
                        : (remoteDir + QLatin1Char('/') + fileName);
                    if (QFileInfo(localPath).isDir())
                        remote->uploadDirectoryRecursive(localPath, remotePath);
                    else
                        TransferManager::instance().queueUpload(handler, localPath, remotePath);
                }
            });

    // Remote multi-tab events
    connect(remoteTabs_, &RemoteSessionTabs::activeSessionChanged,
            this, [this](const ConnectionId&) {
                updateConnectionUi();
                scheduleSessionSave();
            });

    connect(remoteTabs_, &RemoteSessionTabs::pathChanged, this, [this](const QString& path) {
        statusBar_->showMessage(tr("Remote: %1").arg(path), 3000);
        scheduleSessionSave();
    });

    connect(remoteTabs_, &RemoteSessionTabs::statusMessage, this, [this](const QString& msg) {
        statusBar_->showMessage(msg, 5000);
    });

    connect(remoteTabs_, &RemoteSessionTabs::uploadRequested,
            this, [this](const QStringList& localPaths, const QString& remoteDir) {
                FileBrowserPane* remote = remoteTabs_->activeRemotePane();
                auto handler = remote ? remote->handler() : nullptr;
                if (!handler) {
                    Dialogs::warning(this, tr("Transfer Error"), tr("No active server connection."));
                    return;
                }
                for (const QString& localPath : localPaths) {
                    const QString fileName = QFileInfo(localPath).fileName();
                    const QString remotePath = remoteDir.endsWith(QLatin1Char('/'))
                        ? (remoteDir + fileName)
                        : (remoteDir + QLatin1Char('/') + fileName);
                    if (QFileInfo(localPath).isDir())
                        remote->uploadDirectoryRecursive(localPath, remotePath);
                    else
                        TransferManager::instance().queueUpload(handler, localPath, remotePath);
                }
            });

    connect(remoteTabs_, &RemoteSessionTabs::downloadSelectedRequested,
            this, [this](const QList<FileItem>& items) {
                FileBrowserPane* remote = remoteTabs_->activeRemotePane();
                if (!remote)
                    return;
                QString destDir = localPane_->currentPath();
                if (destDir.isEmpty()) {
                    destDir = QFileDialog::getExistingDirectory(this, tr("Select Download Location"), QDir::homePath());
                }
                if (!destDir.isEmpty())
                    remote->downloadItemsTo(items, destDir);
            });

    connect(remoteTabs_, &RemoteSessionTabs::quickConnectRequested,
            this, &MainWindow::onConnectWithParams);
    connect(remoteTabs_, &RemoteSessionTabs::fullConnectionDialogRequested,
            this, &MainWindow::onConnect);
    connect(remoteTabs_, &RemoteSessionTabs::bookmarkConnectRequested,
            this, &MainWindow::onBookmarkConnect);
    connect(remoteTabs_, &RemoteSessionTabs::newBookmarkRequested,
            this, &MainWindow::onNewBookmark);
    connect(remoteTabs_, &RemoteSessionTabs::importBookmarksRequested,
            this, &MainWindow::onImportBookmarks);

    // Transfer drawer & bottom status pill
    connect(statusBar_, &StatusTransferBar::toggleDrawerRequested, this, [this]() {
        toggleTransfersAct_->toggle();
    });
    connect(transferQueue_, &TransferQueueWidget::collapseRequested, this, [this]() {
        toggleTransfersAct_->setChecked(false);
    });
    connect(transferQueue_, &TransferQueueWidget::summaryChanged,
            statusBar_, &StatusTransferBar::setTransferSummary);

    connect(&TransferManager::instance(), &TransferManager::transferAdded,
            this, [this](const TransferItem&) {
                if (Config::instance().autoOpenTransferDrawer() && !transferQueue_->isVisible())
                    toggleTransfersAct_->setChecked(true);
            });

    // ConnectionManager lifecycle
    connect(&ConnectionManager::instance(), &ConnectionManager::connectionEstablished,
            this, [this](const ConnectionId& id) {
                remoteTabs_->openSession(id);
                if (auto conn = ConnectionManager::instance().getConnection(id))
                    statusBar_->showMessage(tr("Connected to %1").arg(conn->displayName()), 4000);
                updateConnectionUi();
                scheduleSessionSave();
            });

    connect(&ConnectionManager::instance(), &ConnectionManager::connectionClosed,
            this, [this](const ConnectionId& id) {
                remoteTabs_->closeSession(id);
                statusBar_->showMessage(tr("Disconnected"), 3000);
                updateConnectionUi();
                scheduleSessionSave();
            });

    // Theme changes
    connect(&ThemeManager::instance(), &ThemeManager::themeModeChanged,
            this, [this](ThemeMode) { syncThemeMenuChecks(); });
}

void MainWindow::syncThemeMenuChecks() {
    const ThemeMode m = ThemeManager::instance().themeMode();
    if (themeSystemAct_)
        themeSystemAct_->setChecked(m == ThemeMode::System);
    if (themeLightAct_)
        themeLightAct_->setChecked(m == ThemeMode::Light);
    if (themeDarkAct_)
        themeDarkAct_->setChecked(m == ThemeMode::Dark);
}

void MainWindow::updateConnectionUi() {
    const auto activeConns = ConnectionManager::instance().activeConnections();
    const bool hasActiveTabSession = remoteTabs_->hasActiveSession();

    localPane_->setRemoteConnected(hasActiveTabSession);
    disconnectAct_->setEnabled(hasActiveTabSession);
    bookmarkSidebar_->setActiveConnections(activeConns);

    QString activeHost;
    if (const ConnectionId id = remoteTabs_->activeConnectionId(); !id.isNull()) {
        if (auto c = ConnectionManager::instance().getConnection(id))
            activeHost = c->displayName();
    }
    statusBar_->setConnectionSummary(static_cast<int>(activeConns.size()), activeHost);
}

void MainWindow::onToggleSidebar(bool visible) {
    if (!visible && bookmarkSidebar_->isVisible() && bookmarkSidebar_->width() > 80)
        savedSidebarWidth_ = bookmarkSidebar_->width();

    bookmarkSidebar_->setVisible(visible);
    if (visible) {
        const int total = std::max(width(), 960);
        workspaceSplitter_->setSizes({savedSidebarWidth_, std::max(400, total - savedSidebarWidth_)});
    }
    Config::instance().setSidebarVisible(visible);
}

void MainWindow::onToggleLocalPane(bool visible) {
    localPane_->setVisible(visible);
    Config::instance().setLocalPaneVisible(visible);
}

void MainWindow::setTransferDrawerExpanded(bool expanded) {
    if (toggleTransfersAct_)
        toggleTransfersAct_->setChecked(expanded);
}

void MainWindow::onToggleTransferDrawer(bool expanded) {
    if (!expanded && transferQueue_->isVisible() && transferQueue_->height() > 80)
        savedDrawerHeight_ = transferQueue_->height();

    transferQueue_->setVisible(expanded);
    statusBar_->setDrawerExpanded(expanded);
    if (expanded) {
        const int totalH = std::max(contentSplitter_->height(), 500);
        contentSplitter_->setSizes({std::max(260, totalH - savedDrawerHeight_), savedDrawerHeight_});
    }
    Config::instance().setTransferDrawerExpanded(expanded);
}

void MainWindow::loadSettings() {
    Config& config = Config::instance();

    const QByteArray geometry = config.windowGeometry();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);

    const QByteArray wsState = config.workspaceSplitterState();
    if (!wsState.isEmpty())
        workspaceSplitter_->restoreState(wsState);

    const QByteArray brState = config.browserSplitterState();
    if (!brState.isEmpty())
        browserSplitter_->restoreState(brState);

    const QByteArray contentState = config.splitterState();
    if (!contentState.isEmpty())
        contentSplitter_->restoreState(contentState);

    const bool showSidebar = config.sidebarVisible();
    toggleSidebarAct_->setChecked(showSidebar);
    bookmarkSidebar_->setVisible(showSidebar);

    const bool showLocal = config.localPaneVisible();
    toggleLocalPaneAct_->setChecked(showLocal);
    localPane_->setVisible(showLocal);

    const bool showDrawer = config.transferDrawerExpanded();
    toggleTransfersAct_->setChecked(showDrawer);
    transferQueue_->setVisible(showDrawer);
    statusBar_->setDrawerExpanded(showDrawer);

    SessionStore::instance().load();

    QString initialLocal = config.defaultLocalDirectory();
    if (config.restoreLastSession()) {
        const QString savedLocal = SessionStore::instance().localPath();
        if (!savedLocal.isEmpty() && QDir(savedLocal).exists()) {
            initialLocal = savedLocal;
        }
    }
    if (initialLocal.isEmpty() || !QDir(initialLocal).exists()) {
        initialLocal = QDir::homePath();
    }
    localPane_->setCurrentPath(initialLocal);
    const bool hidden = config.showHiddenFiles();
    showHiddenAct_->setChecked(hidden);
    localPane_->setShowHidden(hidden);
    remoteTabs_->setShowHidden(hidden);

    // Restoring the saved folder is not a change worth writing back.
    sessionSaveTimer_->stop();

    // Apply transfer limits from config
    TransferManager::instance().setMaxConcurrentTransfers(config.maxConcurrentTransfers());
    TransferManager::instance().setBandwidthLimit(
        config.bandwidthLimitEnabled() ? config.bandwidthLimit() : 0);
}

void MainWindow::scheduleSessionSave() {
    if (sessionFinalized_ || !sessionSaveTimer_)
        return;
    sessionSaveTimer_->start();
}

void MainWindow::saveSessionState() {
    // Once the window has closed, tabs are being torn down; a later save would
    // record an empty tab list. A restore in progress only has some tabs open.
    if (sessionFinalized_ || restoringSession_)
        return;
    if (sessionSaveTimer_)
        sessionSaveTimer_->stop();

    SessionStore& store = SessionStore::instance();
    if (localPane_) {
        store.setLocalPath(localPane_->currentPath());
    }

    QList<SavedTab> savedTabs;
    int activeIdx = -1;
    if (remoteTabs_) {
        for (const auto& tab : remoteTabs_->openTabs()) {
            auto conn = ConnectionManager::instance().getConnection(tab.connectionId);
            if (!conn)
                continue;
            const QString path = tab.currentPath.isEmpty() ? conn->currentPath() : tab.currentPath;
            store.rememberRemotePath(conn->bookmarkId(), SessionStore::endpointKey(*conn), path);
            if (!conn->bookmarkId().isNull()) {
                if (tab.active)
                    activeIdx = savedTabs.size();
                savedTabs.append(SavedTab{conn->bookmarkId(), path});
            }
        }
    }
    store.setOpenTabs(savedTabs, activeIdx);
    store.save();
}

void MainWindow::restoreLastSession() {
    if (!Config::instance().restoreLastSession())
        return;

    const QList<SavedTab> tabs = SessionStore::instance().openTabs();
    if (tabs.isEmpty())
        return;

    const int activeIdx = SessionStore::instance().activeTabIndex();
    QPointer<MainWindow> self(this);

    // Hold off autosaves until every saved tab has had its chance to reopen,
    // so a half-restored tab list never replaces the saved one.
    restoringSession_ = true;

    QTimer::singleShot(100, this, [self, tabs, activeIdx]() {
        if (!self)
            return;

        QList<ConnectionId> openedIds;
        int failedCount = 0;
        const int restoreTimeout = std::min(Config::instance().connectionTimeout(), 10);

        for (const SavedTab& tab : tabs) {
            auto bmOpt = BookmarkManager::instance().findById(tab.bookmarkId);
            if (!bmOpt)
                continue;

            const Bookmark& bm = *bmOpt;
            if (bm.isLocalFolder())
                continue;
            // S3 bookmarks without a stored secret key have nothing to prompt for here.
            if (bm.protocol() == Protocol::S3 &&
                !bm.savePassword() &&
                bm.s3SecretKey().isEmpty()) {
                continue;
            }

            const QString targetPath = !tab.remotePath.isEmpty()
                ? tab.remotePath
                : SessionStore::instance().lastRemotePath(bm.id(), SessionStore::endpointKey(bm));

            // A tab whose bookmark does not store its password is reopened by
            // asking for it; cancelling simply leaves that tab closed.
            QString password;
            if (needsPasswordPrompt(bm)) {
                const bool accepted = self->promptForBookmarkPassword(bm, password);
                if (!self)
                    return;
                if (!accepted)
                    continue;
            }

            auto res = ConnectionManager::instance().connectBookmark(
                bm, password, targetPath, restoreTimeout);
            if (res) {
                openedIds.append(res.value());
            } else {
                ++failedCount;
            }
        }

        if (!openedIds.isEmpty() && self->remoteTabs_) {
            const int targetIdx = (activeIdx >= 0 && activeIdx < openedIds.size())
                ? activeIdx
                : (openedIds.size() - 1);
            self->remoteTabs_->setActiveSession(openedIds[targetIdx]);
        }

        if (failedCount > 0 && self->statusBar_) {
            self->statusBar_->showMessage(
                tr("Could not reconnect %n saved session(s).", nullptr, failedCount), 5000);
        }

        self->restoringSession_ = false;
        self->scheduleSessionSave();
    });
}

void MainWindow::saveSettings() {
    Config& config = Config::instance();
    if (!config.saveWindowState())
        return;

    config.setWindowGeometry(saveGeometry());
    config.setWorkspaceSplitterState(workspaceSplitter_->saveState());
    config.setBrowserSplitterState(browserSplitter_->saveState());
    config.setSplitterState(contentSplitter_->saveState());
    config.setSidebarVisible(toggleSidebarAct_->isChecked());
    config.setLocalPaneVisible(toggleLocalPaneAct_->isChecked());
    config.setTransferDrawerExpanded(toggleTransfersAct_->isChecked());
    config.save();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    // Capture the session while the tabs are still open, then freeze it so the
    // disconnects below (and the destructor) cannot overwrite it.
    saveSessionState();
    sessionFinalized_ = true;
    saveSettings();
    TransferManager::instance().cancelAll();
    ConnectionManager::instance().disconnectAll();
    event->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* event) {
    const QMimeData* mimeData = event->mimeData();
    if (mimeData->hasUrls()) {
        for (const QUrl& url : mimeData->urls()) {
            if (url.isLocalFile()) {
                const QFileInfo fi(url.toLocalFile());
                localPane_->setCurrentPath(fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath());
                if (!localPane_->isVisible())
                    toggleLocalPaneAct_->setChecked(true);
                break;
            }
        }
    }
}

bool MainWindow::connectInternal(const ConnectionParams& params, const QString& preferredRemotePath) {
    ConnectionParams effective = params;
    const auto& cfg = Config::instance();
    if (effective.timeout <= 0)
        effective.timeout = cfg.connectionTimeout();
    effective.passiveMode = cfg.ftpPassiveMode();
    effective.verifyHostKey = cfg.verifyHostKeys();

    QString targetPath = preferredRemotePath;
    if (targetPath.isEmpty() && effective.remotePath.isEmpty() && cfg.restoreLastSession()) {
        targetPath = SessionStore::instance().lastRemotePath(
            effective.bookmarkId, SessionStore::endpointKey(effective));
    }

    auto result = ConnectionManager::instance().connect(effective, targetPath);
    if (!result) {
        Dialogs::critical(this, tr("Connection Error"), result.error().message);
        return false;
    }
    return true;
}

void MainWindow::onConnect() {
    ConnectionDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    ConnectionParams params = dialog.connectionParams();
    if (dialog.saveAsBookmark()) {
        const Bookmark bm = dialog.toBookmark();
        BookmarkManager::instance().addBookmark(bm);
        params.bookmarkId = bm.id();
        params.label = bm.name().trimmed();
    }

    connectInternal(params);
}

void MainWindow::onConnectWithParams(const ConnectionParams& params, bool openDialog) {
    if (openDialog) {
        ConnectionDialog dialog(this);
        dialog.setConnectionParams(params);
        if (dialog.exec() != QDialog::Accepted)
            return;
        ConnectionParams updated = dialog.connectionParams();
        if (dialog.saveAsBookmark()) {
            const Bookmark bm = dialog.toBookmark();
            BookmarkManager::instance().addBookmark(bm);
            updated.bookmarkId = bm.id();
            updated.label = bm.name().trimmed();
        }
        connectInternal(updated);
    } else {
        connectInternal(params);
    }
}

void MainWindow::connectUrl(const QString& url) {
    ConnectionParams params;
    bool needsDialog = true;
    if (QuickConnectHub::parseUrl(url, params, needsDialog)) {
        onConnectWithParams(params, needsDialog);
    } else {
        Dialogs::warning(this, tr("Invalid URL"),
                         tr("Could not parse connection URL: \"%1\"").arg(url));
    }
}

void MainWindow::connectBookmarkByName(const QString& name) {
    auto bm = BookmarkManager::instance().findByName(name);
    if (bm) {
        onBookmarkConnect(*bm);
    } else {
        Dialogs::warning(this, tr("Bookmark Not Found"),
                         tr("No bookmark named \"%1\" was found.").arg(name));
    }
}

void MainWindow::onDisconnectActive() {
    const ConnectionId id = remoteTabs_->activeConnectionId();
    if (!id.isNull()) {
        if (FileBrowserPane* pane = remoteTabs_->activeRemotePane()) {
            if (auto conn = ConnectionManager::instance().getConnection(id)) {
                const QString path = pane->currentPath().isEmpty()
                    ? conn->currentPath()
                    : pane->currentPath();
                SessionStore::instance().rememberRemotePath(
                    conn->bookmarkId(), SessionStore::endpointKey(*conn), path);
                SessionStore::instance().save();
            }
        }
        ConnectionManager::instance().disconnect(id);
    }
}

void MainWindow::onNewBookmark() {
    BookmarkDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted)
        BookmarkManager::instance().addBookmark(dialog.bookmark());
}

void MainWindow::onEditBookmark() {
    const QModelIndex index = bookmarkSidebar_->currentIndex();
    if (!index.isValid())
        return;

    auto bookmark = bookmarkSidebar_->bookmarkAt(index);
    if (!bookmark)
        return;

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

void MainWindow::onImportBookmarks() {
    const QString filePath = QFileDialog::getOpenFileName(
        this, tr("Import Bookmarks"), QString(),
        tr("JSON Files (*.json);;FileZilla (sitemanager.xml);;All Files (*)"));
    if (filePath.isEmpty())
        return;

    Result<void> result;
    if (filePath.endsWith(QLatin1String(".xml"), Qt::CaseInsensitive))
        result = BookmarkManager::instance().importFromFileZilla(filePath);
    else
        result = BookmarkManager::instance().importFromJson(filePath);

    if (!result)
        Dialogs::warning(this, tr("Import Error"), result.error().message);
    else
        statusBar_->showMessage(tr("Bookmarks imported."), 4000);
}

void MainWindow::onExportBookmarks() {
    const QString filePath = QFileDialog::getSaveFileName(
        this, tr("Export Bookmarks"), QStringLiteral("cove-bookmarks.json"),
        tr("JSON Files (*.json)"));
    if (filePath.isEmpty())
        return;

    auto result = BookmarkManager::instance().exportToJson(filePath);
    if (!result)
        Dialogs::warning(this, tr("Export Error"), result.error().message);
    else
        statusBar_->showMessage(tr("Bookmarks exported."), 4000);
}

void MainWindow::onShowPreferences() {
    SettingsDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted)
        return;

    Config& cfg = Config::instance();
    const TitleBarMode activeBefore = titleBarOverride_.value_or(cfg.titleBarMode());
    const bool oldFollowSymlinks = cfg.followSymlinks();

    const ThemeMode newTheme = dlg.selectedThemeMode();
    cfg.setValue(ConfigKeys::ThemeMode, static_cast<int>(newTheme));
    ThemeManager::instance().setThemeMode(newTheme);

    const TitleBarMode newTitleBar = dlg.selectedTitleBarMode();
    cfg.setTitleBarMode(newTitleBar);
    if (titleBarOverride_.has_value())
        titleBarOverride_.reset();

    cfg.setSaveWindowState(dlg.saveWindowState());
    cfg.setRestoreLastSession(dlg.restoreLastSession());
    cfg.setAutoOpenTransferDrawer(dlg.autoOpenTransferDrawer());

    cfg.setShowHiddenFiles(dlg.showHiddenFiles());
    showHiddenAct_->setChecked(dlg.showHiddenFiles());
    cfg.setFollowSymlinks(dlg.followSymlinks());

    cfg.setConfirmDelete(dlg.confirmDelete());
    cfg.setConfirmOverwrite(dlg.confirmOverwrite());
    if (!dlg.defaultLocalDirectory().isEmpty())
        cfg.setDefaultLocalDirectory(dlg.defaultLocalDirectory());

    cfg.setMaxConcurrentTransfers(dlg.maxConcurrentTransfers());
    cfg.setTransferBufferSize(dlg.transferBufferSize());
    cfg.setBandwidthLimitEnabled(dlg.bandwidthLimitEnabled());
    cfg.setBandwidthLimit(dlg.bandwidthLimitBytesPerSec());
    cfg.setPreserveTimestamps(dlg.preserveTimestamps());
    cfg.setPreservePermissions(dlg.preservePermissions());
    cfg.setAutoClearCompleted(dlg.autoClearCompleted());

    cfg.setConnectionTimeout(dlg.connectionTimeout());
    cfg.setFtpPassiveMode(dlg.ftpPassiveMode());
    cfg.setVerifyHostKeys(dlg.verifyHostKeys());
    cfg.setDefaultSshKeyPath(dlg.defaultSshKeyPath());
    cfg.save();

    TransferManager::instance().setMaxConcurrentTransfers(dlg.maxConcurrentTransfers());
    TransferManager::instance().setBandwidthLimit(
        dlg.bandwidthLimitEnabled() ? dlg.bandwidthLimitBytesPerSec() : 0);

    if (dlg.followSymlinks() != oldFollowSymlinks && remoteTabs_)
        remoteTabs_->refreshActive();

    if (newTitleBar != activeBefore)
        applyChrome();

    statusBar_->showMessage(tr("Settings saved."), 4000);
}

void MainWindow::onAbout() {
    AboutDialog dlg(this);
    dlg.exec();
}

void MainWindow::onBookmarkActivated(const QModelIndex& index) {
    auto bookmark = bookmarkSidebar_->bookmarkAt(index);
    if (bookmark)
        onBookmarkConnect(*bookmark);
}

void MainWindow::onBookmarkLocalFolder(const QString& path) {
    const QString folder = Bookmark::normalizeLocalPath(path);
    if (folder.isEmpty() || !QDir(folder).exists()) {
        statusBar_->showMessage(tr("That folder no longer exists, so it was not bookmarked."), 4000);
        return;
    }

    BookmarkManager& manager = BookmarkManager::instance();
    if (const auto existing = manager.findLocalFolder(folder)) {
        bookmarkSidebar_->selectBookmark(existing->id());
        statusBar_->showMessage(tr("\"%1\" is already bookmarked.").arg(existing->displayName()), 4000);
        return;
    }

    const Bookmark bookmark = Bookmark::localFolder(folder);
    const auto result = manager.addBookmark(bookmark);
    if (!result) {
        Dialogs::warning(this, tr("Bookmark Error"), result.error().message);
        return;
    }

    bookmarkSidebar_->selectBookmark(bookmark.id());
    statusBar_->showMessage(tr("Bookmarked local folder \"%1\".").arg(bookmark.displayName()), 4000);
}

void MainWindow::openLocalFolderBookmark(const Bookmark& bookmark) {
    const QString folder = bookmark.localPath();
    if (folder.isEmpty() || !QDir(folder).exists()) {
        Dialogs::warning(this, tr("Folder Not Found"),
                         tr("The bookmarked folder \"%1\" does not exist or is not available right now.")
                             .arg(QDir::toNativeSeparators(folder)));
        return;
    }

    BookmarkManager::instance().updateLastUsed(bookmark.id());
    if (!toggleLocalPaneAct_->isChecked())
        toggleLocalPaneAct_->setChecked(true);
    localPane_->setCurrentPath(folder);
}

bool MainWindow::promptForBookmarkPassword(const Bookmark& bookmark, QString& password) {
    bool ok = false;
    const QString prompt = bookmark.username().isEmpty()
        ? tr("Password for %1:").arg(bookmark.host())
        : tr("Password for %1@%2:").arg(bookmark.username(), bookmark.host());
    // Name the bookmark in the title so a prompt that appears at launch is
    // recognisable without having clicked anything.
    const QString title = bookmark.name().trimmed().isEmpty()
        ? tr("Authentication Required")
        : tr("Authentication Required — %1").arg(bookmark.name().trimmed());
    password = Dialogs::getPassword(this, title, prompt, &ok);
    return ok;
}

void MainWindow::onBookmarkConnect(const Bookmark& bookmark) {
    if (bookmark.isLocalFolder()) {
        openLocalFolderBookmark(bookmark);
        return;
    }

    BookmarkManager::instance().updateLastUsed(bookmark.id());

    QString password;
    if (needsPasswordPrompt(bookmark) && !promptForBookmarkPassword(bookmark, password))
        return;

    QString rememberedPath;
    if (Config::instance().restoreLastSession()) {
        rememberedPath = SessionStore::instance().lastRemotePath(
            bookmark.id(), SessionStore::endpointKey(bookmark));
    }

    auto result = ConnectionManager::instance().connectBookmark(bookmark, password, rememberedPath);
    if (!result) {
        Dialogs::critical(this, tr("Connection Error"), result.error().message);
        return;
    }

    if (!bookmark.localPath().isEmpty() && QDir(bookmark.localPath()).exists()) {
        localPane_->setCurrentPath(bookmark.localPath());
    }
}

} // namespace cove
