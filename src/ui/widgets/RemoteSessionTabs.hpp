#pragma once

#include "core/Types.hpp"
#include "core/models/Bookmark.hpp"
#include "core/models/Connection.hpp"
#include "core/models/FileItem.hpp"

#include <QMap>
#include <QTabWidget>

namespace cove {

class FileBrowserPane;
class QuickConnectHub;

// Manages tabbed remote server sessions alongside Quick-Connect hub tabs.
class RemoteSessionTabs : public QTabWidget {
    Q_OBJECT

public:
    explicit RemoteSessionTabs(QWidget* parent = nullptr);

    struct OpenTabInfo {
        ConnectionId connectionId;
        QString currentPath;
        bool active = false;
    };

    void openNewConnectTab();
    void openSession(const ConnectionId& id);
    void closeSession(const ConnectionId& id);
    void closeCurrentTab();
    void setActiveSession(const ConnectionId& id);

    [[nodiscard]] FileBrowserPane* activeRemotePane() const;
    [[nodiscard]] ConnectionId activeConnectionId() const;
    [[nodiscard]] bool hasActiveSession() const;
    [[nodiscard]] int sessionCount() const { return sessions_.size(); }
    [[nodiscard]] QList<OpenTabInfo> openTabs() const;

    void setShowHidden(bool show);
    void refreshActive();

Q_SIGNALS:
    void activeSessionChanged(const ConnectionId& id);
    void pathChanged(const QString& path);
    void uploadRequested(const QStringList& localPaths, const QString& remoteDir);
    void downloadSelectedRequested(const QList<FileItem>& items);
    void quickConnectRequested(const ConnectionParams& params, bool openDialog);
    void fullConnectionDialogRequested();
    void bookmarkConnectRequested(const Bookmark& bookmark);
    void newBookmarkRequested();
    void importBookmarksRequested();
    void statusMessage(const QString& message);

private Q_SLOTS:
    void onTabCloseRequested(int index);
    void onCurrentTabChanged(int index);

private:
    QuickConnectHub* createHubTab();
    int indexOfSession(const ConnectionId& id) const;
    ConnectionId sessionIdForWidget(QWidget* w) const;

    QMap<ConnectionId, FileBrowserPane*> sessions_;
    bool showHidden_ = false;
};

} // namespace cove
