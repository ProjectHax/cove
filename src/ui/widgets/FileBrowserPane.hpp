#pragma once

#include "core/models/Connection.hpp"
#include "core/models/FileItem.hpp"
#include "protocol/IProtocolHandler.hpp"

#include <QList>
#include <QWidget>

class QKeyEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QTreeView;

namespace cove {

class BreadcrumbBar;
class FileSortFilterProxyModel;
class FileSystemModel;
class RemoteFileModel;

class FileBrowserPane : public QWidget {
    Q_OBJECT

public:
    enum Mode { Local, Remote };

    explicit FileBrowserPane(Mode mode, QWidget* parent = nullptr);
    ~FileBrowserPane() override;

    void setCurrentPath(const QString& path);
    [[nodiscard]] QString currentPath() const;

    void setShowHidden(bool show);
    [[nodiscard]] bool showHidden() const { return showHidden_; }

    void setHandler(ProtocolHandlerPtr handler);
    [[nodiscard]] ProtocolHandlerPtr handler() const { return handler_; }

    void setConnectionInfo(const Connection& connection);
    void setRemoteConnected(bool connected);

    void focusPathBar();
    void focusFilter();
    void refresh();
    void uploadDirectoryRecursive(const QString& localPath, const QString& remotePath);
    void downloadItemsTo(const QList<FileItem>& items, const QString& localDestDir);
    [[nodiscard]] QList<FileItem> selectedItems() const;

    // Safely joins a remote entry name onto a local destination directory,
    // returning an empty string if entryName attempts path traversal.
    [[nodiscard]] static QString safeLocalJoin(const QString& localDestDir, const QString& entryName);

Q_SIGNALS:
    void pathChanged(const QString& path);
    void fileActivated(const FileItem& item);
    void selectionChanged(const QList<FileItem>& items);
    void transferRequested(const QString& source, const QString& dest);
    void downloadRequested(const QStringList& remotePaths, const QString& localDir);
    void downloadItemsRequested(const QList<FileItem>& items, const QString& localDir);
    void uploadRequested(const QStringList& localPaths, const QString& remoteDir);
    void uploadSelectedRequested(const QStringList& localPaths);
    void downloadSelectedRequested(const QList<FileItem>& items);
    void disconnectRequested();
    void statusMessage(const QString& message);
    // Local pane only: the user asked to bookmark this folder on this computer.
    void bookmarkFolderRequested(const QString& localPath);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

private Q_SLOTS:
    void onItemActivated(const QModelIndex& proxyIndex);
    void onSelectionChanged();
    void onGoBack();
    void onGoForward();
    void onGoUp();
    void onGoHome();
    void onRefresh();
    void onNewFolder();
    void onDelete();
    void onRename();
    void onProperties();
    void onPrimaryTransferClicked();
    void onLoadMoreClicked();

private:
    void setupUi();
    void setupConnections();
    void navigateTo(const QString& path, bool recordHistory = true);
    void scrollToTop();
    void updateHistoryButtons();
    void updateFooter();
    void updateBadgeStyle();
    void updateLoadMoreBanner();
    [[nodiscard]] FileItem fileItemForProxyIndex(const QModelIndex& proxyIndex) const;
    void downloadDirectoryRecursive(const QString& remotePath, const QString& localPath);
    void downloadCurrentDirectory(const QString& localDestDir);

    Mode mode_;
    QLabel* badgeLabel_ = nullptr;
    QLabel* titleLabel_ = nullptr;
    QToolButton* backBtn_ = nullptr;
    QToolButton* forwardBtn_ = nullptr;
    QToolButton* upBtn_ = nullptr;
    QToolButton* homeBtn_ = nullptr;
    QToolButton* refreshBtn_ = nullptr;
    QToolButton* newFolderBtn_ = nullptr;
    QToolButton* bookmarkBtn_ = nullptr;
    QToolButton* disconnectBtn_ = nullptr;

    BreadcrumbBar* breadcrumbBar_ = nullptr;
    QLineEdit* filterEdit_ = nullptr;
    QTreeView* treeView_ = nullptr;

    QWidget* loadMoreBanner_ = nullptr;
    QLabel* loadMoreLabel_ = nullptr;

    QLabel* footerInfo_ = nullptr;
    QPushButton* transferBtn_ = nullptr;
    QPushButton* propsBtn_ = nullptr;

    FileSystemModel* localModel_ = nullptr;
    RemoteFileModel* remoteModel_ = nullptr;
    FileSortFilterProxyModel* proxyModel_ = nullptr;
    ProtocolHandlerPtr handler_;
    Protocol connectionProtocol_ = Protocol::SFTP;
    bool hasConnectionInfo_ = false;
    bool remoteConnected_ = false;
    bool showHidden_ = false;
    bool pendingScrollToTop_ = false;
    QStringList backHistory_;
    QStringList forwardHistory_;
};

} // namespace cove
