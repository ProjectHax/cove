#pragma once

#include "core/Types.hpp"
#include "core/models/Bookmark.hpp"
#include "core/models/Connection.hpp"
#include "core/models/FileItem.hpp"

#include <QMainWindow>
#include <optional>

class QAction;
class QActionGroup;
class QMenu;
class QSplitter;
class QTimer;
class QToolBar;
class QToolButton;

namespace cove {

class BookmarkSidebar;
class FileBrowserPane;
class RemoteSessionTabs;
class StatusTransferBar;
class TitleBar;
class TransferQueueWidget;
class WindowChrome;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(std::optional<TitleBarMode> titleBarOverride = std::nullopt,
                        QWidget* parent = nullptr);
    ~MainWindow() override;

    void connectUrl(const QString& url);
    void connectBookmarkByName(const QString& name);
    void restoreLastSession();
    void setTransferDrawerExpanded(bool expanded);
    [[nodiscard]] QMenu* appMenu() const { return appMenu_; }
    [[nodiscard]] RemoteSessionTabs* remoteTabs() const { return remoteTabs_; }
    [[nodiscard]] FileBrowserPane* localPane() const { return localPane_; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private Q_SLOTS:
    void onConnect();
    void onConnectWithParams(const ConnectionParams& params, bool openDialog);
    void onDisconnectActive();
    void onNewBookmark();
    void onEditBookmark();
    void onImportBookmarks();
    void onExportBookmarks();
    void onShowPreferences();
    void onAbout();

    void onBookmarkActivated(const QModelIndex& index);
    void onBookmarkConnect(const Bookmark& bookmark);
    void onBookmarkLocalFolder(const QString& path);
    void onToggleSidebar(bool visible);
    void onToggleLocalPane(bool visible);
    void onToggleTransferDrawer(bool expanded);

private:
    void setupActions();
    void setupUi();
    void setupConnections();
    void applyChrome();
    void loadSettings();
    void saveSettings();
    void updateConnectionUi();
    void syncThemeMenuChecks();
    QToolButton* createAppMenuButton(QWidget* parent);
    bool connectInternal(const ConnectionParams& params, const QString& preferredRemotePath = {});
    void saveSessionState();
    void scheduleSessionSave();
    void openLocalFolderBookmark(const Bookmark& bookmark);
    // Asks for the password of a bookmark that does not store one. Returns
    // false if the user cancelled.
    bool promptForBookmarkPassword(const Bookmark& bookmark, QString& password);

    std::optional<TitleBarMode> titleBarOverride_;
    WindowChrome* chrome_ = nullptr;
    TitleBar* titleBar_ = nullptr;
    QToolBar* fallbackToolbar_ = nullptr;
    QMenu* appMenu_ = nullptr;
    QActionGroup* themeActionGroup_ = nullptr;
    QAction* themeSystemAct_ = nullptr;
    QAction* themeLightAct_ = nullptr;
    QAction* themeDarkAct_ = nullptr;

    // Window-scoped actions (shortcuts work in both Integrated and System chrome)
    QAction* toggleSidebarAct_ = nullptr;
    QAction* connectAct_ = nullptr;
    QAction* connectPrimaryAct_ = nullptr;
    QAction* newTabAct_ = nullptr;
    QAction* closeTabAct_ = nullptr;
    QAction* disconnectAct_ = nullptr;
    QAction* toggleLocalPaneAct_ = nullptr;
    QAction* toggleTransfersAct_ = nullptr;
    QAction* refreshAct_ = nullptr;
    QAction* newBookmarkAct_ = nullptr;
    QAction* bookmarkLocalFolderAct_ = nullptr;
    QAction* showHiddenAct_ = nullptr;
    QAction* settingsAct_ = nullptr;
    QAction* aboutAct_ = nullptr;
    QAction* quitAct_ = nullptr;

    QSplitter* workspaceSplitter_ = nullptr;
    QSplitter* contentSplitter_ = nullptr;
    QSplitter* browserSplitter_ = nullptr;

    BookmarkSidebar* bookmarkSidebar_ = nullptr;
    FileBrowserPane* localPane_ = nullptr;
    RemoteSessionTabs* remoteTabs_ = nullptr;
    TransferQueueWidget* transferQueue_ = nullptr;
    StatusTransferBar* statusBar_ = nullptr;

    int savedSidebarWidth_ = 235;
    int savedDrawerHeight_ = 200;

    // Session (last folders + open tabs) is written shortly after every change
    // so it survives a crash or kill, not only a clean window close.
    QTimer* sessionSaveTimer_ = nullptr;
    bool restoringSession_ = false;
    bool sessionFinalized_ = false;
};

} // namespace cove
